# Reuse the native mathematical comparisons, but link only a dispatch
# observer instead of running the benchmark probe's measurement trials.
add_library(mesh_functional_support OBJECT EXCLUDE_FROM_ALL
    tests/harness/functional_grid.c benchmarks/harness/timing.c)
target_include_directories(mesh_functional_support PRIVATE benchmarks)
target_link_libraries(mesh_functional_support PRIVATE Mesh::mesh)
add_custom_target(mesh_functional_grids)
foreach(source IN LISTS pin_sources)
    get_filename_component(name "${source}" NAME_WE)
    if(name MATCHES "(_grid|^counts|^fields)$")
        set(grid "mesh_functional_${name}")
        add_executable(${grid} EXCLUDE_FROM_ALL "${source}")
        target_include_directories(${grid} PRIVATE benchmarks)
        # Retain the original assertion settings and preparation helpers.
        get_target_property(grid_flags mesh_pin_${name} COMPILE_OPTIONS)
        set_property(TARGET ${grid} PROPERTY COMPILE_OPTIONS "${grid_flags}")
        target_link_libraries(${grid} PRIVATE mesh_functional_support Mesh::mesh)
        add_dependencies(mesh_functional_grids ${grid})
    endif()
endforeach()
