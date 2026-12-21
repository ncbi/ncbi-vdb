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

add_compile_definitions( __mod__="test/axf" )

if( NOT WIN32 )
    set( ADDITIONAL_LIBS "m" )
else()
    set( ADDITIONAL_LIBS "" )
    # warning C5039: 'XXX': pointer or reference to potentially throwing function passed to extern C function under -EHc.
    set_source_files_properties(test-RestoreRead PROPERTIES COMPILE_FLAGS "/wd5039")
endif()

# Build slow-spawner (.dylib on macOS, .so on Linux)
add_library(slow-spawner SHARED slow-spawner.c)

if(WIN32)
    target_link_libraries(slow-spawner PRIVATE psapi)
endif()

# Register test executable and wire up slow-spawner per platform
if(WIN32)
    AddExecutableTest( Test_Axf_refload
    "test-refload" "${COMMON_LIBS_READ};${ADDITIONAL_LIBS};slow-spawner" )
    if(MSVC)
        target_link_options(
            Test_Axf_refload PRIVATE "/INCLUDE:slow_spawner_init")
    else()
        target_link_options(
            Test_Axf_refload PRIVATE "-Wl,--undefined=slow_spawner_init")
    endif()
else()
  AddExecutableTest (
    Test_Axf_refload "test-refload" "${COMMON_LIBS_READ};${ADDITIONAL_LIBS}" )

  # Ensure slow-spawner is built before running tests
  add_dependencies(Test_Axf_refload slow-spawner)

  # Attach the platform-specific preload variable to CTest
  if(APPLE)
        set_tests_properties( Test_Axf_refload PROPERTIES
            ENVIRONMENT "DYLD_INSERT_LIBRARIES=$<TARGET_FILE:slow-spawner>"
        )
  else()
        set_tests_properties( Test_Axf_refload PROPERTIES
            ENVIRONMENT "LD_PRELOAD=$<TARGET_FILE:slow-spawner>"
        )
  endif()
endif()

AddExecutableTest( Test_Axf_RestoreRead
    "test-RestoreRead" "${COMMON_LIBS_READ};${ADDITIONAL_LIBS}" )
