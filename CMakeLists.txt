cmake_minimum_required(VERSION 3.13)

# The public version macros also serve consumers that never run CMake.
set(gint_version_header "${CMAKE_CURRENT_SOURCE_DIR}/src/gint/prelude.hpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${gint_version_header}")
set(gint_version_parts "")
foreach(part IN ITEMS MAJOR MINOR PATCH)
    file(STRINGS "${gint_version_header}" definition REGEX "^#define GINT_VERSION_${part} (0|[1-9][0-9]*)$")
    list(LENGTH definition count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "Expected one decimal GINT_VERSION_${part} in ${gint_version_header}")
    endif()
    string(REGEX REPLACE "^.* " "" value "${definition}")
    list(APPEND gint_version_parts "${value}")
endforeach()
string(REPLACE ";" "." gint_version "${gint_version_parts}")

project(gint
    VERSION "${gint_version}"
    DESCRIPTION "Fixed-width, strict-semantics, header-only wide integers for C++11"
    HOMEPAGE_URL "https://github.com/KodiakAS/gint"
    LANGUAGES CXX
)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/gintCompilerContract.cmake")

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

include(GNUInstallDirs)

add_library(gint INTERFACE)
add_library(gint::gint ALIAS gint)
set_target_properties(gint PROPERTIES EXPORT_NAME gint)
target_compile_features(gint INTERFACE cxx_std_11)
target_include_directories(gint INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

add_library(gint_checked INTERFACE)
add_library(gint::checked ALIAS gint_checked)
set_target_properties(gint_checked PROPERTIES EXPORT_NAME checked)
target_link_libraries(gint_checked INTERFACE gint)
target_compile_definitions(gint_checked INTERFACE GINT_ENABLE_DIVZERO_CHECKS)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(GINT_IS_TOP_LEVEL ON)
else()
    set(GINT_IS_TOP_LEVEL OFF)
endif()

option(ENABLE_COVERAGE "Enable coverage reporting" OFF)
option(ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer for tests" OFF)
option(GINT_BUILD_TESTS "Build test suite" ${GINT_IS_TOP_LEVEL})
option(GINT_BUILD_BENCHMARKS "Build benchmarks" OFF)
option(GINT_BUILD_TESTS_CXX17 "Build C++17 test suite (gint_tests_cxx17)" OFF)
option(GINT_BUILD_TESTS_RELEASE "Build Release/O3 test suite (gint_tests_release)" ${GINT_IS_TOP_LEVEL})
option(GINT_INSTALL "Generate gint install rules" ${GINT_IS_TOP_LEVEL})

# Build every maintainable internal header as an independent translation unit.
# Keeping this as a normal CMake target is important: compiler Arg1, launchers,
# targets, sysroots, and directory/toolchain flags must all match the configured
# build instead of being reconstructed by a shell command.
if(GINT_IS_TOP_LEVEL OR GINT_BUILD_TESTS)
    file(GLOB_RECURSE GINT_INTERNAL_HEADERS
        CONFIGURE_DEPENDS
        LIST_DIRECTORIES false
        "${CMAKE_CURRENT_SOURCE_DIR}/src/gint/*.hpp"
    )
    if(NOT GINT_INTERNAL_HEADERS)
        message(FATAL_ERROR "No internal headers found under src/gint")
    endif()
    list(SORT GINT_INTERNAL_HEADERS)

    set(GINT_INTERNAL_HEADER_WRAPPER_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/generated/internal_headers"
    )
    file(MAKE_DIRECTORY "${GINT_INTERNAL_HEADER_WRAPPER_DIR}")
    set(GINT_INTERNAL_HEADER_WRAPPERS "")
    foreach(header IN LISTS GINT_INTERNAL_HEADERS)
        file(RELATIVE_PATH relative_header "${CMAKE_CURRENT_SOURCE_DIR}" "${header}")
        string(MD5 header_id "${relative_header}")
        file(TO_CMAKE_PATH "${header}" header_include_path)
        string(REPLACE "\"" "\\\"" header_include_path "${header_include_path}")
        set(wrapper "${GINT_INTERNAL_HEADER_WRAPPER_DIR}/${header_id}.cpp")
        file(WRITE "${wrapper}"
            "// Independently compile ${relative_header}.\n"
            "#include \"${header_include_path}\"\n"
        )
        list(APPEND GINT_INTERNAL_HEADER_WRAPPERS "${wrapper}")
    endforeach()

    add_library(gint_internal_headers_compile OBJECT EXCLUDE_FROM_ALL
        ${GINT_INTERNAL_HEADER_WRAPPERS}
    )
    set_target_properties(gint_internal_headers_compile PROPERTIES
        CXX_STANDARD 11
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_compile_options(gint_internal_headers_compile PRIVATE
        -Wall
        -Wextra
        -Werror
    )
    add_custom_target(gint-internal-headers-check
        DEPENDS gint_internal_headers_compile
        COMMENT "Checking independently parseable internal headers"
    )
endif()

# Developer-only convenience targets. The generated header is committed, so
# add_subdirectory/FetchContent/install consumers do not require Python.
if(GINT_IS_TOP_LEVEL)
    find_package(Python3 3.5 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_custom_target(gint-amalgamate
            COMMAND "${Python3_EXECUTABLE}" scripts/generate-amalgamation.py
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            COMMENT "Generating include/gint/gint.h"
        )
        add_custom_target(gint-amalgamate-check
            COMMAND "${Python3_EXECUTABLE}" scripts/generate-amalgamation.py --check
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            COMMENT "Checking include/gint/gint.h"
        )
    endif()
endif()

set(GINT_TEST_OPTIONS -O0 -g)
set(GINT_TEST_RELEASE_OPTIONS -O3 -DNDEBUG)
set(GINT_TEST_LINK_OPTIONS "")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    list(APPEND GINT_TEST_OPTIONS -Wall -Wextra -Werror)
endif()

if(ENABLE_COVERAGE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        list(APPEND GINT_TEST_OPTIONS --coverage)
        set(GINT_TEST_LINK_OPTIONS --coverage)
    endif()
endif()

if(ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        list(APPEND GINT_TEST_OPTIONS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
        list(APPEND GINT_TEST_LINK_OPTIONS -fsanitize=address,undefined)
    else()
        message(FATAL_ERROR "ENABLE_SANITIZERS requires GCC or Clang")
    endif()
endif()

if(GINT_BUILD_TESTS OR GINT_BUILD_BENCHMARKS)
    find_package(fmt CONFIG QUIET)
    if(NOT fmt_FOUND)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(fmt REQUIRED IMPORTED_TARGET GLOBAL fmt)
        add_library(fmt::fmt ALIAS PkgConfig::fmt)
    endif()
endif()

if(GINT_BUILD_TESTS)
    find_package(GTest REQUIRED)
    if(NOT TARGET GTest::gtest AND TARGET GTest::GTest)
        add_library(GTest::gtest INTERFACE IMPORTED)
        set_property(TARGET GTest::gtest PROPERTY INTERFACE_LINK_LIBRARIES GTest::GTest)
    endif()
    if(NOT TARGET GTest::gtest_main AND TARGET GTest::Main)
        add_library(GTest::gtest_main INTERFACE IMPORTED)
        set_property(TARGET GTest::gtest_main PROPERTY INTERFACE_LINK_LIBRARIES GTest::Main)
    endif()
    enable_testing()
    include(GoogleTest)
    include(CheckCXXCompilerFlag)

    # Generator/compiler agreement is a maintainer test. Compile both forms as
    # ordinary targets so compiler, target, sysroot, launcher and flags are the
    # ones configured for this build. Installed/subproject consumers with tests
    # disabled continue to have no Python or generation dependency.
    find_package(Python3 3.5 REQUIRED COMPONENTS Interpreter)
    set(GINT_AMALGAMATION_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/amalgamation/fixture")
    set(GINT_AMALGAMATION_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/amalgamation-fixture/include")
    set(GINT_AMALGAMATION_HEADER "${GINT_AMALGAMATION_INCLUDE}/gint/gint.hpp")
    add_custom_command(
        OUTPUT "${GINT_AMALGAMATION_HEADER}"
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/amalgamation/generate_fixture.py"
            --output-dir "${GINT_AMALGAMATION_INCLUDE}"
        DEPENDS
            scripts/generate-amalgamation.py
            tests/amalgamation/generate_fixture.py
            "${GINT_AMALGAMATION_FIXTURE}/src/gint/gint.hpp"
            "${GINT_AMALGAMATION_FIXTURE}/src/gint/shared.hpp"
            "${GINT_AMALGAMATION_FIXTURE}/src/gint/left.hpp"
            "${GINT_AMALGAMATION_FIXTURE}/src/gint/right.hpp"
        VERBATIM
    )
    add_custom_target(gint_amalgamation_fixture DEPENDS "${GINT_AMALGAMATION_HEADER}")
    foreach(branch 0 1)
        foreach(kind graph flat)
            set(target "gint_amalgamation_${kind}_${branch}")
            add_executable(${target} tests/amalgamation/compiler_contract.cpp)
            set_target_properties(${target} PROPERTIES
                CXX_STANDARD 11
                CXX_STANDARD_REQUIRED YES
                CXX_EXTENSIONS NO
            )
            target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
            target_compile_definitions(${target} PRIVATE "FIXTURE_BRANCH=${branch}")
            if(kind STREQUAL "graph")
                target_include_directories(${target} PRIVATE "${GINT_AMALGAMATION_FIXTURE}/src")
            else()
                # The flat target sees no internal source include directory.
                target_include_directories(${target} PRIVATE "${GINT_AMALGAMATION_INCLUDE}")
                add_dependencies(${target} gint_amalgamation_fixture)
            endif()
        endforeach()
        add_test(NAME generator.compiler_equivalence_${branch}
            COMMAND ${CMAKE_COMMAND}
                "-DGINT_GRAPH_EXECUTABLE=$<TARGET_FILE:gint_amalgamation_graph_${branch}>"
                "-DGINT_FLAT_EXECUTABLE=$<TARGET_FILE:gint_amalgamation_flat_${branch}>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/check_amalgamation_equivalence.cmake"
        )
    endforeach()

    add_test(
        NAME consumer.internal_headers
        COMMAND ${CMAKE_COMMAND}
            --build "${CMAKE_CURRENT_BINARY_DIR}"
            --target gint-internal-headers-check
            --config "$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,Debug>"
    )
    add_test(
        NAME consumer.internal_headers_script
        COMMAND bash
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/check_internal_headers_script.sh"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-internal-headers.sh"
            "${CMAKE_CURRENT_BINARY_DIR}/internal-header-script-contract"
    )

    function(add_gint_consumer_test target source standard)
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE gint::gint)
        set_target_properties(${target} PROPERTIES
            CXX_STANDARD ${standard}
            CXX_STANDARD_REQUIRED YES
            CXX_EXTENSIONS NO
        )
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
        endif()
        add_test(NAME consumer.${target} COMMAND ${target})
    endfunction()

    function(add_gint_internal_graph_test target source)
        add_executable(${target} ${source})
        target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        set_target_properties(${target} PROPERTIES
            CXX_STANDARD 11
            CXX_STANDARD_REQUIRED YES
            CXX_EXTENSIONS NO
        )
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
        endif()
        add_test(NAME consumer.${target} COMMAND ${target})
    endfunction()

    # Give clangd and other compile-database consumers a real translation unit
    # rooted in the maintainable internal header graph. Separate translation
    # units keep the supported feature configurations visible in
    # compile_commands.json. These targets are developer-only and are neither
    # exported nor installed.
    add_gint_internal_graph_test(gint_internal_header_graph tests/consumer/internal_header_graph.cpp)

    add_gint_internal_graph_test(
        gint_internal_header_graph_integer_layers
        tests/consumer/internal_header_graph_integer_layers.cpp
    )

    add_gint_internal_graph_test(gint_internal_header_graph_fmt tests/consumer/internal_header_graph_fmt.cpp)
    target_compile_definitions(gint_internal_header_graph_fmt PRIVATE GINT_ENABLE_FMT)
    target_link_libraries(gint_internal_header_graph_fmt PRIVATE fmt::fmt)

    add_gint_internal_graph_test(
        gint_internal_header_graph_fmt_include_order
        tests/consumer/internal_header_graph_fmt_include_order.cpp
    )
    target_compile_definitions(gint_internal_header_graph_fmt_include_order PRIVATE GINT_ENABLE_FMT)
    target_link_libraries(gint_internal_header_graph_fmt_include_order PRIVATE fmt::fmt)

    add_gint_internal_graph_test(gint_internal_header_graph_checked tests/consumer/internal_header_graph_checked.cpp)
    target_link_libraries(gint_internal_header_graph_checked PRIVATE gint::checked)

    add_gint_internal_graph_test(
        gint_internal_header_graph_checked_no_exceptions
        tests/consumer/internal_header_graph_checked_no_exceptions.cpp
    )
    target_link_libraries(gint_internal_header_graph_checked_no_exceptions PRIVATE gint::checked)
    target_compile_options(gint_internal_header_graph_checked_no_exceptions PRIVATE -fno-exceptions)

    set(GINT_ODR_STATIC_SOURCES
        tests/consumer/odr_static_members.cpp
        tests/consumer/odr_static_members_other.cpp
    )
    add_gint_consumer_test(gint_consumer_odr_cxx11 "${GINT_ODR_STATIC_SOURCES}" 11)
    add_gint_consumer_test(gint_consumer_odr_cxx14 "${GINT_ODR_STATIC_SOURCES}" 14)
    add_gint_consumer_test(gint_consumer_header_contract tests/consumer/header_contract.cpp 11)
    set(gint_expected_version_macros
        GINT_EXPECT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        GINT_EXPECT_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        GINT_EXPECT_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    )
    target_compile_definitions(gint_consumer_header_contract PRIVATE ${gint_expected_version_macros})

    # Use the configured compiler target, including toolchain and architecture flags.
    # The object build exercises the assembler, where Intel operand-size errors surface.
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
#ifndef __x86_64__
#error x86-64 target required
#endif
int main() { return 0; }
" GINT_TARGET_IS_X86_64)
    if(GINT_TARGET_IS_X86_64)
        add_library(gint_consumer_header_contract_intel OBJECT tests/consumer/header_contract.cpp)
        set_target_properties(gint_consumer_header_contract_intel PROPERTIES
            CXX_STANDARD 11
            CXX_STANDARD_REQUIRED YES
            CXX_EXTENSIONS NO
        )
        target_link_libraries(gint_consumer_header_contract_intel PRIVATE gint::gint)
        target_compile_definitions(
            gint_consumer_header_contract_intel PRIVATE GINT_TEST_INTEL_ASM ${gint_expected_version_macros}
        )
        target_compile_options(gint_consumer_header_contract_intel PRIVATE -O3 -Wall -Wextra -Werror -masm=intel)
    endif()

    function(add_gint_std_contract standard minimum)
        foreach(flag IN LISTS ARGN)
            string(MAKE_C_IDENTIFIER "GINT_HAS_${flag}" flag_check)
            check_cxx_compiler_flag("${flag}" ${flag_check})
            if(${flag_check})
                set(target gint_consumer_std_contract_cxx${standard})
                add_executable(${target} tests/consumer/std_contract.cpp)
                # The probed flag selects the dialect even when the parent sets
                # a default CXX_STANDARD or CMake 3.13 doesn't know the dialect.
                set_property(TARGET ${target} PROPERTY CXX_STANDARD)
                set_property(TARGET ${target} PROPERTY CXX_EXTENSIONS)
                target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
                target_compile_definitions(${target} PRIVATE "GINT_EXPECT_CXX_MIN=${minimum}")
                target_compile_options(${target} PRIVATE "${flag}" -Wall -Wextra -Wdeprecated-declarations -Werror)
                add_test(NAME consumer.${target} COMMAND ${target})
                return()
            endif()
        endforeach()
    endfunction()

    add_gint_std_contract(14 201402L -std=c++14)
    # GCC 6 reports a draft __cplusplus value even with -std=c++17.
    add_gint_std_contract(17 201500L -std=c++17)
    # Accept the draft __cplusplus values from c++2a/c++2b mode as well.
    add_gint_std_contract(20 201709L -std=c++20 -std=c++2a)
    add_gint_std_contract(23 202100L -std=c++23 -std=c++2b)

    add_gint_consumer_test(gint_consumer_fmt_bounded_output tests/consumer/fmt_bounded_output.cpp 11)
    target_compile_definitions(gint_consumer_fmt_bounded_output PRIVATE GINT_ENABLE_FMT)
    target_link_libraries(gint_consumer_fmt_bounded_output PRIVATE fmt::fmt)
    add_gint_consumer_test(gint_consumer_gcc48_compat tests/consumer/gcc48_compat.cpp 11)
    add_gint_consumer_test(gint_consumer_no_exceptions tests/consumer/no_exceptions.cpp 11)
    target_compile_options(gint_consumer_no_exceptions PRIVATE -fno-exceptions)
    add_gint_consumer_test(gint_consumer_no_exceptions_checked tests/consumer/no_exceptions.cpp 11)
    target_link_libraries(gint_consumer_no_exceptions_checked PRIVATE gint::checked)
    target_compile_options(gint_consumer_no_exceptions_checked PRIVATE -fno-exceptions)

    set(GINT_CONFIG_ISOLATION_OBJECTS)
    foreach(source IN ITEMS config_checked config_unchecked config_gcc_tuned config_isolation_main)
        set(target gint_consumer_${source})
        add_library(${target} OBJECT tests/consumer/${source}.cpp)
        set_target_properties(${target} PROPERTIES
            CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
        target_link_libraries(${target} PRIVATE gint::gint)
        list(APPEND GINT_CONFIG_ISOLATION_OBJECTS "$<TARGET_OBJECTS:${target}>")
    endforeach()
    add_gint_consumer_test(gint_consumer_config_isolation "${GINT_CONFIG_ISOLATION_OBJECTS}" 11)
    list(REVERSE GINT_CONFIG_ISOLATION_OBJECTS)
    add_gint_consumer_test(gint_consumer_config_isolation_reversed "${GINT_CONFIG_ISOLATION_OBJECTS}" 11)

    add_test(NAME consumer.header_contract_negative
        COMMAND ${CMAKE_COMMAND}
            -DGINT_CXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            "-DGINT_CXX_COMPILER_ARG1=${CMAKE_CXX_COMPILER_ARG1}"
            -DGINT_EXPECT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
            -DGINT_EXPECT_VERSION_MINOR=${PROJECT_VERSION_MINOR}
            -DGINT_EXPECT_VERSION_PATCH=${PROJECT_VERSION_PATCH}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/check_header_contract.cmake
    )
    add_test(NAME consumer.cmake_compiler_contract
        COMMAND ${CMAKE_COMMAND}
            -DGINT_CXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/check_cmake_compiler_contract.cmake
    )

    include("${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/prepare_consumer.cmake")
    add_test(NAME consumer.toolchain_forwarding
        COMMAND ${CMAKE_COMMAND}
            "-DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DGINT_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DGINT_TEST_GENERATOR=${CMAKE_GENERATOR}"
            "-DGINT_CXX_COMPILER_ARG1=${CMAKE_CXX_COMPILER_ARG1}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/check_consumer_toolchain.cmake
    )

    add_test(NAME consumer.subproject
        COMMAND ${CMAKE_COMMAND}
            ${GINT_CONSUMER_BUILD_ARGS}
            -DGINT_CONSUMER_KIND=subproject
            -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
    )
    if(GINT_INSTALL)
        math(EXPR GINT_TEST_NEWER_PATCH "${PROJECT_VERSION_PATCH} + 1")
        if(PROJECT_VERSION_MINOR GREATER 0)
            math(EXPR GINT_TEST_OTHER_MINOR "${PROJECT_VERSION_MINOR} - 1")
        else()
            math(EXPR GINT_TEST_OTHER_MINOR "${PROJECT_VERSION_MINOR} + 1")
        endif()
        set(GINT_PACKAGE_TEST_INSTALL_ARGS
            -DGINT_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}
            -DGINT_INSTALL_INCLUDE_DIR=${CMAKE_INSTALL_INCLUDEDIR}
            -DGINT_INSTALL_LIBDIR=${CMAKE_INSTALL_LIBDIR}
            -DGINT_INSTALL_DATADIR=${CMAKE_INSTALL_DATADIR}
        )

        add_test(NAME consumer.package.stage
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/stage_package.cmake
        )
        set_tests_properties(consumer.package.stage PROPERTIES FIXTURES_SETUP gint_package_stage)

        add_test(NAME consumer.package
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_CONSUMER_KIND=package
                -DGINT_EXPECT_PACKAGE_VERSION=${PROJECT_VERSION}
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
        )
        add_test(NAME consumer.package.version_exact
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_CONSUMER_KIND=package
                -DGINT_CONSUMER_CASE=package-version-exact
                -DGINT_PACKAGE_VERSION=${PROJECT_VERSION}
                -DGINT_PACKAGE_VERSION_EXACT=ON
                -DGINT_EXPECT_PACKAGE_VERSION=${PROJECT_VERSION}
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
        )
        add_test(NAME consumer.package.version_compatible
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_CONSUMER_KIND=package
                -DGINT_CONSUMER_CASE=package-version-compatible
                -DGINT_PACKAGE_VERSION=${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
                -DGINT_EXPECT_PACKAGE_VERSION=${PROJECT_VERSION}
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
        )
        add_test(NAME consumer.package.version_newer_rejected
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_CONSUMER_KIND=package
                -DGINT_CONSUMER_CASE=package-version-newer-rejected
                -DGINT_PACKAGE_VERSION=${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${GINT_TEST_NEWER_PATCH}
                -DGINT_EXPECT_CONFIGURE_FAILURE=ON
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
        )
        add_test(NAME consumer.package.version_other_minor_rejected
            COMMAND ${CMAKE_COMMAND}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_CONSUMER_KIND=package
                -DGINT_CONSUMER_CASE=package-version-other-minor-rejected
                -DGINT_PACKAGE_VERSION=${PROJECT_VERSION_MAJOR}.${GINT_TEST_OTHER_MINOR}
                -DGINT_EXPECT_CONFIGURE_FAILURE=ON
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/run_consumer.cmake
        )
        set_tests_properties(
            consumer.package
            consumer.package.version_exact
            consumer.package.version_compatible
            consumer.package.version_newer_rejected
            consumer.package.version_other_minor_rejected
            PROPERTIES FIXTURES_REQUIRED gint_package_stage
        )
        add_test(NAME consumer.package.compiler_contract
            COMMAND ${CMAKE_COMMAND}
                -DGINT_CXX_COMPILER=${CMAKE_CXX_COMPILER}
                ${GINT_PACKAGE_TEST_INSTALL_ARGS}
                ${GINT_CONSUMER_BUILD_ARGS}
                -DGINT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DGINT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/check_installed_compiler_contract.cmake
        )
    endif()

    # Aggregate core unit tests into a single executable for readability and speed.
    # Divzero-check variants use separate executables because the macro policy is
    # target-wide at runtime and must not be mixed inside one test binary.
    set(GINT_TEST_SOURCES
        tests/arithmetic_basic_test.cpp
        tests/integer_storage_test.cpp
        tests/arithmetic_divmod_test.cpp
        tests/arithmetic_mul_test.cpp
        tests/bitwise_test.cpp
        tests/comparison_test.cpp
        tests/construction_test.cpp
        tests/conversion_test.cpp
        tests/float_interop_edge_test.cpp
        tests/fmt_support_test.cpp
        tests/hash_test.cpp
        tests/numeric_limits_test.cpp
        tests/property_test.cpp
        tests/shift_test.cpp
        tests/stream_test.cpp
    )

    if(ENABLE_SANITIZERS)
        add_custom_target(gint_sanitized_tests)
        set(GINT_SANITIZED_TEST_PROPERTIES PROPERTIES LABELS gint_sanitized)
    endif()

    function(gint_apply_test_options target)
        target_compile_options(${target} PRIVATE ${GINT_TEST_OPTIONS})
        if(GINT_TEST_LINK_OPTIONS)
            target_link_options(${target} PRIVATE ${GINT_TEST_LINK_OPTIONS})
        endif()
        if(ENABLE_SANITIZERS)
            add_dependencies(gint_sanitized_tests ${target})
        endif()
    endfunction()

    # Keep each policy/optimization variant in its own executable. Only the
    # target setup is shared; Release intentionally omits debug instrumentation.
    function(add_gint_unit_test target sources standard prefix)
        cmake_parse_arguments(TEST "RELEASE" "" "DEFINITIONS;LIBRARIES" ${ARGN})
        add_executable(${target} ${sources})
        if(standard EQUAL 11)
            target_sources(${target} PRIVATE tests/consumer/cxx11_test_mode.cpp)
        endif()
        target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
        set_target_properties(${target} PROPERTIES
            CXX_STANDARD ${standard} CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        if(TEST_RELEASE)
            target_compile_options(${target} PRIVATE ${GINT_TEST_RELEASE_OPTIONS})
        else()
            gint_apply_test_options(${target})
            set(test_properties ${GINT_SANITIZED_TEST_PROPERTIES})
        endif()
        target_compile_definitions(${target} PRIVATE ${TEST_DEFINITIONS})
        target_link_libraries(${target} PRIVATE GTest::gtest_main ${TEST_LIBRARIES})
        gtest_discover_tests(${target}
            TEST_PREFIX "${prefix}" NO_PRETTY_VALUES DISCOVERY_TIMEOUT 60 ${test_properties})
    endfunction()

    set(GINT_CORE_TEST_ARGS DEFINITIONS GINT_ENABLE_FMT GINT_TEST_ACCESS LIBRARIES fmt::fmt)
    set(GINT_FASTPATH_TEST_ARGS DEFINITIONS GINT_GCC_TUNED_PATHS=1 GINT_CLANG_TUNED_PATHS=0)
    add_gint_unit_test(gint_tests "${GINT_TEST_SOURCES}" 11 "" ${GINT_CORE_TEST_ARGS})

    # Exercise the same C++11 cases under O3 to catch optimization-sensitive bugs.
    if(GINT_BUILD_TESTS_RELEASE AND NOT ENABLE_COVERAGE)
        add_gint_unit_test(gint_tests_release "${GINT_TEST_SOURCES}" 11 "release."
            RELEASE ${GINT_CORE_TEST_ARGS})
    endif()

    add_gint_unit_test(gint_tests_no_divzero_checks tests/divzero_unchecked_test.cpp 11 "no_divzero_checks.")
    add_gint_unit_test(gint_tests_no_divzero_checks_fastpaths tests/divzero_unchecked_test.cpp 11
        "no_divzero_checks_fastpaths." ${GINT_FASTPATH_TEST_ARGS})

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        foreach(policy IN ITEMS checked unchecked)
            set(target gint_divzero_${policy}_dso)
            add_library(${target} SHARED tests/divzero_dso_library.cpp)
            target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
            set_target_properties(${target} PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
            gint_apply_test_options(${target})
        endforeach()
        target_compile_definitions(gint_divzero_checked_dso PRIVATE GINT_ENABLE_DIVZERO_CHECKS)

        add_executable(gint_tests_divzero_dso tests/divzero_dso_loader_test.cpp tests/consumer/cxx11_test_mode.cpp)
        target_compile_definitions(gint_tests_divzero_dso
            PRIVATE
                GINT_DSO_CHECKED_PATH="$<TARGET_FILE:gint_divzero_checked_dso>"
                GINT_DSO_UNCHECKED_PATH="$<TARGET_FILE:gint_divzero_unchecked_dso>"
        )
        set_target_properties(gint_tests_divzero_dso PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        gint_apply_test_options(gint_tests_divzero_dso)
        target_link_libraries(gint_tests_divzero_dso PRIVATE GTest::gtest_main ${CMAKE_DL_LIBS})
        add_dependencies(gint_tests_divzero_dso gint_divzero_checked_dso gint_divzero_unchecked_dso)
        gtest_discover_tests(gint_tests_divzero_dso
            TEST_PREFIX divzero_dso.
            NO_PRETTY_VALUES
            DISCOVERY_TIMEOUT 60
            ${GINT_SANITIZED_TEST_PROPERTIES}
        )
    endif()

    add_gint_unit_test(gint_tests_gcc_tuned_fastpaths tests/gcc_tuned_fastpaths_test.cpp 11
        "gcc_tuned_fastpaths." ${GINT_FASTPATH_TEST_ARGS})
    add_gint_unit_test(gint_tests_divzero_checks tests/exceptions_overflow_test.cpp 11 "divzero_checks.")

    # Optionally compile the core unit test suite under C++17 when explicitly enabled.
    if(GINT_BUILD_TESTS_CXX17)
        check_cxx_compiler_flag("-std=c++17" HAS_CXX17)
        if(HAS_CXX17)
            add_gint_unit_test(gint_tests_cxx17 "${GINT_TEST_SOURCES}" 17 "cxx17." ${GINT_CORE_TEST_ARGS})
        endif()
    endif()
endif()

if(GINT_BUILD_BENCHMARKS)
    include(CheckCXXCompilerFlag)
    find_package(benchmark CONFIG REQUIRED)

    set(GINT_BENCH_COMPILE_OPTIONS -O3 -DNDEBUG)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
        check_cxx_compiler_flag("-mno-outline" GINT_HAS_MNO_OUTLINE)
        if(GINT_HAS_MNO_OUTLINE)
            list(APPEND GINT_BENCH_COMPILE_OPTIONS -mno-outline)
        endif()
    endif()

    function(add_gint_bench_target target bits compare)
        add_executable(${target}
            bench/benchmark_int256.cpp
        )
        set_target_properties(${target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        target_include_directories(${target} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        )
        target_compile_definitions(${target} PRIVATE GINT_ENABLE_FMT GINT_BENCH_BITS=${bits})
        if(compare)
            target_compile_definitions(${target} PRIVATE GINT_ENABLE_CH_COMPARE GINT_ENABLE_BOOST_COMPARE)
        endif()
        # fmt may export a shared include directory containing another benchmark.h.
        target_link_libraries(${target} PRIVATE benchmark::benchmark fmt::fmt)
        target_compile_options(${target} PRIVATE ${GINT_BENCH_COMPILE_OPTIONS})
    endfunction()

    foreach(bits IN ITEMS 128 256 512 1024)
        add_gint_bench_target(perf_benchmark_int${bits} ${bits} OFF)
        add_gint_bench_target(perf_compare_int${bits} ${bits} ON)
    endforeach()

endif()

if(GINT_INSTALL)
    include(CMakePackageConfigHelpers)

    install(TARGETS gint gint_checked EXPORT gintTargets)
    install(FILES
        include/gint/gint.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gint
    )
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/gint)
    install(EXPORT gintTargets
        FILE gintTargets.cmake
        NAMESPACE gint::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gint
    )
    install(FILES cmake/gintCompilerContract.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gint
    )

    configure_package_config_file(
        cmake/gintConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/gintConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gint
    )

    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/gintConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/gintConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/gintConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gint
    )
endif()
