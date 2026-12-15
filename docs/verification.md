# Verification record

Local verification performed on 2026-12-13 on Linux x86_64 with GCC 16.2.1,
CMake 4.5.1, GTK 3.24.52 and WebKitGTK 2.54.4. Graphics tests used Xvfb with
software OpenGL. No browser sandbox-disable flag was used.

## Evidence

| Claim | Check | Result |
| --- | --- | --- |
| Linux sources and all three demos compile | Debug CMake build with `MOTE_WARNINGS_AS_ERRORS=ON` | exit 0 |
| Native windows and UI-thread work dispatch | `window_lifecycle` | passed |
| Queued captures are released and old work does not affect a new application | `application_queue_lifetime` | passed |
| Releasing the public application owner stops a running loop | `application_owner_release` | passed |
| Local page layout, C++/JS messages and JS execution | `webview_bridge` | passed |
| Closing before asynchronous initialization completes | `webview_close-pending` | passed |
| Closing/destroying from the ready callback; repeated close | `webview_close-ready` | passed |
| Attached view retains its native host after the Window wrapper is released | `webview_host-lifetime` | passed |
| The bundled demo sends a message and displays a native reply | `webview_demo` | passed |
| Each module builds without the other | separate window-only and webview-only CMake configurations | exit 0 |
| Normal CMake installation works without Conan-generated config files | install prefix plus `test_package/CMakeLists.txt` | independent consumers built and ran, exit 0 |
| Local Conan package supports separate component consumers | `conan create .` including `test_package` | exit 0 |
| Microsoft SDK archive and loader packaging | cross-package Windows x86_64 recipe on Linux; verify pinned SHA-256 | exit 0; not a Windows backend compile |

Bridge tests include non-ASCII text and an embedded NUL. They check DOM layout
and animation-frame callbacks, not pixel-perfect rendering. Window control
calls ran without a full desktop window manager, so maximize/minimize policy
and decorations still need desktop-session testing.

The final eight-test CTest run passed in 1.72 seconds. Its local detailed log is
`build/Testing/Temporary/LastTest.log`; a JUnit report was also written outside
the repository to `/tmp/opencode/mote-tests.xml`.

## Reproduce

```sh
cmake -S . -B build -DMOTE_BUILD_TESTS=ON -DMOTE_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel 4
xvfb-run -a ctest --test-dir build --output-on-failure

conan create recipes/linux-system --build=missing
conan create . -s compiler.cppstd=17 -o '&:examples=False' --build=missing

cmake --install build --prefix /tmp/mote-install
cmake -S test_package -B /tmp/mote-consumer -DCMAKE_PREFIX_PATH=/tmp/mote-install
cmake --build /tmp/mote-consumer
/tmp/mote-consumer/window_consumer
/tmp/mote-consumer/webview_consumer
```

## Native-platform CI

[Run 49125140918](https://github.com/x93008/mote/actions/runs/49125140918)
completed successfully on 2026-12-13 for source commit
`5b8bc0d0cb2e403b917122a6c3a4967fdaae47b6`.

| Runner | Compiler | Graphical tests | Conan package and independent consumers |
| --- | --- | --- | --- |
| Windows 2022 | MSVC 19.44.35230.0 | 9/9 passed, 7.81 s | passed |
| macOS latest | AppleClang 21.0.0.21000101 | 8/8 passed, 9.96 s | passed |
| Ubuntu 24.04 | GCC 13.3.0 | 8/8 passed, 5.38 s | passed |

All three jobs built the modules and demos with warnings treated as errors,
ran the actual native browser component and verified both Conan component
consumers. Windows additionally passed the malformed-message regression test.
The run logs contain the per-test results and consumer execution output; they
were inspected rather than relying only on the job status. The workflow uses
standard runners. Native artifact publication and retention are documented in
[`artifacts.md`](artifacts.md).

## Original Actions artifact publication and retention

Two consecutive native runs exercised publication and replacement:
[49127124197](https://github.com/x93008/mote/actions/runs/49127124197) and
[49127591128](https://github.com/x93008/mote/actions/runs/49127591128).
The second run built commit `b6102a44d3b7a0d97ced2106af072edbbd27f7e2` and
passed all platform jobs plus nine artifact-retention regression tests.

Both sets of archives were downloaded and inspected. SHA-256 checksums matched
for the archives and manifest-listed files. Linux/macOS archives each contained
13 files, and Windows contained 15, including the loader and Microsoft SDK
license. All included the three native example executables; Unix executable
permissions survived upload and download.

After the second run, the repository artifact API contained exactly three
unexpired artifacts, all belonging to that run, totaling 781,809 bytes. The
three artifact IDs from the first run were absent. The cleanup job log also
confirmed deletion of each old artifact and retention of its replacement.
This establishes the replacement behavior in addition to the scripted tests.

## Static/shared builds and Release downloads

[Run 49131800251](https://github.com/x93008/mote/actions/runs/49131800251)
verified source commit `59e41634709996861ecc6344422d27161fb6ae49` and published
[Preview #4](https://github.com/x93008/mote/releases/tag/preview-4-1).
Both static and shared variants passed on every platform:

| Platform | Graphical tests, per variant | Conan independent consumers | Relocated installation |
| --- | --- | --- | --- |
| Windows x64 | 9/9 | both passed | window and bridge passed |
| macOS ARM64 | 8/8 | both passed | window and bridge passed |
| Linux x64 | 8/8 | both passed | window and bridge passed |

Relocation checks moved the install prefix, hid the original build directory,
and removed library-path environment overrides before executing the installed
test harness. All six jobs compiled with warnings treated as errors. Detailed
job logs were inspected for test, consumer and relocation results.

Nine publication regression tests passed, covering failed uploads, historical
reruns, same-attempt retries, concurrent newer previews, cleanup failures,
source/tag mismatches and preservation of unrelated releases/artifacts.
The publisher verified all six archive manifests and twelve assets before
creating the preview. After publication, the Release API reported all twelve
assets uploaded and the Actions API reported zero remaining artifacts,
including removal of the previous three-platform Actions downloads.

All six published archives were downloaded from Releases and independently
checked again: archive and manifest-file SHA-256 checksums matched the source
commit, all three examples had native executable formats, Unix executable
permissions were preserved, and shared Windows examples included both Mote
DLLs and the WebView2 loader. Release publication and temporary-artifact
cleanup were observed live; replacement of an older managed Release is
covered by the regression tests, not a second live Release publication.

## Statically linked WebView2 loader

[Run 49135183709](https://github.com/x93008/mote/actions/runs/49135183709)
verified commit `c923b2f138b1728645237f156ca4fd424d8bc179` and published
[Preview #5](https://github.com/x93008/mote/releases/tag/preview-5-1).
All six native jobs passed. Both Windows variants passed nine graphical tests,
Conan consumers, relocated-install checks and `dumpbin /DEPENDENTS` checks
that reject an import of `WebView2Loader.dll`. The static Windows installation
also built and ran both native CMake consumers without Conan, verifying the
bundled `WebView2LoaderStatic.lib` and transitive `version` system library.

All six Release archives were downloaded and their archive/file checksums and
source commits verified again. Both Windows archives contain all three demos
and the SDK license, with no loader DLL. The static SDK includes the loader
archive for application linking; shared examples still include the Mote DLLs.
WebView2 Runtime remains a separate machine requirement.

The publisher log confirmed deletion of `preview-4-1` after the new preview was
published. The repository APIs then showed exactly one Release with twelve
uploaded assets and zero Actions artifacts. This also establishes live
replacement of an older managed Release, beyond the earlier regression tests.

## Frameless tray example

[Run 49513207111](https://github.com/x93008/mote/actions/runs/49513207111)
verified source commit `8191b3bba28b996fa853907753393342ac8d2acd` and published
[Preview #8](https://github.com/x93008/mote/releases/tag/preview-8-1).
Both static and shared variants passed: Windows 10/10 tests, macOS 9/9 and
Linux 9/9, including the tray smoke test on every runner. All six installed
examples also passed the smoke test after relocation with the build directory
hidden. Conan independent consumers and the publication regression tests passed.

The native-only `mote_frameless_tray_demo` uses the window module without a
WebView. Local Linux shared builds passed all nine CTest cases, including the
new tray startup/shutdown smoke test. A separate static window-only build
(`MOTE_BUILD_WEBVIEW=OFF`) passed all four available tests. Installed shared
binaries also passed the relocated-install check with the build tree hidden.

An XTest pointer/keyboard driver on Xvfb exercised the actual application.
Drags beginning at client coordinates `(28,24)`, `(275,160)` and `(510,320)`
each moved the window by `(60,35)`. A temporary XEmbed tray manager docked the
real GTK icon: activation hid/restored the window, and the Show, Hide and Quit
menu actions were invoked through real menu input and checked against window
visibility/process exit. Escape was also exercised separately. The generated
window screenshot had no title bar or visible border and no clipped text.

These checks establish the GTK/X11 example behavior; they do not establish
Linux desktop tray availability or Wayland window-move behavior. A desktop
with legacy XEmbed tray support is required for the GTK tray icon. Without a
tray, the example remains visible and closes normally rather than hiding an
unrecoverable background window.

All six published archives were downloaded again and verified against their
archive/file checksums and source commit. Each contains four native example
executables, including `mote_frameless_tray_demo`, with Unix executable bits
preserved and no Windows WebView2 loader DLL. The publisher removed the prior
preview only after publishing the new one; repository APIs then reported one
Release with twelve uploaded assets and zero remaining Actions artifacts.
Actual pointer/menu interaction was tested on GTK/X11 locally; Windows/macOS
CI establishes compilation, startup, hide/show and teardown, not manual tray
menu or pointer-drag interaction on those desktops.

## 16px rounded example corners

[Run 49520154313](https://github.com/x93008/mote/actions/runs/49520154313)
verified commit `8350708a75fb64cc741a82d13eaee1385072493a` and published
[Preview #9](https://github.com/x93008/mote/releases/tag/preview-9-1).
Both Windows variants passed 10/10 tests; both macOS and Linux variants passed
9/9. This includes the rounded-corner smoke assertions and installed-example
checks after relocation. All six Release archives were downloaded again;
archive/file checksums and source commits matched, and each contained the new
example with Unix executable permissions preserved. The previous preview was
removed after successful publication, leaving one Release, twelve assets and
zero Actions artifacts.

The frameless example now applies a native 16px corner radius on all three
platforms. Windows uses a rounded window region, macOS uses a transparent window
and a clipped content layer, and GTK stores visual/input shapes on the widget
so they survive map and size changes. The existing smoke test checks that the
platform clipping configuration was applied.

Local Linux checks passed the example smoke test and the XTest interaction
driver. `XShapeGetRectangles` confirmed that both visual and input regions
exclude all four corners while retaining the edge midpoints and inner content.
Three window drags plus native tray Show, Hide and Quit interactions still
passed after clipping. GTK/X11 is the locally exercised display backend;
this does not establish native Wayland shape support.

## Remaining limits

Native Wayland, mixed-DPI monitors, accessibility, browser process crashes and
application distribution/installers have not been validated. These remain
release work rather than implied guarantees of the initial API.

Linux Conan packages describe the host distribution's shared libraries. Cache
entries do not establish binary portability across Linux distributions or
system-library upgrades.
