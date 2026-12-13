from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.files import copy, get, save
import os


class MoteWebView2Conan(ConanFile):
    name = "mote-webview2"
    version = "1.0.4370.26"
    package_type = "header-library"
    settings = "os", "arch"
    license = "LicenseRef-Microsoft-WebView2-SDK"

    def validate(self):
        if self.settings.os != "Windows" or str(self.settings.arch) not in ("x86", "x86_64", "armv8"):
            raise ConanInvalidConfiguration("WebView2 SDK requires Windows x86, x86_64 or armv8")

    def source(self):
        get(self,
            "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.4370.26/microsoft.web.webview2.1.0.4370.26.nupkg",
            sha256="1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4",
            destination=self.source_folder, filename="webview2.zip")

    def package(self):
        arch = {"x86": "x86", "x86_64": "x64", "armv8": "arm64"}[str(self.settings.arch)]
        copy(self, "*.h", os.path.join(self.source_folder, "build", "native", "include"),
             os.path.join(self.package_folder, "include"))
        copy(self, "WebView2Loader.dll", os.path.join(self.source_folder, "build", "native", arch),
             os.path.join(self.package_folder, "bin"))
        copy(self, "LICENSE*", self.source_folder, os.path.join(self.package_folder, "licenses"))
        save(self, os.path.join(self.package_folder, "cmake", "WebView2Runtime.cmake"), r'''
function(webview2_copy_loader target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../bin/WebView2Loader.dll"
      "$<TARGET_FILE_DIR:${target}>/WebView2Loader.dll"
    VERBATIM)
endfunction()

function(webview2_install_runtime destination)
  install(FILES "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../bin/WebView2Loader.dll"
    DESTINATION "${destination}")
  install(FILES "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../licenses/LICENSE.txt"
    DESTINATION "${destination}" RENAME WebView2-SDK-LICENSE.txt)
endfunction()
''')

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "WebView2")
        self.cpp_info.set_property("cmake_target_name", "WebView2::WebView2")
        self.cpp_info.set_property("cmake_build_modules", ["cmake/WebView2Runtime.cmake"])
        self.cpp_info.builddirs = ["cmake"]
        self.cpp_info.bindirs = ["bin"]
