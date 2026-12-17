# ===========================================================================
#
#                            PUBLIC DOMAIN NOTICE
#               National Center for Biotechnology Information
#
#  This software/database is a "United States Government Work" under the
#  terms of the United States Copyright Act.  It was written as part of
#  the author's official duties as a United States Government employee and
#  thus cannot be copyrighted.  This software/database is freely available
#  to the public for use. The National Library of Medicine and the U.S.
#  Government have not placed any restriction on its use or reproduction.
#
#  Although all reasonable efforts have been taken to ensure the accuracy
#  and reliability of the software and data, the NLM and the U.S.
#  Government do not and cannot warrant the performance or results that
#  may be obtained by using this software or data. The NLM and the U.S.
#  Government disclaim all warranties, express or implied, including
#  warranties of performance, merchantability or fitness for any particular
#  purpose.
#
#  Please cite the author in any work or product based on this material.
#
# ===========================================================================

add_compile_definitions( __mod__="test/vdb" )

AddExecutableTest( SlowTest_VDB_vdb "test-vdb" "${COMMON_LIBS_READ}" )

AddExecutableTest( Test_VDB_wvdb "test-wvdb" "${COMMON_LIBS_WRITE}" )
set_tests_properties(Test_VDB_wvdb PROPERTIES ENVIRONMENT VDB_CONFIG=${CMAKE_CURRENT_SOURCE_DIR}/kfg/empty)

AddExecutableTest(
         SlowTest_VDB_dependencies_dflt "test-dependencies_dflt" "${COMMON_LIBS_READ}" )
AddExecutableTest(
 Test_VDB_dependencies_404first "Test_VDB_dependencies_404first" "${COMMON_LIBS_READ}" )
AddExecutableTest(
           Test_VDB_dependencies_wgs "Test_VDB_dependencies_wgs" "${COMMON_LIBS_READ}" )

BuildExecutableForTest( test-VDBManagerGetObjVersion
    "test-VDBManagerGetObjVersion" "${COMMON_LIBS_READ}" )
add_test( NAME Test_VDBManagerGetObjVersion COMMAND test-VDBManagerGetObjVersion
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../vfs )

AddExecutableTest( Test_VDB_sparse_col_rw "test-sparse-col" "${COMMON_LIBS_WRITE}" )
set_tests_properties( Test_VDB_sparse_col_rw PROPERTIES FIXTURES_SETUP SPARSE_COL )

AddExecutableTest( Test_VDB_sparse_col_rd "test-sparse-col" "${COMMON_LIBS_READ}" )
target_compile_definitions(Test_VDB_sparse_col_rd PUBLIC READ_ONLY)
set_tests_properties(Test_VDB_sparse_col_rd PROPERTIES FIXTURES_REQUIRED SPARSE_COL )
if( RUN_SANITIZER_TESTS )
    target_compile_definitions(Test_VDB_sparse_col_rd_asan PUBLIC READ_ONLY)
    set_tests_properties(Test_VDB_sparse_col_rd_asan PROPERTIES FIXTURES_REQUIRED SPARSE_COL)
    target_compile_definitions(Test_VDB_sparse_col_rd_tsan PUBLIC READ_ONLY)
    set_tests_properties(Test_VDB_sparse_col_rd_tsan PROPERTIES FIXTURES_REQUIRED SPARSE_COL)
endif()

AddExecutableTest( Test_VDB_cache_PRIMER "run-cache-primer" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_blob_val "test-blob-val" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_VDB-3060 "test-VDB-3060" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_VDB-3061 "test-VDB-3061" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_bytecode "test-bytecode" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_database_cmn "test-database-cmn" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_view "test-view" "${COMMON_LIBS_WRITE};schema" )
AddExecutableTest( Test_VDB_wtablecursor "test-wtablecursor" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_view_cursor "test-view-cursor" "${COMMON_LIBS_WRITE};schema" )
AddExecutableTest( Test_VDB_VDB-4156 "test-VDB-4156" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_NodeDrop "test-VDB-NodeDrop" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_META_CMP_COPY "test-vdb-meta-cmp-copy" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_schema_priv "Test-VDB_schema_priv" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_TooBigMeta "test-VDB-TooBigMeta" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_link "test-link" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_text "test-textvdb" "${COMMON_LIBS_READ};kdbtext" )
AddExecutableTest( Test_VDB_linker "test-linker" "${COMMON_LIBS_WRITE}" )
AddExecutableTest( Test_VDB_quality "test-quality" "${COMMON_LIBS_READ}" )
AddExecutableTest( Test_VDB_includes "test-includes" "${COMMON_LIBS_READ}" )

# Slow tests
AddExecutableTest( SlowTest_VDB_tablecursor "test-tablecursor" "${COMMON_LIBS_READ}" )
AddExecutableTest( SlowTest_VDB_vdb-slow "test-vdb-slow" "${COMMON_LIBS_READ}" )
AddExecutableTest( SlowTest_VDB_wvdb-slow "test-wvdb-slow" "${COMMON_LIBS_WRITE}" )

BuildExecutableForTest( rowwritetest "rowwritetest" "${COMMON_LIBS_WRITE}" )
add_test( NAME Test_VDB_row_write COMMAND rowwritetest -t ${CMAKE_CURRENT_SOURCE_DIR}/db/Test_VDB_row_write )

AddExecutableTest(Test_VDB_SDL_caching_and_threads
                 "Test_VDB_SDL_caching_and_threads" "${COMMON_LIBS_READ}" )
AddExecutableTest(Test_VDB_use_after_sdl_cache_clean
                 "test-use-after-sdl-cache-clean" "${COMMON_LIBS_READ}" )

# temporaily disabled (see VDB-6355)
    # AddExecutableTest( Test_VDB_omdm "omdm-141-test" "${COMMON_LIBS_READ}" )
    # add_test( NAME SlowTest_VDB_omdm_full COMMAND Test_VDB_omdm 0 30 10 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    # if( RUN_SANITIZER_TESTS )
    # # to manually run TSAN with suppressions:
    # # TSAN_OPTIONS="suppressions=$(pwd)/tsan_suppress.txt" make RUN_SANITIZER_TESTS=ON CTESTARGS="-R Test_VDB_omdm_tsan -V"
    # # TSAN_OPTIONS="suppressions=$(pwd)/tsan_suppress.txt" make RUN_SANITIZER_TESTS=ON slowtests CTESTARGS="-R SlowTest_VDB_omdm_full_tsan -V"
    #     add_test( NAME SlowTest_VDB_omdm_full_asan COMMAND ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Test_VDB_omdm_asan 0 30 10 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    #     add_test( NAME SlowTest_VDB_omdm_full_tsan COMMAND ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Test_VDB_omdm_tsan 0 30 10 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    # endif()

# endif()
# TODO: make sure runs are not cached in the user repository when running tests

# TODO: valgrind
