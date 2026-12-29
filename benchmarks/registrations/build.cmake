# Explicitly requested development target. No fixture executable is installed.
set(pin_dir "${CMAKE_CURRENT_LIST_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pin_dir}/sources.list")
file(STRINGS "${pin_dir}/sources.list" pin_sources)
file(GLOB extra_grids CONFIGURE_DEPENDS "${pin_dir}/*_grid.c")
list(APPEND pin_sources "${pin_dir}/counts.c" "${pin_dir}/fields.c" ${extra_grids})
add_library(mesh_pin_support OBJECT EXCLUDE_FROM_ALL "${pin_dir}/probe.c" benchmarks/harness/timing.c)
target_link_libraries(mesh_pin_support PRIVATE Mesh::mesh)
target_include_directories(mesh_pin_support PRIVATE include/internal benchmarks)
add_custom_target(mesh_pin_benchmarks)
foreach(source IN LISTS pin_sources)
    get_filename_component(name "${source}" NAME_WE)
    set(target "mesh_pin_${name}")
    add_executable(${target} EXCLUDE_FROM_ALL "${source}")
    target_include_directories(${target} PRIVATE benchmarks)
    target_link_libraries(${target} PRIVATE mesh_pin_support Mesh::mesh)
    if(MSVC)
        target_compile_options(${target} PRIVATE "/FI${PROJECT_SOURCE_DIR}/tests/harness/assertions.h" "/FI${pin_dir}/probe.h")
    else()
        target_compile_options(${target} PRIVATE -UNDEBUG -include "${pin_dir}/probe.h")
    endif()
    if(name MATCHES "(_grid|^counts|^fields)$")
        if(MSVC)
            target_compile_options(${target} PRIVATE "/FI${pin_dir}/lifecycle.h")
        else()
            target_compile_options(${target} PRIVATE "SHELL:-include '${pin_dir}/lifecycle.h'")
        endif()
    endif()
    if(name STREQUAL "corpus")
        target_compile_definitions(${target} PRIVATE MESH_REFERENCE_RECEIPTS)
        target_include_directories(${target} PRIVATE "${PROJECT_BINARY_DIR}")
        if(NOT TARGET mesh_registry_examples_source)
            add_custom_target(mesh_registry_examples_source DEPENDS "${registry_example_source}")
        endif()
        add_dependencies(${target} mesh_registry_examples_source)
    endif()
    add_dependencies(mesh_pin_benchmarks ${target})
endforeach()

add_executable(mesh_benchmark_controls EXCLUDE_FROM_ALL
    "${pin_dir}/control_workload.c" benchmarks/harness/timing.c)
target_compile_features(mesh_benchmark_controls PRIVATE c_std_11)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(mesh_benchmark_paired_control EXCLUDE_FROM_ALL "${pin_dir}/paired_control.c")
    target_compile_features(mesh_benchmark_paired_control PRIVATE c_std_11)
    target_link_libraries(mesh_benchmark_paired_control PRIVATE m)
    add_executable(mesh_benchmark_interference EXCLUDE_FROM_ALL "${pin_dir}/interference_workload.c")
    target_compile_features(mesh_benchmark_interference PRIVATE c_std_11)
    target_link_libraries(mesh_benchmark_interference PRIVATE m)
endif()
add_custom_target(mesh_reliability_checks
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_physical_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_control_campaign_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_recovery_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_interference_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_inference_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_isolation_test.py"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_qualification_test.py"
            "$<TARGET_FILE:mesh_benchmark_controls>"
    DEPENDS mesh_benchmark_controls VERBATIM)

if(TARGET mesh_benchmark_paired_control)
    add_dependencies(mesh_reliability_checks mesh_benchmark_paired_control)
    add_custom_command(TARGET mesh_reliability_checks POST_BUILD
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/benchmark_physical_native_test.py"
                "$<TARGET_FILE:mesh_benchmark_paired_control>"
        VERBATIM)
endif()

add_custom_target(mesh_pin_checks
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/integration/registration_benchmark_test.py"
            "$<TARGET_FILE_DIR:mesh_pin_corpus>"
    DEPENDS mesh_pin_benchmarks mesh_reliability_checks VERBATIM)

# A shared build can change without relinking any fixture executable.
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:mesh_pin_corpus>/mesh_pin_link.txt"
    CONTENT "$<IF:$<STREQUAL:$<TARGET_PROPERTY:mesh,TYPE>,SHARED_LIBRARY>,$<TARGET_FILE:mesh>,static>\n")
