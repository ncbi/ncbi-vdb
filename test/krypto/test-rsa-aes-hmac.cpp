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
 *
 */

#include <ktst/unit_test.hpp>

#include <krypto/rsa-aes-hmac.h>
#include <klib/rc.h>
#include <klib/base64.h>
#include <klib/data-buffer.h>
#include <kfs/directory.h>
#include <kfs/file.h>
#include <kfg/config.h>
#include <kapp/args.h>

#include <string.h>
#include <stdio.h>

#ifdef min
#undef min
#endif

size_t min ( size_t a, size_t b )
{
    return ( a < b ) ? a : b;
}

/*

  RSA PEM key pair created just for this test using:

  $ openssl genrsa -des3 -out private.key 2048
  Enter pass phrase for private.key: test-rsa-aes-hmac
  $ openssl rsa -in private.key -pubout > public.key

  The two keys were then base64 enoded:
  $ base64 public.key
  $ base64 private.key

  The base64-encoded results are included as textual constants.
  The reason for their obfuscation, of course, is to attempt to
  avoid triggering alarms by security scans that get upset when
  they see private keys included in code or checked into a source
  repository. There is nothing private about these keys, however.

 */

// the public encryption key for this test
const char PEK_base64 [] =
    "LS0tLS1CRUdJTiBQVUJMSUMgS0VZLS0tLS0KTUlJQklqQU5CZ2txaGtpRzl3MEJBUUVGQUFPQ0FR"
    "OEFNSUlCQ2dLQ0FRRUFyNGQwc3F0eFlDczd3NVQ0N0hydgpCTEJuREcrQmFkTHBNbGhlS29NZ1c4"
    "bGxxMjFob0oxRlQ0d2U5bDlJWTVZWElsZURlcnhNS3pMKzIzVGZ2bGV5CkNxa28vS2NlanhGUjFV"
    "a2FFaXhsams2T1poRW9weW1uMVdVVmxhTEZvMDhRdklqWEJjREkxQ2RSRFhmTVFhY0kKb0thVWZy"
    "ODdseUxGeldPUnpaMU9WNmJhZHQwZGcyUWlGdGwycmhLZFVVTm1nWEFscHkzcmF3MFNEVStHRWFk"
    "VApaVFdYSi9xZUlNc1ZESm1TQmZ0M0puUjRTUFNLRlp4MVg0SjNhN2pZZFYxakxIeU05Y2pxR2hw"
    "UzJmeVRjYU1LCm9GRVdWRXRrc0NoelJQMmhFM245SmMwUHRFSVVRbkN2VWwwVXZaa0s2WDF1ODVK"
    "WE9NY3picUg3bGNyWVd3NGkKbndJREFRQUIKLS0tLS1FTkQgUFVCTElDIEtFWS0tLS0tCg==";

static
rc_t PEK ( char * pek_buffer, size_t pek_buffer_size, const char * pek_base64 )
{
    // capture base64-encoded public encryption key as a String
    String pek;
    StringInitCString ( & pek, pek_base64 );

    // decode into a KDataBuffer
    KDataBuffer decoded;
    rc_t rc = decodeBase64 ( & decoded, & pek );
    if ( rc == 0 )
    {
        size_t num_writ = string_copy ( pek_buffer, pek_buffer_size,
            ( const char * ) decoded . base, ( size_t ) decoded . elem_count );

        if ( num_writ == pek_buffer_size )
            rc = RC ( rcExe, rcString, rcDecoding, rcBuffer, rcInsufficient );
        else if ( ( size_t ) string_len ( pek_buffer, num_writ ) != num_writ )
            rc = RC ( rcExe, rcString, rcDecoding, rcConstraint, rcViolated );
        else if ( pek_buffer [ num_writ ] != 0 )
            rc = RC ( rcExe, rcString, rcDecoding, rcConstraint, rcViolated );
#if 0
        else
        {
            std :: cerr
                << "PEK =\n,  '"
                << pek_buffer
                << "'\n"
                ;
        }
#endif

        KDataBufferWhack ( & decoded );
    }

    return rc;
}

static
rc_t PEK ( char * pek_buffer, size_t pek_buffer_size )
{
    return PEK ( pek_buffer, pek_buffer_size, PEK_base64 );
}

// the private decryption key material for this test
const char PDK_base64 [] =
"LS0tLS1CRUdJTiBSU0EgUFJJVkFURSBLRVktLS0tLQpQcm9jLVR5cGU6IDQsRU5DUllQVEVECkRF"
"Sy1JbmZvOiBBRVMtMjU2LUNCQyw3QzhENDhEMTE4RkFGRDE0NzBENjE0MDA1RTczNjMxMwoKc2Zt"
"ZE5PbS9COFBHbHBmaHk5MWh1U1hKNlJEYWdJbXJNYUJmT3E0RGpUOTJFcVNhd1pNSFhVSWp2M3JR"
"QUNLTwpuZFFMS1RCQSt5YmEvRUl2RkxjVURSWm4yS1kyYkluKzAwZjNyRTNtcE9YTDFEeTBGN2hT"
"b0tMRmUwVlVycmJYClBEVmNrNW43UHFpL2pxRVV1QjVhaE5QeWFNdEZZQ3NDRWFwT2VRQ0p5MHRU"
"cTU1WkQ3Qi8wREZETk0rRGw1QW4KQTNzWERwNWorcFpaZmFqM1Flb0oyODlHeW5icitmRVYvMWV2"
"dGQ4azRLNmZTbElCcGw2clkvSlc5Y041dXRCNQpIUFh0QmZ4SStKd3ZQNTk2OC9FaFE3c3dFRDBs"
"RHFIeGU4TG4xOHpDb05zTEVwZERxZ0crNkg0cS80ZDZ3TTQvCkplSEQ4RWdWbTdXNmZIV1NsdW5X"
"dkxoc0dPMDJ1ZVFmUDl0YlBuc1Q4RTdFZmhUOHphUzA5RDBQdXpJYmFaZVUKN1doR3Y0UFVBYnk4"
"UUtUVlpPRkNYREQxY3NzaW9VQjh0ZlFUMWlBL0lLMFBVY08xci94QTlaY0x0cHVwUlplaApCQ2Zv"
"VFA3bkFHNU5oWXVjZ2RaeGEwT1RaWEpiNXdGZUh2L3I4YXM1bDF4WHBvd0lBY2JqWGVjM0ovRUoz"
"V2lyCmhGbGhoamZXWENyM29LdE45OHc5SDN4NTZQVXBhVVhneXRqdG5zdFF4dWpkWDVtYVQ1UGRN"
"czI0MG1LazZpcEEKMk1Yb21kb0szTlYwRGRuK2JJei9YcXpFWkV1eTY5Yk5EdEUrUW9ZdG9VRjd3"
"UnN0WThPcExSVG53dllzKzhhZQo3dHQybk5UM21xbzEybmV4SHRDaWtDalhCS2pyZnliMlBBMlZh"
"MzVKMEVYZ1lIK25RenlHZlFLV1FSd2dPSW9tCkFxUzUxN2lDekFMcjNKNVUrc1hHWnRNTGxHQVNx"
"ZXI5d3hvZ09HaHVDS2ZIdEp2b0I0NjI3aVg2Z05IT3luK0QKZWRUZ0pma1hERGo1VHNVYmpUYk9W"
"eXhvL2p2eHI0MWJGZmgwTTNtQnA5WlJtblZkWDExNnhXdGZveTU5YVczaQpGQVdhbUtPcGJNak5w"
"VW9QWHJ1T2h0aTJ2YS83eGMxOTcxVTc1YWlvZEtnUEpENEZJMFpCUVdPbFZxbU9IeFd4Clljc2tC"
"YVh1aXk5cmJ6NmhxZmtWQTZEVFBqbFU3aElGWjdoYnh2dUpCQ0pEUitZVy9sZXJzL3ZDdWNXRGdJ"
"S0sKczZsOExNb2hwNDVDNkZIaE9qeVpwQUZwVnNjVUhSY25BMUZoekdOQVZPV1NaSWNlNWVRdm1k"
"ck9EWDdaS0t4Kwp3am5mcmdkWG02NkhLOG1lb1Z1YjRqYTlmVjF2ZlJmZHgvT1NuSUozRVVOYURM"
"cnk4SS85NXpOUXYwSHI2eTdXCjE1L0VDU3NXa1ZsenIyRXNsUWpNTlhYbXRPV2x1M1czTy9XV2RP"
"RjdKeFpYYyt6bkFTODV3NCtIU0ErcDlDeWMKUHhLbk1DYmxqY3l4VDR6d3dmR0tYb1lrNWFiQlYy"
"NVRGK0JSY3pYbFNwT0FTZ0JnK0RFaGdlcVNnalVUdzcwVAp3TWpITTR0N2FLRnpXS2FVekJCM3Bz"
"OFJ1MU13K0ZEK1VhZ1VtVmZpSDVJcWo5S3BaSDFieXRKSEsydVhMZlJSCllzRTRFd3luRDRsWDRI"
"bER1dzRxMUNrNHZiQTFxZ1hRaUZ1V3JHVk95VC8xemZVb1Q4WDdrNVcrSU9QYU54NHMKN1lVMHdX"
"MnNaeUJBSkJ4UDVoc01RanRuQkxhRTdIdWVMYWRiOTM2OXZFZVpaN2FqbVZ3eUxHNHh3TllOTkc5"
"MgpvdGFCTnlFZStrY2xKQXdhTFIyLzEwbU92amt6YmJZY2RJVm1HNS84VFJySGNSN29pYUZHR3g2"
"YldLbzh3WlZOClEzYmJoWjlWcWt2RzJpR1h4cWlHWm9jOG1nZTBIZDd1MkR2UHlNSFJSZWJnNzJX"
"MlBjMVUwTlFiekhzNlYwekkKaGN3MWpEWm9md3hHdUlHZmFkTi8yemRJaHUxMHJvTHU4MTRxbGxY"
"a3MzYkJZM2J5ZXlMNWcxK2xGbUtLOTBCWAotLS0tLUVORCBSU0EgUFJJVkFURSBLRVktLS0tLQo=";

const char PDK_password [] = "test-rsa-aes-hmac";

static
rc_t makePDK ( const char * path, const char * pdk_base64 )
{
    // capture base64-encoded private decryption key as a String
    String pdk;
    StringInitCString ( & pdk, pdk_base64 );

    // decode into a KDataBuffer
    KDataBuffer decoded;
    rc_t rc = decodeBase64 ( & decoded, & pdk );
    if ( rc == 0 )
    {
        KDirectory * wd;
        rc = KDirectoryNativeDir ( & wd );
        if ( rc == 0 )
        {
            KFile * pdk_file;
            rc = KDirectoryCreateFile ( wd, & pdk_file, false, 0644, kcmInit, "%s", path );
            if ( rc == 0 )
            {
                rc = KFileWriteExactly ( pdk_file, 0,
                    decoded . base, ( size_t ) decoded . elem_count);
#if 0
                if ( rc == 0 )
                {
                    std :: cerr
                        << "PDK =\n,  '"
                        << std :: string ( ( char* ) decoded . base, ( size_t ) decoded . elem_count )
                        << "'\n"
                        ;
                }
#endif

                KFileRelease ( pdk_file );
            }
            KDirectoryRelease ( wd );
        }

        KDataBufferWhack ( & decoded );
    }

    return rc;
}

static
rc_t makePDK ( const char * path )
{
    return makePDK ( path, PDK_base64 );
}

static
void whackPDK ( const char * path )
{
    KDirectory * wd;
    rc_t rc = KDirectoryNativeDir ( & wd );
    if ( rc == 0 )
    {
        KDirectoryRemove ( wd, false, "%s", path );
        KDirectoryRelease ( wd );
    }
}


TEST_SUITE ( KRsaAesHmacTestSuite );

TEST_CASE ( KEncryptDecryptRoundTrip )
{
    // prepare the parameters

    // parameter 1 - the output buffer
    // documentation says:
    //   pointer to a ZEROED KDataBuffer that will receive encrypted result.
    //   must be zeroed with "memset ( & out, 0, sizeof out );" or equivalent.
    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    // parameters 2 & 3 - the input data ( plaintext )
    // documentation says:
    //   block of data to be encrypted
    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    // parameter 4 - the RSA public encryption key
    // documentation says:
    //   NUL-terminated RSA public encryption key in PEM format.
    //
    // assemble public encryption key
    // needed by ( but not part of ) what's being tested
    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );

    // okay! now prepare to decrypt it

    // parameter 1 - the output buffer
    // documentation says:
    //   pointer to a ZEROED KDataBuffer that will receive decrypted result.
    //   must be zeroed with "memset ( & out, 0, sizeof out );" or equivalent.
    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    // parameters 2 & 3 - the input data ( including ciphertext )
    // documentation says:
    //   block of enciphered data to be decrypted
    // this is what we have in "ct"

    // parameter 4 - the RSA private decryption keyfile path
    // documentation says:
    //   a NUL-terminated FILE PATH to an RSA private decryption key in PEM format.
    //
    // we build this file here before decrypting
    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    // parameters 5 & 6 - the password for decrypting the pdk file, haha!
    // documentation says:
    //   a mutable buffer containing NUL-terminated password string used
    //   to decrypt the file designated by "zpdk". "zpwd_size" should be
    //   the total size of the BUFFER, not the size of the password itself.
    //   The buffer will be wiped after first use regardless of success or failure.
    //
    // constant PDK_password is given above.
    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt
    REQUIRE_RC ( RsaAesHmacDecrypt ( & pt_prime
                                     , ct . base, ( size_t ) ct . elem_count
                                     , zpdk
                                     , zpwd, sizeof zpwd
                     ) );

    // finally, require that pt_orig and pt_prime compare favorably
    REQUIRE_EQ ( pt_size, ( size_t ) pt_prime . elem_count );
    REQUIRE_EQ ( :: memcmp ( ( const void * ) pt_orig, pt_prime . base, pt_size ), 0 );

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptOneWayForNCBI )
{
    // prepare the parameters

    // parameter 1 - the output buffer
    // documentation says:
    //   pointer to a ZEROED KDataBuffer that will receive encrypted result.
    //   must be zeroed with "memset ( & out, 0, sizeof out );" or equivalent.
    KDataBuffer out;
    :: memset ( & out, 0, sizeof out );

    // parameters 2 & 3 - the input data ( plaintext )
    // documentation says:
    //   block of data to be encrypted
    const char pt [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt - 1;

    // give it a try
    REQUIRE_RC ( EncryptForNCBI ( & out, pt, pt_size ) );

    // clean up
    KDataBufferWhack ( & out );
}

TEST_CASE ( KEncryptAlteredPubKeyDecryptRoundTrip )
{
    // prepare the parameters
    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // as a twist, alter the public encryption key by a single bit
    char old = zpek [ 250 ];
    if ( :: isupper ( old ) )
        old = (char)::tolower(old);
    else if ( :: islower ( old ) )
        old = (char) :: toupper ( old );
    else if ( :: isdigit ( old ) )
    {
        old -= '0';
        old ^= 4;
        old += '0';
    }
    else if ( old == '+' )
        old = '/';
    else
    {
        REQUIRE_EQ ( old, '/' );
        old = '+';
    }
    zpek [ 250 ] = old;

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );

    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differ
    // or failed to decrypt, producing an empty output
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptAlteredPrivKeyDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );

    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    char pdk_base64 [ 4096 ];
    string_copy ( pdk_base64, sizeof pdk_base64, PDK_base64, sizeof PDK_base64 - 1 );

    // as a twist, alter the private decryption key by a single bit
    // this is probably not a useful test, as it is unlikely to get
    // past the PEM encryption. but still...
    char old = pdk_base64 [ 250 ];
    if ( :: isupper ( old ) )
        old = (char) :: tolower ( old );
    else if ( :: islower ( old ) )
        old = (char) :: toupper ( old );
    else if ( :: isdigit ( old ) )
    {
        old -= '0';
        old ^= 4;
        old += '0';
    }
    else if ( old == '+' )
        old = '/';
    else
    {
        REQUIRE_EQ ( old, '/' );
        old = '+';
    }
    pdk_base64 [ 250 ] = old;

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk, pdk_base64 ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptAlteredAESKeyDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );
#if 1
    // alter the RSA-encrypted AES key by a single bit
    if ( ct . elem_count != 0 )
    {
        // constants of section sizes based upon keys used
        const size_t rsa_aes_size = 256;

        // limit offset into the ct
        size_t offset = 0;
        offset = min ( offset, ( size_t ) ct . elem_count );

        // isolate desired block within ct
        size_t block_size = min ( rsa_aes_size, ( size_t ) ct . elem_count - offset );

        // flip a bit half-way within the block
        ( ( uint8_t * ) ct . base ) [ offset + block_size / 2 ] ^= 4;
    }
#endif
    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptAlteredIVDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );
#if 1
    // alter the unencrypted IV by a single bit
    if ( ct . elem_count != 0 )
    {
        // constants of section sizes based upon keys used
        const size_t rsa_aes_size = 256;
        const size_t iv_size = 16;

        // limit offset into the ct
        size_t offset = rsa_aes_size;
        offset = min ( offset, ( size_t ) ct . elem_count );

        // isolate desired block within ct
        size_t block_size = min ( iv_size, ( size_t ) ct . elem_count - offset );

        // flip a bit half-way within the block
        ( ( uint8_t * ) ct . base ) [ offset + block_size / 2 ] ^= 4;
    }
#endif
    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptAlteredHMACDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );
#if 1
    // alter the HMAC by a single bit
    if ( ct . elem_count != 0 )
    {
        // constants of section sizes based upon keys used
        const size_t hmac_size = 32;

        // limit offset into the ct
        size_t offset = min ( hmac_size, ( size_t ) ct . elem_count );
        offset = ( size_t ) ct . elem_count - offset;

        // isolate desired block within ct
        size_t block_size = min ( hmac_size, ( size_t ) ct . elem_count - offset );

        // flip a bit half-way within the block
        ( ( uint8_t * ) ct . base ) [ offset + block_size / 2 ] ^= 4;
    }
#endif
    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptAlteredCTDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );
#if 1
    // alter the ciphertext by a single bit
    if ( ct . elem_count != 0 )
    {
        // constants of section sizes based upon keys used
        const size_t rsa_aes_size = 256;
        const size_t iv_size = 16;
        const size_t hmac_size = 32;

        // remove hmac
        size_t ct_size = min ( hmac_size, ( size_t ) ct . elem_count );
        ct_size = ( size_t ) ct . elem_count - ct_size;

        // limit offset into the ct
        size_t offset = rsa_aes_size + iv_size;
        offset = min ( offset, ct_size );

        // isolate desired block within ct
        size_t block_size = ct_size - offset;

        // flip a bit half-way within the block
        ( ( uint8_t * ) ct . base ) [ offset + block_size / 2 ] ^= 4;
    }
#endif
    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptTruncatedResultDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );

    // truncate the result
    if ( ct . elem_count != 0 )
        KDataBufferResize ( & ct, ct . elem_count - 1 );

    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail due to truncated result
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

TEST_CASE ( KEncryptExtendedResultDecryptRoundTrip )
{
    // prepare the parameters

    KDataBuffer ct;
    :: memset ( & ct, 0, sizeof ct );

    const char pt_orig [] = "this is really some super-secret text. I hope nobody can read it...";
    const size_t pt_size = sizeof pt_orig - 1;

    char zpek [ 1024 ];
    REQUIRE_RC ( PEK ( zpek, sizeof zpek ) );

    // give it a try - should work
    REQUIRE_RC ( RsaAesHmacEncrypt ( & ct
                                     , pt_orig, pt_size
                                     , zpek
                     ) );

    // extend the result
    if ( ct . elem_count != 0 )
        KDataBufferResize ( & ct, ct . elem_count + 1 );

    // okay! now prepare to decrypt it

    KDataBuffer pt_prime;
    :: memset ( & pt_prime, 0, sizeof pt_prime );

    const char zpdk [] = "./test-rsa-aes-hmac.pdk";
    REQUIRE_RC ( makePDK ( zpdk ) );

    char zpwd [ 256 ];
    :: strcpy ( zpwd, PDK_password );

    // decrypt - should fail due to truncated result
    REQUIRE_RC_FAIL ( RsaAesHmacDecrypt ( & pt_prime
                                          , ct . base, ( size_t ) ct . elem_count
                                          , zpdk
                                          , zpwd, sizeof zpwd
                          ) );

    // finally, require that pt_orig and pt_prime differs
    REQUIRE_NE ( pt_size, ( size_t ) pt_prime . elem_count );
    if ( pt_prime . elem_count != 0 )
    {
        size_t min_size = ( size_t ) pt_prime . elem_count;
        if ( min_size > pt_size )
            min_size = pt_size;

        REQUIRE_NE ( :: memcmp ( ( const void * ) pt_orig,
            pt_prime . base, min_size ), 0 );
    }

    // clean up
    KDataBufferWhack ( & pt_prime );
    KDataBufferWhack ( & ct );
    whackPDK ( zpdk );
}

//////////////////////////////////////////// Main

int main( int argc, char *argv [] )
{
    return KRsaAesHmacTestSuite ( argc, argv );
}
