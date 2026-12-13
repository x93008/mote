from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.gnu import PkgConfig
from conan.tools.scm import Version


class MoteLinuxSystemConan(ConanFile):
    name = "mote-linux-system"
    version = "0.1.0"
    package_type = "shared-library"
    settings = "os", "arch"
    options = {"with_webview": [True, False]}
    default_options = {"with_webview": True}

    def validate(self):
        if self.settings.os != "Linux":
            raise ConanInvalidConfiguration("This recipe describes Linux system libraries only")
        required = [("gtk+-3.0", "3.24")]
        if self.options.with_webview:
            required.append(("webkit2gtk-4.1", "2.40"))
        for name, minimum in required:
            version = PkgConfig(self, name).version
            if Version(version) < Version(minimum):
                raise ConanInvalidConfiguration(f"{name} >= {minimum} is required, found {version}")

    def package_info(self):
        # GTK and WebKitGTK remain distribution-managed shared libraries. This
        # recipe exposes their real pkg-config metadata to Conan/CMakeDeps; it
        # does not download or repackage a browser, or install system packages.
        self.cpp_info.set_property("cmake_file_name", "MoteLinuxSystem")
        gtk = self.cpp_info.components["gtk"]
        PkgConfig(self, "gtk+-3.0").fill_cpp_info(gtk)
        gtk.set_property("cmake_target_name", "MoteLinuxSystem::gtk")
        if self.options.with_webview:
            webkit = self.cpp_info.components["webkit"]
            PkgConfig(self, "webkit2gtk-4.1").fill_cpp_info(webkit)
            webkit.requires = ["gtk"]
            webkit.set_property("cmake_target_name", "MoteLinuxSystem::webkit")
