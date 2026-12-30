# The overlay is part of the Mesh checkout and builds that checkout.
get_filename_component(mesh_source "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
if(NOT EXISTS "${mesh_source}/cmake/library.sources")
    message(FATAL_ERROR "Use the Mesh overlay from a complete source checkout")
endif()

file(STRINGS "${mesh_source}/VERSION" mesh_release LIMIT_COUNT 1)
file(READ "${CMAKE_CURRENT_LIST_DIR}/vcpkg.json" mesh_manifest)
string(JSON mesh_port_version GET "${mesh_manifest}" version-semver)
if(NOT mesh_release STREQUAL mesh_port_version)
    message(FATAL_ERROR "Mesh port version differs from VERSION")
endif()

string(COMPARE EQUAL "${VCPKG_LIBRARY_LINKAGE}" "dynamic" mesh_shared)
# A static package has no runtime loader paths to rewrite.
if(NOT mesh_shared)
    set(VCPKG_FIXUP_ELF_RPATH OFF)
endif()
vcpkg_cmake_configure(
    SOURCE_PATH "${mesh_source}"
    OPTIONS
        "-DBUILD_SHARED_LIBS=${mesh_shared}"
        -DBUILD_TESTING=OFF
        -DMESH_BUILD_EXAMPLES=OFF
        -DCMAKE_INSTALL_LIBDIR=lib
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/Mesh)
vcpkg_fixup_pkgconfig()
vcpkg_copy_pdbs()
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(FILE_LIST "${mesh_source}/LICENSE")
