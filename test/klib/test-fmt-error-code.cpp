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

/* Unit tests for KWrtFmt_error_code (strerror_r wrapper).
   Expectations are chosen to hold on both glibc and musl. */

#include <ktst/unit_test.hpp> // TEST_SUITE

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "../../libs/klib/writer-priv.h" /* KWrtFmt_error_code */

TEST_SUITE ( WriterErrorCodeTestSuite );

TEST_CASE ( KnownError )
{
    char buf [ 256 ];
    memset ( buf, 'X', sizeof buf );

    size_t n = KWrtFmt_error_code ( buf, sizeof buf, ENOENT );

    REQUIRE ( n > 0 );
    REQUIRE_EQ ( n, strlen ( buf ) );
    REQUIRE ( strstr ( buf, "No such file" ) != NULL );
}

TEST_CASE ( UnknownError )
{
    char buf [ 256 ];
    memset ( buf, 'X', sizeof buf );

    size_t n = KWrtFmt_error_code ( buf, sizeof buf, 99999 );

    /* the wording differs between libc implementations */
    REQUIRE ( n > 0 );
    REQUIRE_EQ ( n, strlen ( buf ) );
}

TEST_CASE ( SmallBuffers )
{
    const unsigned char canary = 0xA5;

    for ( size_t size = 1; size <= 8; ++ size )
    {
        unsigned char area [ 32 ];
        memset ( area, canary, sizeof area );
        char * buf = reinterpret_cast < char * > ( area );

        size_t n = KWrtFmt_error_code ( buf, size, ENOENT );

        /* always NUL-terminated inside the buffer */
        REQUIRE ( strnlen ( buf, size ) < size );
        REQUIRE_EQ ( n, strlen ( buf ) );
        REQUIRE ( n <= size - 1 );

        /* nothing written past the end */
        for ( size_t i = size; i < sizeof area; ++ i )
            REQUIRE_EQ ( area [ i ], canary );
    }
}

TEST_CASE ( BufferOfOne )
{
    char one [ 1 ] = { 'X' };
    size_t n = KWrtFmt_error_code ( one, 1, ENOENT );
    REQUIRE_EQ ( n, ( size_t ) 0 );
    REQUIRE_EQ ( one [ 0 ], '\0' );
}

TEST_CASE ( BadArguments )
{
    char c = 'X';
    size_t n = KWrtFmt_error_code ( NULL, 16, ENOENT );
    REQUIRE_EQ ( n, ( size_t ) 0 );

    n = KWrtFmt_error_code ( & c, 0, ENOENT );
    REQUIRE_EQ ( n, ( size_t ) 0 );
    REQUIRE_EQ ( c, 'X' ); /* untouched */
}

int main ( int argc, char * argv [] )
{
    return WriterErrorCodeTestSuite ( argc, argv );
}