/*===========================================================================
 *
 *                            PUBLIC DOMAIN NOTICE
 *               National Center for Biotechnology Information
 *
 *  This software/database is a "United States Government Work" under the
 *  terms of the United States Copyright Act.  It was written as part of
 *  the author's official duties as a United States Government employee and
 *  thus cannot be copyrighted.  This software/database is freely available
 *  to the public for use. The National Library of Medicine and the U.S.
 *  Government have not placed any restriction on its use or reproduction.
 *
 *  Although all reasonable efforts have been taken to ensure the accuracy
 *  and reliability of the software and data, the NLM and the U.S.
 *  Government do not and cannot warrant the performance or results that
 *  may be obtained by using this software or data. The NLM and the U.S.
 *  Government disclaim all warranties, express or implied, including
 *  warranties of performance, merchantability or fitness for any particular
 *  purpose.
 *
 *  Please cite the author in any work or product based on this material.
 *
 * ===========================================================================
 */

#include <krypto/extern.h>
#include <krypto/rsa-aes-hmac.h>

#include <klib/rc.h>
#include <klib/text.h>
#include <klib/log.h>
#include <klib/debug.h>
#include <klib/status.h>
#include <klib/data-buffer.h>

#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#include <mbedtls/pk.h>
#include <mbedtls/private/aes.h>
#include <mbedtls/private/entropy.h>
#include <mbedtls/private/ctr_drbg.h>
#include <mbedtls/error.h>

#define AES_KEY_BITS 256
#define AES_BLOCK_BYTES 16
#define SHA_256_BITS 256

static
size_t aes_block_trunc ( size_t s )
{
    return s & ~ ( size_t ) ( AES_BLOCK_BYTES - 1 );
}

static
size_t aes_block_round_up ( size_t s )
{
    return aes_block_trunc ( s + AES_BLOCK_BYTES - 1 );
}

static
rc_t handle_mbedtls_return ( const char * func_desc, int ret )
{
    if ( ret != 0 )
    {
#ifdef _DEBUGGING
        printf ( "%s failed: %d (-0x%04X)\n", func_desc, ret, (unsigned)-ret );
#endif
        return -1;
    }
    return 0;
}

#define CALL_MBEDTLS( func_name, params ) \
    handle_mbedtls_return ( # func_name, func_name params )

static
rc_t RsaAesHmacEncryptInt ( KDataBuffer * out,
    const void * in, size_t in_bytes, const char * zpek )
{

    /* initialized, empty byte buffer */
    rc_t rc = KDataBufferMakeBytes ( out, 0 );

    if ( rc == 0 )
    {
        mbedtls_pk_context pk;
        mbedtls_svc_key_id_t rsa_key = MBEDTLS_SVC_KEY_ID_INIT;
        mbedtls_svc_key_id_t aes_key = MBEDTLS_SVC_KEY_ID_INIT;
        mbedtls_svc_key_id_t hmac_key = MBEDTLS_SVC_KEY_ID_INIT;
        psa_cipher_operation_t cipher = PSA_CIPHER_OPERATION_INIT;
        psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;

        unsigned char RandomBuff[AES_KEY_BITS / 8];  /* symmetric AES key */
        unsigned char IV[AES_BLOCK_BYTES];           /* initialization vector */
        unsigned char tag[SHA_256_BITS / 8];

        memset ( RandomBuff, 0, sizeof RandomBuff );
        memset ( IV, 0, sizeof IV );
        memset ( tag, 0, sizeof tag );
        mbedtls_pk_init ( &pk );

        do
        {
            size_t in_bytes_Trunk = aes_block_trunc ( in_bytes );
            size_t in_bytes_roundUp = aes_block_round_up ( in_bytes );
            size_t rsa_len = 0;      /* size of the RSA-encrypted AES key */
            size_t esk_len = 0;
            size_t cipher_len = 0;
            size_t olen = 0;
            uint8_t * pBuffDigest;
            const size_t sizeDigest = SHA_256_BITS / 8;
            psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;

            /* initialize the PSA crypto subsystem (includes the RNG;
               safe to call more than once) */
            rc = CALL_MBEDTLS ( psa_crypto_init, () );
            if ( rc != 0 )
                break;

            /* parse the PEM key */
            rc = CALL_MBEDTLS ( mbedtls_pk_parse_public_key, ( &pk,
                ( const unsigned char * ) zpek, strlen ( zpek ) + 1 ) );
            if ( rc != 0 )
                break;

            /* fill symmetric AES key with random bits */
            STATUS ( STAT_PRG, "%s - creating random AES key\n", __func__ );
            rc = CALL_MBEDTLS ( psa_generate_random, ( RandomBuff, sizeof RandomBuff ) );
            if ( rc != 0 )
                break;

            /* the size of the RSA-encrypted key equals the modulus size,
               so the whole output buffer can be sized up front */
            rsa_len = ( mbedtls_pk_get_bitlen ( &pk ) + 7 ) / 8;
            rc = KDataBufferResize ( out,
                    rsa_len +                       /* RSA-encrypted AES key */
                    sizeof(IV) +                    /* initialization vector */
                    in_bytes_roundUp +              /* AES ciphertext        */
                    ( SHA_256_BITS / 8 )            /* SHA-256-HMAC          */
                );
            if ( rc != 0 )
                break;

            /* encrypt the AES key with the RSA key (PKCS#1 v1.5, as before) */
            rc = CALL_MBEDTLS ( mbedtls_pk_get_psa_attributes,
                ( &pk, PSA_KEY_USAGE_ENCRYPT, &attrs ) );
            if ( rc == 0 )
                rc = CALL_MBEDTLS ( mbedtls_pk_import_into_psa, ( &pk, &attrs, &rsa_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            rc = CALL_MBEDTLS ( psa_asymmetric_encrypt, ( rsa_key,
                    PSA_ALG_RSA_PKCS1V15_CRYPT,
                    RandomBuff, sizeof RandomBuff,
                    NULL, 0,
                    out -> base, rsa_len, & esk_len ) );
            if ( rc == 0 && esk_len != rsa_len )
                rc = -1;
            if ( rc != 0 )
                break;

            /* fill IV with random bits */
            rc = CALL_MBEDTLS ( psa_generate_random, ( IV, sizeof IV ) );
            if ( rc != 0 )
                break;

            /* store padding adjust in lowest nibble
               and yes, we KNOW this will fit because
               each AES block is 16 bytes, meaning the
               adjustment will be 0..15
             */
            assert ( AES_BLOCK_BYTES == 16 );
            assert ( sizeof IV == AES_BLOCK_BYTES );
            IV [ sizeof IV - 1 ] &= 0xF0;
            IV [ sizeof IV - 1 ] |= ( sizeof IV - ( in_bytes & 0xF ) ) & 0xF;

            /* output "iv" to the buffer */
            memmove ( ( uint8_t * ) out -> base + rsa_len, IV, sizeof IV );

            /* temporarily generate a derived HMAC key in "digest"
               initialy, it will have its lower 16 bytes taken from iv,
               and its upper 16 bytes zeroed.
             */
            pBuffDigest = ( uint8_t * ) out -> base + rsa_len + sizeof IV + in_bytes_roundUp;
            memset ( pBuffDigest, 0, sizeDigest );
            memmove ( pBuffDigest, IV, sizeof IV );

            /* bind the secret key to a PSA AES key (AES-CBC, no padding) */
            psa_set_key_type ( &attrs, PSA_KEY_TYPE_AES );
            psa_set_key_bits ( &attrs, AES_KEY_BITS );
            psa_set_key_usage_flags ( &attrs, PSA_KEY_USAGE_ENCRYPT );
            psa_set_key_algorithm ( &attrs, PSA_ALG_CBC_NO_PADDING );
            rc = CALL_MBEDTLS ( psa_import_key, ( &attrs, RandomBuff, sizeof RandomBuff, &aes_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            rc = CALL_MBEDTLS ( psa_cipher_encrypt_setup, ( &cipher, aes_key, PSA_ALG_CBC_NO_PADDING ) );
            if ( rc != 0 )
                break;
            rc = CALL_MBEDTLS ( psa_cipher_set_iv, ( &cipher, IV, sizeof IV ) );
            if ( rc != 0 )
                break;

            /* encrypt as many full blocks as possible
               (one CBC stream: the chaining carries over to the last block) */
            if ( in_bytes_Trunk != 0 )
            {
                rc = CALL_MBEDTLS ( psa_cipher_update, ( &cipher,
                        in, in_bytes_Trunk,
                        ( uint8_t * ) out -> base + rsa_len + sizeof IV, in_bytes_Trunk, &olen ) );
                if ( rc != 0 )
                    break;
                cipher_len += olen;
            }

            /* in the very likely case that the input
               was not a perfect multiple of block size */
            if ( ( in_bytes & ( AES_BLOCK_BYTES - 1 ) ) != 0 )
            {
                unsigned char last [ AES_BLOCK_BYTES ];
                memset ( last, 0, sizeof last );
                memmove ( last, ( const uint8_t * ) in + in_bytes_Trunk, in_bytes - in_bytes_Trunk );

                /* encrypt the last block */
                STATUS ( STAT_PRG, "%s - AES-encrypting last partial block of plaintext in CBC mode\n", __func__ );

                rc = CALL_MBEDTLS ( psa_cipher_update, ( &cipher,
                        last, sizeof last,
                        ( uint8_t * ) out -> base + rsa_len + sizeof IV + cipher_len, sizeof last, &olen ) );
                if ( rc != 0 )
                    break;
                cipher_len += olen;
            }

            /* nothing is expected here for CBC without padding */
            {
                unsigned char fin [ AES_BLOCK_BYTES ];
                rc = CALL_MBEDTLS ( psa_cipher_finish, ( &cipher, fin, sizeof fin, &olen ) );
                if ( rc == 0 && ( olen != 0 || cipher_len != in_bytes_roundUp ) )
                    rc = -1;
                if ( rc != 0 )
                    break;
            }

            /* now convert digest into an HMAC key derived from iv and sk */
            for ( uint32_t i = 0; i < 8 * 1024; ++ i )
            {
                size_t hlen = 0;
                rc = CALL_MBEDTLS ( psa_hash_setup, ( &hash, PSA_ALG_SHA_256 ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_update, ( &hash, pBuffDigest, sizeDigest ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_update, ( &hash, RandomBuff, sizeof RandomBuff ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_finish, ( &hash, pBuffDigest, sizeDigest, &hlen ) );
                if ( rc != 0 )
                    break;
            }
            if ( rc != 0 )
                break;

            /* at this point, the digest has sensitive information:
               use it as the HMAC-SHA-256 key */
            psa_set_key_type ( &attrs, PSA_KEY_TYPE_HMAC );
            psa_set_key_usage_flags ( &attrs, PSA_KEY_USAGE_SIGN_MESSAGE );
            psa_set_key_algorithm ( &attrs, PSA_ALG_HMAC ( PSA_ALG_SHA_256 ) );
            rc = CALL_MBEDTLS ( psa_import_key, ( &attrs, pBuffDigest, sizeDigest, &hmac_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            /* HMAC over iv + ciphertext; the result is no longer sensitive */
            rc = CALL_MBEDTLS ( psa_mac_compute, ( hmac_key, PSA_ALG_HMAC ( PSA_ALG_SHA_256 ),
                    ( uint8_t * ) out -> base + rsa_len, sizeof IV + in_bytes_roundUp,
                    tag, sizeof tag, &olen ) );
            if ( rc == 0 && olen != sizeof tag )
                rc = -1;
            if ( rc != 0 )
                break;
            memmove ( pBuffDigest, tag, sizeof tag );

        } while ( false );

        /* cleanup (all of these are safe to call on unused objects) */
        psa_hash_abort ( &hash );
        psa_cipher_abort ( &cipher );
        if ( ! mbedtls_svc_key_id_is_null ( hmac_key ) )
            psa_destroy_key ( hmac_key );
        if ( ! mbedtls_svc_key_id_is_null ( aes_key ) )
            psa_destroy_key ( aes_key );
        if ( ! mbedtls_svc_key_id_is_null ( rsa_key ) )
            psa_destroy_key ( rsa_key );
        mbedtls_pk_free ( &pk );
        mbedtls_platform_zeroize ( RandomBuff, sizeof RandomBuff );
        mbedtls_platform_zeroize ( tag, sizeof tag );
    }

    /* ANY sort of an error means whack the output */
    if ( rc != 0 )
        KDataBufferWipeNWhack ( out );

    return rc;
}

static
rc_t RsaAesHmacDecryptInt ( KDataBuffer * out,
    const void * in, size_t in_bytes,
    const char * zpdk, const char * zpwd )
{

    /* initialized, empty byte buffer */
    rc_t rc = KDataBufferMakeBytes ( out, 0 );

    if ( rc == 0 )
    {
        mbedtls_pk_context pk;
        mbedtls_svc_key_id_t rsa_key = MBEDTLS_SVC_KEY_ID_INIT;
        mbedtls_svc_key_id_t aes_key = MBEDTLS_SVC_KEY_ID_INIT;
        mbedtls_svc_key_id_t hmac_key = MBEDTLS_SVC_KEY_ID_INIT;
        psa_cipher_operation_t cipher = PSA_CIPHER_OPERATION_INIT;
        psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;

        unsigned char RandomBuff[ AES_KEY_BITS / 8 ];   /* symmetric AES key */
        unsigned char digest [ SHA_256_BITS / 8 ];
        unsigned char iv [ AES_BLOCK_BYTES ];

        memset ( RandomBuff, 0, sizeof RandomBuff );
        memset ( digest, 0, sizeof digest );
        memset ( iv, 0, sizeof iv );
        mbedtls_pk_init ( &pk );

        do
        {
            const uint8_t * pin = ( const uint8_t * ) in;
            size_t AES_256_size;        /* size of the RSA-encrypted AES key */
            size_t sk_size = 0;
            size_t Input_Data_size;
            size_t Output_Data_size;
            size_t olen = 0;
            size_t total = 0;
            const uint8_t * HMAC;
            const uint8_t * CT;
            psa_status_t status;
            psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;

            /* initialize the PSA crypto subsystem (includes the RNG;
               safe to call more than once) */
            rc = CALL_MBEDTLS ( psa_crypto_init, () );
            if ( rc != 0 )
                break;

            /* parse the PEM keyfile (no RNG arguments in 4.x) */
            STATUS ( STAT_PRG, "%s - parsing PDK from file\n", __func__ );
            rc = CALL_MBEDTLS ( mbedtls_pk_parse_keyfile, ( &pk, zpdk, zpwd ) );
            if ( rc != 0 )
                break;

            /* size of the encrypted symmetric key = RSA modulus size
               (mbedtls_pk_get_len() is private in 4.x) */
            AES_256_size = ( mbedtls_pk_get_bitlen ( &pk ) + 7 ) / 8;

            /* The input must hold: esk + iv + at least one block + HMAC.
               Checked BEFORE touching the data, so that a short buffer is never read. */
            if ( in_bytes <= AES_256_size + sizeof iv + ( SHA_256_BITS / 8 ) )
            {
                rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcData, rcInsufficient );
                break;
            }

            Input_Data_size = in_bytes - AES_256_size - sizeof iv - ( SHA_256_BITS / 8 );
            if ( ( Input_Data_size & ( AES_BLOCK_BYTES - 1 ) ) != 0 )
            {
                /* ciphertext is always a whole number of AES blocks */
                rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcData, rcCorrupt );
                break;
            }

            /* decrypt symmetric key (PKCS#1 v1.5, as before) */
            STATUS ( STAT_PRG, "%s - decrypting AES key with RSA key\n", __func__ );
            rc = CALL_MBEDTLS ( mbedtls_pk_get_psa_attributes,
                ( &pk, PSA_KEY_USAGE_DECRYPT, &attrs ) );
            if ( rc == 0 )
                rc = CALL_MBEDTLS ( mbedtls_pk_import_into_psa, ( &pk, &attrs, &rsa_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            rc = CALL_MBEDTLS ( psa_asymmetric_decrypt, ( rsa_key,
                    PSA_ALG_RSA_PKCS1V15_CRYPT,
                    pin, AES_256_size,
                    NULL, 0,
                    RandomBuff, sizeof RandomBuff, & sk_size ) );
            if ( rc != 0 )
                break;

            STATUS ( STAT_GEEK, "%s - AES key size = %zu\n", __func__, sk_size );
            if ( sk_size != sizeof RandomBuff )
            {
                rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcData, rcCorrupt );
                break;
            }

            /* we can now know the size needed for the output buffer */
            STATUS ( STAT_PRG, "%s - setting output buffer size\n", __func__ );
            rc = KDataBufferResize ( out, Input_Data_size );
            if ( rc != 0 )
                break;

            /* capture input regions */
            HMAC = pin + in_bytes - ( SHA_256_BITS / 8 );
            CT = pin + AES_256_size + sizeof iv;
            memmove ( iv, pin + AES_256_size, sizeof iv );

            /* the padding size is stored in the lowest nibble of iv */
            Output_Data_size = Input_Data_size - ( iv [ sizeof iv - 1 ] & 0xF );

            /* build an HMAC key: iv + 16 zero bytes, then 8192 rounds of
               SHA-256 ( digest || AES key ) */
            memset ( digest, 0, sizeof digest );
            memmove ( digest, iv, sizeof iv );
            for ( uint32_t i = 0; i < 8 * 1024; ++ i )
            {
                size_t hlen = 0;
                rc = CALL_MBEDTLS ( psa_hash_setup, ( &hash, PSA_ALG_SHA_256 ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_update, ( &hash, digest, sizeof digest ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_update, ( &hash, RandomBuff, sizeof RandomBuff ) );
                if ( rc == 0 )
                    rc = CALL_MBEDTLS ( psa_hash_finish, ( &hash, digest, sizeof digest, &hlen ) );
                if ( rc != 0 )
                    break;
            }
            if ( rc != 0 )
                break;

            /* at this point, the digest has sensitive information:
               use it as the HMAC-SHA-256 key */
            psa_set_key_type ( &attrs, PSA_KEY_TYPE_HMAC );
            psa_set_key_usage_flags ( &attrs, PSA_KEY_USAGE_VERIFY_MESSAGE );
            psa_set_key_algorithm ( &attrs, PSA_ALG_HMAC ( PSA_ALG_SHA_256 ) );
            rc = CALL_MBEDTLS ( psa_import_key, ( &attrs, digest, sizeof digest, &hmac_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            /* the HMAC over iv + ciphertext must compare
               (psa_mac_verify compares in constant time) */
            STATUS ( STAT_PRG, "%s - comparing stored and calculated HMAC\n", __func__ );
            status = psa_mac_verify ( hmac_key, PSA_ALG_HMAC ( PSA_ALG_SHA_256 ),
                    pin + AES_256_size, sizeof iv + Input_Data_size,
                    HMAC, SHA_256_BITS / 8 );
            if ( status == PSA_ERROR_INVALID_SIGNATURE )
            {
                STATUS ( STAT_QA, "%s - HMAC comparison failed\n", __func__ );
                rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcData, rcCorrupt );
                break;
            }
            if ( status != PSA_SUCCESS )
            {
                rc = -1;
                break;
            }

            /* bind the secret key to a PSA AES key (AES-CBC, no padding) */
            STATUS ( STAT_PRG, "%s - binding key to AES context\n", __func__ );
            psa_set_key_type ( &attrs, PSA_KEY_TYPE_AES );
            psa_set_key_bits ( &attrs, AES_KEY_BITS );
            psa_set_key_usage_flags ( &attrs, PSA_KEY_USAGE_DECRYPT );
            psa_set_key_algorithm ( &attrs, PSA_ALG_CBC_NO_PADDING );
            rc = CALL_MBEDTLS ( psa_import_key, ( &attrs, RandomBuff, sizeof RandomBuff, &aes_key ) );
            psa_reset_key_attributes ( &attrs );
            if ( rc != 0 )
                break;

            /* all buffers are multiples of whole blocks - do it in one pass */
            STATUS ( STAT_PRG, "%s - AES-decrypting whole blocks of plaintext in CBC mode\n", __func__ );
            rc = CALL_MBEDTLS ( psa_cipher_decrypt_setup, ( &cipher, aes_key, PSA_ALG_CBC_NO_PADDING ) );
            if ( rc == 0 )
                rc = CALL_MBEDTLS ( psa_cipher_set_iv, ( &cipher, iv, sizeof iv ) );
            if ( rc == 0 )
            {
                rc = CALL_MBEDTLS ( psa_cipher_update, ( &cipher,
                        CT, Input_Data_size,
                        out -> base, Input_Data_size, &olen ) );
                total = olen;
            }
            if ( rc == 0 )
            {
                /* nothing is expected here for CBC without padding */
                unsigned char fin [ AES_BLOCK_BYTES ];
                rc = CALL_MBEDTLS ( psa_cipher_finish, ( &cipher, fin, sizeof fin, &olen ) );
                if ( rc == 0 && ( olen != 0 || total != Input_Data_size ) )
                    rc = -1;
            }
            if ( rc != 0 )
                break;

            /* now remove the padding */
            STATUS ( STAT_GEEK, "%s - readjusting output buffer size to final\n", __func__ );
            rc = KDataBufferWipeResize ( out, Output_Data_size );
        }
        while ( false );

        /* cleanup (all of these are safe to call on unused objects) */
        psa_hash_abort ( &hash );
        psa_cipher_abort ( &cipher );
        if ( ! mbedtls_svc_key_id_is_null ( hmac_key ) )
            psa_destroy_key ( hmac_key );
        if ( ! mbedtls_svc_key_id_is_null ( aes_key ) )
            psa_destroy_key ( aes_key );
        if ( ! mbedtls_svc_key_id_is_null ( rsa_key ) )
            psa_destroy_key ( rsa_key );
        mbedtls_pk_free ( &pk );
        mbedtls_platform_zeroize ( RandomBuff, sizeof RandomBuff );
        mbedtls_platform_zeroize ( digest, sizeof digest );
    }

    /* ANY sort of an error means whack the output */
    if ( rc != 0 )
        KDataBufferWipeNWhack ( out );

    return rc;
}


/* RsaAesHmacEncrypt
 *  encrypt a block of data using a random AES key, which is itself
 *  encrypted using an RSA key, and generate a SHA-256 HMAC into
 *  the provided binary output buffer.
 *
 *  the output will be in pure binary form, lacking a header and
 *  any text-encoding such as base64 that might be needed for
 *  transmission.
 *
 *  "out" [ IN/OUT ] - pointer to a ZEROED KDataBuffer
 *  that will receive encrypted result. must be zeroed with
 *  "memset ( & out, 0, sizeof out );" or equivalent.
 *
 *  "in" [ IN ] and "in_bytes" [ IN ] - block of data to be encrypted
 *
 *  "zpek" [ IN ] - NUL-terminated RSA public encryption key
 *  in PEM format. MUST be NUL-terminated.
 */
LIB_EXPORT rc_t CC RsaAesHmacEncrypt ( KDataBuffer * out,
    const void * in, size_t in_bytes, const char * zpek )
{
    rc_t rc;

    /* check output parameter first */
    if ( out == NULL )
        rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcBuffer, rcNull );
    else
    {
        /* check input parameters */
        if ( in_bytes == 0 )
            rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcBlob, rcNull );
        else if ( in == NULL )
            rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcBlob, rcEmpty );
        else if ( zpek == NULL )
            rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcEncryptionKey, rcNull );
        else if ( zpek [ 0 ] == 0 )
            rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcEncryptionKey, rcEmpty );
        else
        {
            /* check for ZEROED output buffer */
            size_t i, sum;
            for ( i = sum = 0; i < sizeof * out; ++ i )
                sum += ( ( const unsigned char * ) out ) [ i ];
            if ( sum != 0 )
                rc = RC ( rcKrypto, rcBlob, rcEncrypting, rcBuffer, rcInvalid );
            else
            {
                /* perform operation */
                rc = RsaAesHmacEncryptInt ( out, in, in_bytes, zpek );
            }
        }
    }

    return rc;
}


/* RsaAesHmacDecrypt
 *  decrypt a block of enciphered data produced by RsaAesHmacEncrypt().
 *
 *  "out" [ IN/OUT ] - pointer to a ZEROED KDataBuffer
 *  that will receive decrypted result. must be zeroed with
 *  "memset ( & out, 0, sizeof out );" or equivalent.
 *
 *  "in" [ IN ] and "in_bytes" [ IN ] - block of enciphered data to be decrypted
 *
 *  "zpdk" [ IN ] - a NUL-terminated FILE PATH to an
 *  RSA private decryption key in PEM format.
 *
 *  "zpwd" [ IN/OUT ] and "zpwd_size" [ IN ] - a mutable buffer containing
 *  a NUL-terminated password string used to decrypt the file designated by
 *  "zpdk". "zpwd_size" should be the total size of the BUFFER, not the
 *  size of the password itself. The buffer will be wiped after first use
 *  regardless of success or failure.
 */
LIB_EXPORT rc_t CC RsaAesHmacDecrypt ( KDataBuffer * out,
    const void * in, size_t in_bytes, const char * zpdk,
    char * zpwd, size_t zpw_size )
{
    rc_t rc;

    /* check output parameter first */
    if ( out == NULL )
        rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcBuffer, rcNull );
    else
    {
        /* check input parameters */
        if ( in_bytes == 0 )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcBlob, rcNull );
        else if ( in == NULL )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcBlob, rcEmpty );
        else if ( zpdk == NULL )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcPath, rcNull );
        else if ( zpdk [ 0 ] == 0 )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcPath, rcEmpty );
        else if ( zpwd == NULL )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcParam, rcNull );
        else if ( zpw_size == 0 || zpwd [ 0 ] == 0 )
            rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcParam, rcEmpty );
        else
        {
            /* check for ZEROED output buffer */
            size_t i, sum;
            for ( i = sum = 0; i < sizeof * out; ++ i )
                sum += ( ( const unsigned char * ) out ) [ i ];
            if ( sum != 0 )
                rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcBuffer, rcInvalid );
            else
            {
                /* ensure the password is NULL-terminated within bounds */
                for ( i = 0; i < zpw_size; ++ i )
                {
                    if ( zpwd [ i ] == 0 )
                        break;
                }
                if ( i == zpw_size )
                    rc = RC ( rcKrypto, rcBlob, rcDecrypting, rcParam, rcInvalid );
                else
                {
                    /* perform operation */
                    rc = RsaAesHmacDecryptInt ( out, in, in_bytes, zpdk, zpwd );
                }
            }
        }
    }

    /* always wipe password */
    if ( zpwd != NULL && zpw_size != 0 )
    {
        /* compiler should not be in a position to optimize this away... */
        STATUS ( STAT_QA, "%s - wiping password buffer\n", __func__ );
        memset ( zpwd, ' ', zpw_size );
        zpwd [ 0 ] = 0;
    }

    return rc;
}

/* EncryptForNCBI
 *  encrypts a block using a public RSA encryption key belonging to NCBI
 */
static const char NCBI_PEK [] =
    "-----BEGIN PUBLIC KEY-----\r\n"
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEArkP4ghANgXpW7UDpw+rI\r\n"
    "ttNTJV447GsCom6MDr4CxWbS1MEPwPrvJIao/otKjMJlZv+opEDNfuu+mW5Of/iM\r\n"
    "2gVDrgMKG8OP34HqJ9dbOfZtsaM3pJNN60TTPJbWZ5Wqd26RDj18gVY4NWj6mVGs\r\n"
    "Z8aY4bXwg4LJVHF/6E+bMEIZcvw6wVro1AcT4mke1eqySDRYD7MqBx/GIcrI/921\r\n"
    "siJDAfXQLW25CqVBFF2jqY2+sLcKX4ZOY0RdJ9sNNa/c2oZYuacDp9kett+UtOmH\r\n"
    "XV99VcqeX/nIBUlAn0yAfsNnRw7NSBv1ydZxRdayLvhm5px+DQ98yRP1MrZEgmdB\r\n"
    "SwIDAQAB\r\n"
    "-----END PUBLIC KEY-----\r\n";

LIB_EXPORT rc_t CC EncryptForNCBI ( struct KDataBuffer * out,
    const void * in, size_t in_bytes )
{
    return RsaAesHmacEncrypt ( out, in, in_bytes, NCBI_PEK );
}
