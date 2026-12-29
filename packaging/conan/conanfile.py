from pathlib import Path
from shutil import copyfile

from conan import ConanFile
from conan.errors import ConanException
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy


class MeshRecipe(ConanFile):
    name = "mesh"
    version = "1.0.0-rc.1"
    description = "Mesh C11 numerical library"
    license = "MIT"
    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}

    def export_sources(self):
        source = Path(self.recipe_folder).resolve().parents[1]
        if not (source / "cmake/library.sources").is_file():
            raise ConanException("Use the Mesh recipe from a complete source checkout")
        if (source / "VERSION").read_text(encoding="utf-8").strip() != str(self.version):
            raise ConanException("Mesh recipe version differs from VERSION")
        documents = (
            "LICENSE", "README.md", "RELEASE_NOTES.md", "CHANGELOG.md",
            "CONTRIBUTING.md", "SECURITY.md", "SUPPORT.md", "CITATION.cff",
            "AUTHORS.md", "CONTRIBUTORS.md", "CODE_OF_CONDUCT.md",
            "GOVERNANCE.md", "MAINTAINERS.md",
        )
        catalogue = (source / "examples/catalogue.tsv").read_text(encoding="utf-8")
        example_sources = [
            "examples/" + row.partition("\t")[0] for row in catalogue.splitlines()
            if row and row[0].islower()
        ]
        library_sources = (source / "cmake/library.sources").read_text(encoding="utf-8").splitlines()
        files = (
            "CMakeLists.txt", "VERSION", *documents,
            "cmake/library.sources", "cmake/MeshConfig.cmake.in", "cmake/mesh.pc.in",
            *library_sources,
            "examples/CMakeLists.txt", "examples/Makefile", "examples/README.md", "examples/catalogue.tsv",
            "examples/common/example.h",
            "examples/integration/vector_adapter.c", "examples/integration/vector_adapter.h",
            *example_sources,
            "tests/harness/plan_work.h", "tests/integration/extension_test.c",
            "tools/mesh_registry_dump.c",
        )
        output = Path(self.export_sources_folder)
        for filename in files:
            destination = output / filename
            destination.parent.mkdir(parents=True, exist_ok=True)
            copyfile(source / filename, destination)
        for directory, pattern in (("include", "*.h"), ("docs", "*.md")):
            copy(
                self, pattern, src=str(source / directory), dst=str(output / directory),
                excludes=("build/*", "out/*", "*/CMakeFiles/*"),
            )

    def config_options(self):
        if self.settings.os == "Windows":
            self.options.rm_safe("fPIC")

    def configure(self):
        if self.options.shared:
            self.options.rm_safe("fPIC")

    def layout(self):
        cmake_layout(self)

    def generate(self):
        toolchain = CMakeToolchain(self)
        toolchain.cache_variables["BUILD_TESTING"] = False
        toolchain.cache_variables["MESH_BUILD_EXAMPLES"] = False
        toolchain.variables["CMAKE_INSTALL_LIBDIR"] = "lib"
        toolchain.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()
        licenses = Path(self.package_folder) / "licenses"
        licenses.mkdir(exist_ok=True)
        copyfile(Path(self.source_folder) / "LICENSE", licenses / "LICENSE")

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "Mesh")
        self.cpp_info.set_property("cmake_target_name", "Mesh::mesh")
        self.cpp_info.set_property("pkg_config_name", "mesh")
        self.cpp_info.libs = ["mesh"]
        if self.options.shared:
            self.cpp_info.defines = ["MESH_SHARED"]
        elif self.settings.os != "Windows" or self.settings.compiler == "gcc":
            self.cpp_info.system_libs = ["m"]
