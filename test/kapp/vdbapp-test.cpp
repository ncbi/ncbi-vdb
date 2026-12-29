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

#include <kapp/vdbapp.h>
#include <../libs/kapp/vdbapp-priv.h>

#include <ktst/unit_test.hpp>

#include <kproc/procmgr.h>
#include <klib/klib-priv.h>
#include <klib/log.h>
#include <klib/debug.h>
#include <klib/status.h>
#include <kns/manager.h>

using namespace std;
using namespace ncbi::NK;

const char* TEST_HASH = "123";

TEST_SUITE(VDBAppTestSuite);

TEST_CASE(NotQuitting)
{
    REQUIRE( ! Quitting() );
}

TEST_CASE(NoHangUp)
{
    REQUIRE_RC( Hangup() );
}
TEST_CASE(SignalNoHup_ignored)
{
    REQUIRE_RC( SignalNoHup() );
}

TEST_CASE(ProcMgrInitialized)
{
    KProcMgr * mgr = nullptr;
    REQUIRE_RC( KProcMgrMakeSingleton( & mgr ) );
    REQUIRE_NOT_NULL( mgr );
    REQUIRE_RC( KProcMgrRelease( mgr ) );
}

TEST_CASE(UserAgentInitialized)
{
    const char * agent = nullptr;
    REQUIRE_RC( KNSManagerGetUserAgent( & agent ) );
    REQUIRE_NOT_NULL( agent );
    // cout<<agent<<endl;
    REQUIRE_NE( string::npos, string(agent).find("sra-toolkit Test_VDBAPP") );
}

TEST_CASE(KnsQuittingInitialized)
{
    REQUIRE_NOT_NULL( (void*)KNSManagerGetQuitting( nullptr ) );
}

TEST_CASE(ReportsInitialized)
{
    ver_t version = 0;
    REQUIRE_RC( ReportGetVersion( & version ) );
    REQUIRE_EQ( GetKAppVersion(), version );
}

TEST_CASE(Args_Make_NullArgv0)
{
    Args * args;
    REQUIRE_RC_FAIL( ArgsMakeAndHandle( &args, 0, nullptr, 0, nullptr, 0 ) );
}

TEST_CASE(Args_Make_Release)
{
    Args * args;
    char v0[] = "path";
    char * argv[] = { v0 };
    REQUIRE_RC( ArgsMakeAndHandle( &args, 1, argv, 0, nullptr, 0 ) );
    REQUIRE_RC( ArgsRelease( args ) );
}

#if WIN32
TEST_CASE(SignalHup_ignored)
{
    REQUIRE_RC_FAIL( SignalHup() ); // would not return on Unix
}

TEST_CASE(WCharConversion)
{
    wchar_t * wargv[] = {L"wide string 0", L"wide string 1"};
    int wargc = 2;
    VDB::Application app(wargc, wargv, TEST_HASH);
    REQUIRE_EQ( string("wide string 0"), string(app.getArgV()[0]) );
    REQUIRE_EQ( string("wide string 1"), string(app.getArgV()[1]) );
}

TEST_CASE(WCharConversion_BadArgs)
{
    wchar_t* wargv[] = { L"wide string 0", L"wide string 1", NULL };
    int wargc = 20;
    VDB::Application app(wargc, wargv, TEST_HASH);
    REQUIRE_RC_FAIL( app.getRc() );
}

#endif

// handling of standard options

bool usage_called = false;
extern "C"
{
    rc_t CC usage(const Args* args)
    {
        usage_called = true;
        return 0;
    }

    rc_t CC summary(const char* prog_name)
    {
        return 0;
    }
}

TEST_CASE(App_HandleStandardOptions_None)
{
    SetUsage( usage );
    usage_called = false;
    int argc = 1;
    const char* argv[] = { GetName() };
    VDB::Application app( argc, (char**)argv, TEST_HASH );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE( ! usage_called );
    REQUIRE_EQ( 1, app.getArgC() );

    REQUIRE_EQ( string( TEST_HASH ), string( GetSraToolsHash() ) );
}

TEST_CASE(App_HandleStandardOptions_Help)
{
    SetUsage( usage );
    usage_called = false;
    int argc = 2;
    const char* argv[] = { GetName(), "-h" };
    VDB::Application app( argc, (char**)argv, TEST_HASH );
    exit_after_help_or_version = false;
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE( usage_called );
    REQUIRE_EQ( 1, app.getArgC() ); // -h filtered out
}

TEST_CASE(App_HandleStandardOptions_Version)
{
    int argc = 2;
    const char* argv[] = { GetName(), "-V" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    exit_after_help_or_version = false;
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE_EQ( 1, app.getArgC() ); // -V filtered out
}

TEST_CASE(App_HandleStandardOptions_Log)
{
    int argc = 3;
    const char* argv[] = { GetName(), "-L", "int" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE_EQ( (int)klogInt, (int)KLogLevelGet() );
    REQUIRE_EQ( 1, app.getArgC() ); // "-L int" filtered out
}

TEST_CASE(App_HandleStandardOptions_Verbose)
{
    int argc = 2;
    const char* argv[] = { GetName(), "-vvv" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE_EQ( 3, (int)KStsLevelGet() );
    REQUIRE_EQ( 1, app.getArgC() ); // "-vvv" filtered out
}

#if _DEBUGGING

TEST_CASE(App_HandleStandardOptions_Debug_Short)
{
    int argc = 2;
    const char* argv[] = { GetName(), "-+KDB" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE( KDbgTestModConds( DBG_KDB, DBG_FLAG(DBG_KDB_KDB) ) );
    REQUIRE_EQ( 1, app.getArgC() ); // "-+KDB" filtered out
}

TEST_CASE(App_HandleStandardOptions_Debug_Long)
{
    int argc = 3;
    const char* argv[] = { GetName(), "--debug", "KDB" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE( KDbgTestModConds( DBG_KDB, DBG_FLAG(DBG_KDB_KDB) ) );
    REQUIRE_EQ( 1, app.getArgC() ); // "--debug KDB" filtered out
}

#endif

TEST_CASE(App_HandleStandardOptions_Unknown)
{   // ignore unknown arguments
    int argc = 2;
    const char* argv[] = { GetName(), "--whoami" };
    VDB::Application app( argc, (char**)argv, TEST_HASH  );
    REQUIRE_RC( app.HandleStandardOptions( usage, summary ) );
    REQUIRE_EQ( 2, app.getArgC() ); // unchanged
}

TEST_CASE(Args_SetEnvVariable)
{
    REQUIRE_RC( ArgsSetEnvVariable( "VDBAPP_TEST_PARAM_BITS", "0x1234" ) );
    const char * v = getenv( "VDBAPP_TEST_PARAM_BITS" );
    REQUIRE_NOT_NULL( v );
    REQUIRE_EQ( string( "0x1234" ), string( v ) );

    // overwrites an existing value
    REQUIRE_RC( ArgsSetEnvVariable( "VDBAPP_TEST_PARAM_BITS", "0x5678" ) );
    REQUIRE_EQ( string( "0x5678" ), string( getenv( "VDBAPP_TEST_PARAM_BITS" ) ) );
}

TEST_CASE(Args_SetEnvVariable_BadArgs)
{
    REQUIRE_RC_FAIL( ArgsSetEnvVariable( nullptr, "x" ) );
    REQUIRE_RC_FAIL( ArgsSetEnvVariable( "NAME", nullptr ) );
    REQUIRE_RC_FAIL( ArgsSetEnvVariable( "", "x" ) );
    REQUIRE_RC_FAIL( ArgsSetEnvVariable( "BAD=NAME", "x" ) );
}

int main(int argc, char* argv[])
{
    return VDBAppTestSuite(argc, argv);
}
