from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.errors import ConanInvalidConfiguration


class MoteConan(ConanFile):
    name = "mote"
    version = "0.1.0"
    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"shared": [True, False], "fPIC": [True, False],
               "with_window": [True, False], "with_webview": [True, False],
               "examples": [True, False], "tests": [True, False]}
    default_options = {"shared": False, "fPIC": True, "with_window": True, "with_webview": True,
                       "examples": True, "tests": False}
    exports_sources = "CMakeLists.txt", "cmake/*", "include/*", "src/*", "examples/*", "tests/*", "README.md"

    def config_options(self):
        if self.settings.os == "Windows":
            self.options.rm_safe("fPIC")

    def configure(self):
        if self.options.shared:
            self.options.rm_safe("fPIC")

    def validate(self):
        if str(self.settings.os) not in ("Windows", "Macos", "Linux"):
            raise ConanInvalidConfiguration("Mote supports Windows, macOS and Linux")
        if self.settings.compiler.get_safe("cppstd"):
            check_min_cppstd(self, "17")
        if self.options.tests and not self.options.with_window:
            raise ConanInvalidConfiguration("Integration tests require the window module")
        if self.settings.os == "Windows" and self.options.shared and self.settings.compiler.get_safe("runtime") == "static":
            raise ConanInvalidConfiguration("Mote's C++ shared-library API requires the dynamic MSVC runtime")

    def requirements(self):
        if self.settings.os == "Linux" and (self.options.with_window or self.options.with_webview):
            self.requires("mote-linux-system/0.1.0", options={"with_webview": bool(self.options.with_webview)})
        if self.settings.os == "Windows" and self.options.with_webview:
            self.requires("mote-webview2/1.0.4370.26")

    def layout(self):
        cmake_layout(self)

    def generate(self):
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        toolchain.variables["BUILD_SHARED_LIBS"] = bool(self.options.shared)
        for option, variable in (("with_window", "MOTE_BUILD_WINDOW"),
                                 ("with_webview", "MOTE_BUILD_WEBVIEW"),
                                 ("examples", "MOTE_BUILD_EXAMPLES"), ("tests", "MOTE_BUILD_TESTS")):
            toolchain.variables[variable] = bool(self.options.get_safe(option))
        toolchain.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "Mote")
        for option, name in (("with_window", "window"), ("with_webview", "webview")):
            if not self.options.get_safe(option):
                continue
            component = self.cpp_info.components[name]
            component.libs = ["mote_" + name]
            if not self.options.shared:
                component.defines = ["MOTE_" + name.upper() + "_STATIC_DEFINE"]
            component.set_property("cmake_target_name", "mote::" + name)
            if self.settings.os == "Linux":
                component.requires = ["mote-linux-system::" + ("gtk" if name == "window" else "webkit")]
            elif self.settings.os == "Macos":
                component.frameworks = ["Cocoa"] + (["WebKit"] if name == "webview" else [])
            elif name == "window":
                component.system_libs = ["user32", "gdi32"]
            else:
                if not self.options.shared:
                    component.libs.append("WebView2LoaderStatic")
                component.system_libs = ["ole32", "user32", "shell32"]
                if not self.options.shared:
                    component.system_libs.append("version")
