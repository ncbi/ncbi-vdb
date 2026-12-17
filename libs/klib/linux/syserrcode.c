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

/* Request at least POSIX.1-2001 so that the system headers declare strerror_r.
   The strerror_r variant is selected below, after the headers are included. */
#if !defined(_POSIX_C_SOURCE) || _POSIX_C_SOURCE < 200112L
#undef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include <errno.h>

#include <klib/extern.h>
#include "writer-priv.h"
#include <klib/writer.h>
#include <klib/text.h>
#include <klib/rc.h>
#include <sysalloc.h>
#include <os-native.h> /* for strchrnul on non-linux */

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <assert.h>

/*
 * strerror_r comes in two incompatible flavors:
 *   - GNU: returns char *, and may return a pointer to a static string
 *          without touching the buffer. Only glibc has it, and only when
 *          _GNU_SOURCE is defined.
 *   - XSI/POSIX: returns int (0 on success, or an error code).
 *          Used by musl (always), BSD, macOS, and glibc without _GNU_SOURCE.
 *
 * _GNU_SOURCE alone is not enough to pick the GNU flavor: musl accepts
 * _GNU_SOURCE but still provides only the XSI one. The __GLIBC__ macro is
 * defined by the glibc headers (included above), so it identifies glibc.
 */
size_t KWrtFmt_error_code ( char * buffer, size_t buffer_size, uint32_t error_code )
{
    /* nothing can be written into an empty buffer */
    if ( buffer == NULL || buffer_size == 0 )
    {
        return 0;
    }

    /* keep the buffer a valid string even if strerror_r writes nothing */
    buffer[0] = '\0';

#if defined(__GLIBC__) && defined(_GNU_SOURCE)

    char *msg = strerror_r ( (int)error_code, buffer, buffer_size );

    /* the glibc guys are sorta strange: the message may live outside of buffer */
    if ( msg != buffer )
    {
        string_copy_measure ( buffer, buffer_size, msg );
    }

#else

    int res = strerror_r ( (int)error_code, buffer, buffer_size );

    if ( res == EINVAL )
    {
        snprintf ( buffer, buffer_size,
                   "The value of errnum (%d) is not a valid error number",
                   (int)error_code );
    }
    else if ( res == ERANGE )
    {
        snprintf ( buffer, buffer_size,
                   "Insufficient storage was supplied to contain the error description string: buffer=%p, buffer_size=%zu",
                   (void *)buffer, buffer_size );
    }

#endif

    /* guarantee termination in case of truncation */
    buffer [ buffer_size - 1 ] = '\0';

    return string_size ( buffer );
}
