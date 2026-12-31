cmake_minimum_required(VERSION 3.20)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MESH_RELEASE_VERSION)
string(REGEX REPLACE "[\r\n]+$" "" MESH_RELEASE_VERSION "${MESH_RELEASE_VERSION}")
if(NOT MESH_RELEASE_VERSION MATCHES "^((0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*))(-rc[.][1-9][0-9]*)?$")
    message(FATAL_ERROR "Invalid Mesh VERSION")
endif()
project(Mesh VERSION "${CMAKE_MATCH_1}" LANGUAGES C)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/mesh/mesh.h" mesh_header_version REGEX "^#define MESH_VERSION_STRING ")
if(NOT mesh_header_version STREQUAL "#define MESH_VERSION_STRING \"${PROJECT_VERSION}\"")
    message(FATAL_ERROR "Mesh header and VERSION differ. Run python3 tools/mesh_version.py --write")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    include(CTest)
endif()

option(BUILD_SHARED_LIBS "Build Mesh as a shared library" OFF)
option(MESH_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(MESH_SANITIZE "Enable address and undefined-behavior sanitizers" OFF)
option(MESH_COVERAGE "Instrument GCC builds for gcov reports" OFF)
option(MESH_BUILD_BENCHMARKS "Build the comparative benchmark" OFF)
option(MESH_CHECK_REGISTRATIONS "Replay public call, import and export fixtures with fault and budget checks" OFF)

if(MESH_COVERAGE)
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU" OR MESH_SANITIZE)
        message(FATAL_ERROR "Use a separate GCC build for MESH_COVERAGE")
    endif()
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /fp:strict)
    if(MESH_WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off -frounding-math)
    if(MESH_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
endif()

if(MESH_SANITIZE)
    if(MSVC OR NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "MESH_SANITIZE requires a GNU-compatible ASan and UBSan toolchain")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Both build systems consume the same explicit list of library translation units.
set(mesh_manifest "${CMAKE_CURRENT_SOURCE_DIR}/cmake/library.sources")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mesh_manifest}")
file(STRINGS "${mesh_manifest}" mesh_sources)
add_library(mesh ${mesh_sources})
target_include_directories(mesh PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include/internal")
add_library(Mesh::mesh ALIAS mesh)
target_compile_features(mesh PUBLIC c_std_11)
target_include_directories(mesh PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
if(NOT MSVC)
    target_link_libraries(mesh PUBLIC m)
endif()
set_target_properties(mesh PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})
if(BUILD_SHARED_LIBS)
    set_target_properties(mesh PROPERTIES C_VISIBILITY_PRESET hidden)
    target_compile_definitions(mesh PRIVATE MESH_BUILDING_LIBRARY PUBLIC MESH_SHARED)
endif()

# A host using add_subdirectory needs only the library. Do not register
# Mesh tests, command-line development tools or install rules in its project.
if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    return()
endif()

option(MESH_BUILD_EXAMPLES "Build the worked public C clients" ${BUILD_TESTING})
if(MESH_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

add_executable(mesh_registry_dump EXCLUDE_FROM_ALL tools/mesh_registry_dump.c)
target_link_libraries(mesh_registry_dump PRIVATE Mesh::mesh)
if(BUILD_TESTING AND MESH_CHECK_REGISTRATIONS)
    add_library(mesh_registration_checks OBJECT tests/harness/registration_checks.c)
    if(MESH_SANITIZE)
        target_compile_definitions(mesh_registration_checks PRIVATE MESH_REPLAY_ASAN_UBSAN)
    endif()
    target_include_directories(mesh_registration_checks PRIVATE "${PROJECT_SOURCE_DIR}/tests/harness" "${CMAKE_CURRENT_SOURCE_DIR}/include/internal")
    target_link_libraries(mesh_registration_checks PRIVATE Mesh::mesh)
endif()
function(mesh_attach_registration_checks test_name)
    if(TARGET mesh_registration_checks)
        set(replay_header "${PROJECT_SOURCE_DIR}/tests/harness/replay.h")
        if(MSVC)
            target_compile_options(${test_name} PRIVATE "/FI${replay_header}")
        else()
            target_compile_options(${test_name} PRIVATE -include "${replay_header}")
        endif()
        target_link_libraries(${test_name} PRIVATE mesh_registration_checks)
    endif()
endfunction()
find_package(Python3 3.10 COMPONENTS Interpreter QUIET)
if(NOT Python3_Interpreter_FOUND AND (BUILD_TESTING OR MESH_BUILD_BENCHMARKS))
    message(STATUS "Python 3.10 or later unavailable. Skipping generated corpus and Python checks.")
endif()
if(Python3_Interpreter_FOUND)
    set(registry_generator "${PROJECT_SOURCE_DIR}/tools/mesh_registry_docs.py")
    set(registry_example_source "${PROJECT_BINARY_DIR}/mesh_registry_examples.c")
    file(GLOB registry_format_headers CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/include/mesh/formats/*.h")
    add_custom_command(OUTPUT "${registry_example_source}"
        COMMAND "${Python3_EXECUTABLE}" "${registry_generator}" --examples-c "${registry_example_source}"
        DEPENDS "${registry_generator}" ${registry_format_headers}
                tools/specialists.json tools/mesh_request_schemas.py tools/mesh_inventory.py
        VERBATIM)
    if(BUILD_TESTING)
        add_custom_target(mesh_registry_examples_source DEPENDS "${registry_example_source}")
        add_executable(mesh_registry_examples tests/harness/corpus.c)
        add_dependencies(mesh_registry_examples mesh_registry_examples_source)
        target_include_directories(mesh_registry_examples PRIVATE "${PROJECT_BINARY_DIR}")
        # Replay registration evidence once, in the complete registry test.
        set(corpus_target mesh_registry_examples)
        mesh_attach_registration_checks(mesh_registry_examples)
        if(TARGET mesh_registration_checks)
            target_compile_definitions(mesh_registry_examples PRIVATE MESH_REFERENCE_RECEIPTS)
            add_executable(mesh_corpus tests/harness/corpus.c)
            add_dependencies(mesh_corpus mesh_registry_examples_source)
            target_include_directories(mesh_corpus PRIVATE "${PROJECT_BINARY_DIR}")
            target_link_libraries(mesh_corpus PRIVATE Mesh::mesh)
            set(corpus_target mesh_corpus)
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "tests/fixtures/specialists.def")
        file(STRINGS "tests/fixtures/specialists.def" specialist_cases REGEX "^CASE")
        foreach(row IN LISTS specialist_cases)
            string(REGEX MATCH "S[0-9]+" specialist "${row}")
            add_test(NAME corpus_${specialist} COMMAND ${corpus_target} "${specialist}")
            set_tests_properties(corpus_${specialist} PROPERTIES LABELS "specialists;corpus;${specialist}")
        endforeach()
        set_property(TARGET mesh_registry_dump PROPERTY EXCLUDE_FROM_ALL FALSE)
        add_test(NAME version_metadata COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/integration/version_metadata_test.py")
        set_tests_properties(version_metadata PROPERTIES LABELS "integration;compatibility")
        add_test(NAME public_compatibility COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/compatibility/public_compatibility_test.py"
            "$<TARGET_FILE:mesh_registry_dump>")
        set_tests_properties(public_compatibility PROPERTIES LABELS "integration;compatibility")
        add_test(NAME test_inventory COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tools/mesh_test_inventory.py")
        add_test(NAME test_selection COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/integration/selection_test.py" "${CMAKE_CTEST_COMMAND}" "$<CONFIG>"
            "$<BOOL:${MESH_BUILD_EXAMPLES}>")
        foreach(check input_inventory input_coverage)
            add_test(NAME ${check} COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tests/integration/${check}_test.py")
        endforeach()
        set_tests_properties(test_inventory test_selection input_inventory input_coverage PROPERTIES LABELS "reference;integration")
        add_test(NAME source_layout COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check_layout.py")
        add_test(NAME inventory_boundary COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/inventory_test.py")
        add_test(NAME release_snapshot COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/release_snapshot_test.py")
        set_tests_properties(source_layout inventory_boundary release_snapshot PROPERTIES LABELS reference)
        # The developer dump reads private module declarations independently
        # of the generated indexes. They are hidden in shared builds.
        if(NOT BUILD_SHARED_LIBS)
            add_executable(mesh_route_dump tools/mesh_route_dump.c)
            target_include_directories(mesh_route_dump PRIVATE "${PROJECT_SOURCE_DIR}/include/internal")
            target_link_libraries(mesh_route_dump PRIVATE Mesh::mesh)
            add_test(NAME route_index COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tools/mesh_route_index.py" "$<TARGET_FILE:mesh_route_dump>" --check)
            set_tests_properties(route_index PROPERTIES LABELS "reference;integration")
        endif()
        # Check the declarations against the actual file delivered to consumers.
        set(abi_check "${PROJECT_SOURCE_DIR}/tools/check_abi.py")
        set(abi_options)
        if(MSVC)
            list(APPEND abi_options --mode msvc --tool "${CMAKE_LINKER}")
        elseif(APPLE)
            list(APPEND abi_options --mode darwin --tool "${CMAKE_NM}")
        elseif(CMAKE_NM)
            list(APPEND abi_options --tool "${CMAKE_NM}")
        endif()
        if(BUILD_SHARED_LIBS AND (MSVC OR APPLE OR (UNIX AND CMAKE_NM)))
            list(APPEND abi_options --library "$<TARGET_FILE:mesh>")
            if(MESH_SANITIZE AND UNIX AND NOT APPLE AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
                list(APPEND abi_options --gcc-asan)
            endif()
        endif()
        add_test(NAME public_abi COMMAND "${Python3_EXECUTABLE}" "${abi_check}" ${abi_options})
        set_tests_properties(public_abi PROPERTIES LABELS "headers;integration")
        add_test(NAME registry_examples COMMAND mesh_registry_examples)
        set_tests_properties(registry_examples PROPERTIES LABELS "reference;oracle;documentation")
    else()
        add_library(mesh_registry_examples OBJECT EXCLUDE_FROM_ALL "${registry_example_source}")
    endif()
    target_link_libraries(mesh_registry_examples PRIVATE Mesh::mesh)
    set(example_catalogue "${PROJECT_SOURCE_DIR}/tools/mesh_examples.py")
    if(BUILD_TESTING)
        add_test(NAME example_catalogue COMMAND "${Python3_EXECUTABLE}" "${example_catalogue}" --check)
        set_tests_properties(example_catalogue PROPERTIES LABELS "examples;documentation")
    endif()
    add_custom_target(mesh_manual
        COMMAND "${Python3_EXECUTABLE}" "${example_catalogue}" --check
        COMMAND "${Python3_EXECUTABLE}" "${registry_generator}" "$<TARGET_FILE:mesh_registry_dump>" --check
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/mesh_api_docs.py" --check
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/build_manual.py"
                --output "${PROJECT_BINARY_DIR}/docs/html"
        DEPENDS mesh_registry_dump
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        VERBATIM)
    add_custom_target(mesh_registry_docs
        COMMAND "${Python3_EXECUTABLE}" "${example_catalogue}"
        COMMAND "${Python3_EXECUTABLE}" "${registry_generator}" "$<TARGET_FILE:mesh_registry_dump>"
        DEPENDS mesh_registry_dump mesh_registry_examples
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        VERBATIM)
endif()

if(MESH_BUILD_BENCHMARKS)
    file(GLOB benchmark_modules CONFIGURE_DEPENDS benchmarks/harness/*.c benchmarks/workflows/*.c benchmarks/stress/*.c)
    add_executable(mesh_benchmark benchmarks/suite.c benchmarks/workloads.c ${benchmark_modules})
    target_link_libraries(mesh_benchmark PRIVATE Mesh::mesh)
    if(Python3_Interpreter_FOUND)
        include(benchmarks/registrations/build.cmake)
        if(BUILD_TESTING AND MESH_CHECK_REGISTRATIONS)
            include(cmake/functional_grids.cmake)
        endif()
    endif()
    if(BUILD_TESTING AND Python3_Interpreter_FOUND)
        add_test(NAME benchmark_report COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_report_test.py" "$<TARGET_FILE:mesh_benchmark>")
        set_tests_properties(benchmark_report PROPERTIES LABELS "integration;benchmarks")
    endif()
endif()

if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_library(mesh_abi_baseline OBJECT tests/compatibility/public_abi_baseline.c)
    target_link_libraries(mesh_abi_baseline PRIVATE Mesh::mesh)
    # Use the same membership table as Make. A shared program runs once,
    # even if it is reached by several labels in one CTest invocation.
    set(suite_map "${PROJECT_SOURCE_DIR}/tests/harness/suites.tsv")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${suite_map}")
    file(STRINGS "${suite_map}" assignments REGEX "^[a-z]")
    foreach(row IN LISTS assignments)
        string(REGEX MATCH "^[a-z0-9_]+" program "${row}")
        string(REGEX REPLACE "^${program}[ 	]+" "" labels "${row}")
        string(REPLACE " " ";" owners "${labels}")
        set(labels_${program} "${owners}")
    endforeach()
    foreach(suite unit specialists integration regression resources properties composition fuzz stress compatibility)
        file(GLOB cases CONFIGURE_DEPENDS "tests/${suite}/*_test.c")
        foreach(source IN LISTS cases)
            get_filename_component(test_name "${source}" NAME_WE)
            add_executable(${test_name} "${source}")
            if(test_name STREQUAL "context_test" AND NOT BUILD_SHARED_LIBS)
                target_include_directories(context_test PRIVATE "${PROJECT_SOURCE_DIR}/include/internal")
            endif()
            target_link_libraries(${test_name} PRIVATE Mesh::mesh)
            if(NOT test_name MATCHES "^(portability|plan_reuse_stress|public_input_fuzz)_test$")
                mesh_attach_registration_checks(${test_name})
            endif()
            if(MSVC)
                target_compile_options(${test_name} PRIVATE "/FI${PROJECT_SOURCE_DIR}/tests/harness/assertions.h")
            else()
                target_compile_options(${test_name} PRIVATE -UNDEBUG)
            endif()
            add_test(NAME ${test_name} COMMAND ${test_name})
            set_tests_properties(${test_name} PROPERTIES LABELS "${suite};${labels_${test_name}}")
            if(suite STREQUAL "composition")
                set_property(TEST ${test_name} APPEND PROPERTY LABELS integration)
            endif()
        endforeach()
    endforeach()
    target_link_libraries(portability_test PRIVATE Threads::Threads)
    if(TARGET plan_reuse_stress_test)
        target_link_libraries(plan_reuse_stress_test PRIVATE Threads::Threads)
    endif()
    include(CheckLanguage)
    check_language(CXX)
    if(CMAKE_CXX_COMPILER)
        enable_language(CXX)
        add_executable(mesh_headers_test tests/integration/headers_test.cpp tests/integration/public_layout.c)
        target_compile_features(mesh_headers_test PRIVATE cxx_std_17)
        target_link_libraries(mesh_headers_test PRIVATE Mesh::mesh)
        add_test(NAME public_cpp_headers COMMAND mesh_headers_test)
        set_tests_properties(public_cpp_headers PROPERTIES LABELS headers)
    endif()
    if(NOT CMAKE_CROSSCOMPILING AND NOT MESH_SANITIZE AND NOT MESH_COVERAGE)
        add_test(NAME installed_consumer COMMAND "${CMAKE_COMMAND}"
            "-Dmesh_build=${PROJECT_BINARY_DIR}" "-Dmesh_source=${PROJECT_SOURCE_DIR}"
            "-Dmesh_config=$<CONFIG>" "-Dmesh_generator=${CMAKE_GENERATOR}"
            "-Dmesh_platform=${CMAKE_GENERATOR_PLATFORM}" "-Dmesh_toolset=${CMAKE_GENERATOR_TOOLSET}"
            "-Dmesh_compiler=${CMAKE_C_COMPILER}" "-Dmesh_bindir=${CMAKE_INSTALL_BINDIR}"
            "-Dmesh_cxx_compiler=${CMAKE_CXX_COMPILER}"
            "-Dmesh_includedir=${CMAKE_INSTALL_INCLUDEDIR}"
            "-Dmesh_libdir=${CMAKE_INSTALL_LIBDIR}"
            "-Dmesh_docdir=${CMAKE_INSTALL_DOCDIR}"
            "-Dmesh_python=$<$<BOOL:${Python3_Interpreter_FOUND}>:${Python3_EXECUTABLE}>"
            "-Dmesh_registry_examples=${registry_example_source}"
            "-Dmesh_ctest=${CMAKE_CTEST_COMMAND}"
            -P "${PROJECT_SOURCE_DIR}/cmake/CheckInstall.cmake")
        set_tests_properties(installed_consumer PROPERTIES LABELS "headers;integration")
    endif()
endif()

set(mesh_config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/Mesh")
configure_package_config_file(cmake/MeshConfig.cmake.in
    "${PROJECT_BINARY_DIR}/MeshConfig.cmake" INSTALL_DESTINATION "${mesh_config_dir}")
write_basic_package_version_file("${PROJECT_BINARY_DIR}/MeshConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(TARGETS mesh EXPORT MeshTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(EXPORT MeshTargets NAMESPACE Mesh:: DESTINATION "${mesh_config_dir}")
install(FILES "${PROJECT_BINARY_DIR}/MeshConfig.cmake" "${PROJECT_BINARY_DIR}/MeshConfigVersion.cmake"
    DESTINATION "${mesh_config_dir}")
set(mesh_pc_dir "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
file(RELATIVE_PATH mesh_pc_prefix "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH mesh_pc_libdir "${CMAKE_INSTALL_PREFIX}" "${CMAKE_INSTALL_FULL_LIBDIR}")
file(RELATIVE_PATH mesh_pc_includedir "${CMAKE_INSTALL_PREFIX}" "${CMAKE_INSTALL_FULL_INCLUDEDIR}")
set(mesh_pc_version "${PROJECT_VERSION}")
set(mesh_pc_libs "")
set(mesh_pc_cflags "")
if(BUILD_SHARED_LIBS)
    set(mesh_pc_cflags " -DMESH_SHARED")
elseif(NOT MSVC)
    set(mesh_pc_libs " -lm")
endif()
configure_file(cmake/mesh.pc.in "${PROJECT_BINARY_DIR}/mesh.pc" @ONLY)
install(FILES "${PROJECT_BINARY_DIR}/mesh.pc" DESTINATION "${mesh_pc_dir}")
install(DIRECTORY include/mesh DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES VERSION LICENSE README.md RELEASE_NOTES.md CHANGELOG.md CONTRIBUTING.md SECURITY.md
    SUPPORT.md CITATION.cff AUTHORS.md CONTRIBUTORS.md CODE_OF_CONDUCT.md
    GOVERNANCE.md MAINTAINERS.md
    DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY docs/ DESTINATION "${CMAKE_INSTALL_DOCDIR}/docs"
    FILES_MATCHING PATTERN "*.md")
# Deliver sources even when the build omits clients. Never copy local builds
# or unrelated drafts from the examples directory into the installation.
set(example_dir "${CMAKE_INSTALL_DOCDIR}/examples")
install(FILES examples/README.md examples/catalogue.tsv examples/CMakeLists.txt examples/Makefile
    DESTINATION "${example_dir}")
install(FILES examples/common/example.h DESTINATION "${example_dir}/common")
install(FILES examples/integration/vector_adapter.c examples/integration/vector_adapter.h
    DESTINATION "${example_dir}/integration")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "examples/catalogue.tsv")
file(STRINGS "examples/catalogue.tsv" example_rows REGEX "^[a-z]")
foreach(row IN LISTS example_rows)
    string(REGEX MATCH "^[^\t]+" file "${row}")
    get_filename_component(group "${file}" DIRECTORY)
    install(FILES "examples/${file}" DESTINATION "${example_dir}/${group}")
endforeach()
install(FILES tests/harness/plan_work.h DESTINATION "${CMAKE_INSTALL_DOCDIR}/tests/harness")
install(FILES tests/integration/extension_test.c DESTINATION "${CMAKE_INSTALL_DOCDIR}/tests/integration")

set(CPACK_PACKAGE_NAME Mesh)
set(CPACK_PACKAGE_VERSION "${MESH_RELEASE_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Mesh C11 numerical library")
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
if(WIN32)
    set(CPACK_GENERATOR ZIP)
    set(mesh_package_platform windows)
elseif(APPLE)
    set(CPACK_GENERATOR TGZ)
    set(mesh_package_platform macos)
else()
    set(CPACK_GENERATOR TGZ)
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" mesh_package_platform)
endif()
# Recompute the default after a VERSION change. Earlier versions cached
# the generated default, so also recognize that legacy spelling.
if(NOT DEFINED CPACK_PACKAGE_FILE_NAME OR
   CPACK_PACKAGE_FILE_NAME MATCHES "^Mesh-[0-9]+[.][0-9]+[.][0-9]+(-rc[.][0-9]+)?-${mesh_package_platform}$")
    set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${mesh_package_platform}")
endif()
include(CPack)
