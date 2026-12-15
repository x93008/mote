# Native build downloads

Download the latest development preview from:
https://github.com/x93008/mote/releases

Binary builds are published as **pre-releases**, not stable product releases.
The latest preview contains these six archives and matching `.sha256` files:

| Platform | Static | Shared |
| --- | --- | --- |
| Windows x64 | `mote-Windows-X64-static.tar.gz` | `mote-Windows-X64-shared.tar.gz` |
| Linux x64 | `mote-Linux-X64-static.tar.gz` | `mote-Linux-X64-shared.tar.gz` |
| macOS ARM64 | `mote-macOS-ARM64-static.tar.gz` | `mote-macOS-ARM64-shared.tar.gz` |

GitHub Releases serves the archive directly; there is no outer Actions zip to
extract. For example:

```sh
tar -xzf mote-Linux-X64-shared.tar.gz
```

Extract static/shared variants into separate directories. Both variants retain
the same public API and library base names. The archive contains:

```text
include/mote/       Public headers and generated export headers
lib/               Static libraries or shared libraries/import libraries; CMake files
bin/               Shared DLLs on Windows
examples/          Window, browser, IPC and frameless/tray demo executables
share/mote/        Compiler, version and library-type build metadata
manifest.json      Source commit, platform, runner image and file checksums
README.md          These instructions
```

Windows links the WebView2 loader statically; `WebView2Loader.dll` is not needed.
The Microsoft SDK license is included. Static SDK archives also contain
`lib/WebView2LoaderStatic.lib`, linked automatically by the installed CMake
target; it is a build dependency, not a file to deploy beside your application.
Shared examples also have `mote_window.dll` / `mote_webview.dll` beside their
executables. Unix shared builds use library paths relative to the executable,
so the extracted directory can be moved as a unit.

## Run examples

In a graphical desktop session:

```sh
./mote/examples/mote_window_demo
./mote/examples/mote_browser_demo https://example.com
./mote/examples/mote_ipc_demo
./mote/examples/mote_frameless_tray_demo
```

On Windows use the corresponding `.exe` files. The IPC demo embeds its HTML.
The frameless/tray demo uses native drawing with 16px rounded corners: drag
anywhere on its window to move it, and use the tray/menu-bar menu to show, hide
or quit. Escape also quits.
On Linux its legacy XEmbed tray icon requires desktop tray support (or a
compatible extension); some GNOME and Wayland sessions have no such tray.
The window stays usable without a tray. Dragging requires holding the primary
mouse button and moving, rather than a single click.
The browser runtime itself is not bundled:

- Windows requires Microsoft WebView2 Runtime and the matching Microsoft Visual
  C++ runtime. Shared C++ clients must use a compatible MSVC toolchain and
  dynamic CRT, matching Debug/Release settings.
- macOS requires the matching architecture and a compatible OS version. These
  CI binaries are unsigned/not notarized, not production installers.
- Linux requires GTK 3 and WebKitGTK 4.1, with a compatible glibc/libstdc++
  baseline. Ubuntu 24.04 outputs are not guaranteed to work on older systems.

Use the manifest and `share/mote/build-info.json` to identify the actual build.
For CMake consumers, link the installed `mote::window` / `mote::webview` targets.
Deploy shared libraries with your application and retain the directory layout
used by the examples. The C++ API does not promise cross-toolchain ABI stability.

## Publication and retention

All six main-branch variants must pass before publication. The workflow creates
a draft `preview-<build-number>-<attempt>` release, uploads and checks all twelve
assets, then publishes it. Only after success are older automatically managed
preview releases and their assets deleted. Other releases are not touched.
Failed builds keep the previous usable preview; a failed upload removes its
new draft. A historical rerun cannot replace a newer published preview.

Actions artifacts only transfer files from the native jobs to the release job.
They are removed after successful publication and expire after one day if a
build is interrupted. Git source history/tags are separate from binary assets.
Release publication and cleanup are sequential API operations, not an atomic
transaction. Always use the Releases page to locate the current preview.
