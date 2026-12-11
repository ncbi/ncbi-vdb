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
* A test designed to trigger a race condition
* in the `libs/axf/refseq.c` read module.
*
* It performs a read of the initial bases for [each] reference sequence
* using the same `RestoreRead` API employed by the `ref_restore_read` function
* which is also tested in `test/axf/test-RestoreRead.cpp`.
* [Each] new reference sequence is processed via the `load()`
* method of the `RefSeq` class, which initiates a background loading thread.
*/

#include <ktst/unit_test.hpp> // TEST_SUITE

#include <vdb/manager.h>
#include <vdb/table.h>

extern "C" {
#include "../../libs/axf/restore-read.h"
}

#include <cstdio>
#include <cstring>

TEST_SUITE(RefLoadSuite)

TEST_CASE(RefLoad) {
    VDBManager const* mgr(nullptr);
    REQUIRE_RC(VDBManagerMakeRead(&mgr, nullptr));
    rc_t rc(0);

    RestoreRead* rr(RestoreReadMake(mgr, &rc));
    REQUIRE_NOT_NULL(rr);
    REQUIRE_RC(rc);

    const char* argv[] = { "KN707616.1" };

    for (unsigned i = 0; i < sizeof argv/ sizeof argv[0]; ++i) {
        uint8_t bases[5000];
        unsigned nread(0);
        const char* seq_id(argv[i]);
        REQUIRE_RC(RestoreReadGetSequence(rr, 0, sizeof bases,
            bases, strlen(seq_id), seq_id, &nread, nullptr));
        printf("%s rc=%u read=%u\n", seq_id, rc, nread);
        fflush(stdout);
    }

    RestoreReadFree(rr);

    REQUIRE_RC(VDBManagerRelease(mgr));
}

int main ( int argc, char *argv [] ) { return RefLoadSuite(argc, argv); }
