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

## Artifact publication and retention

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

## Remaining limits

Native Wayland, mixed-DPI monitors, accessibility, browser process crashes and
application distribution/installers have not been validated. These remain
release work rather than implied guarantees of the initial API.

Linux Conan packages describe the host distribution's shared libraries. Cache
entries do not establish binary portability across Linux distributions or
system-library upgrades.
