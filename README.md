# Mote · 微尘

[![Native builds](https://github.com/x93008/mote/actions/workflows/ci.yml/badge.svg)](https://github.com/x93008/mote/actions/workflows/ci.yml)

A modular C++ foundation for cross-platform desktop applications using native
windows and system webviews.

Mote aims to become a C++ alternative to Tauri. This repository currently
implements the foundational window and webview modules, not the complete
application framework. Public APIs are experimental.

| Platform | Window backend | WebView backend |
| --- | --- | --- |
| Windows | Win32 | Microsoft WebView2 |
| macOS | AppKit | WKWebView |
| Linux | GTK 3 | WebKitGTK 4.1 |

The modules have independent CMake targets, `mote::window` and `mote::webview`.
Neither links the other. A small shared header describes native hosts, and
`Window::native_host()` retains the host while an attached webview uses it.
Mote does not bundle or build Chromium, CEF or Firefox.

Both modules support static and shared builds. Static is the default. For a
shared build with CMake:

```sh
cmake -S . -B build-shared -DBUILD_SHARED_LIBS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-shared --parallel
```

With Conan, add `-o '&:shared=True'` to `conan install` or `conan create`.
Static builds also expose the usual Conan `fPIC` option on Unix platforms.
Generated export headers and static/shared consumer definitions are included
in the installed SDK.

## Build

Requirements: C++17, CMake 3.21+, and the platform development tools.

### Linux

Install GTK/WebKitGTK development packages using your distribution:

```sh
# Debian / Ubuntu
sudo apt install build-essential cmake pkg-config libgtk-3-dev libwebkit2gtk-4.1-dev

# Arch Linux
sudo pacman -S base-devel cmake pkgconf gtk3 webkit2gtk-4.1
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
./build/examples/mote_window_demo
./build/examples/mote_browser_demo https://example.com
./build/examples/mote_ipc_demo
./build/examples/mote_frameless_tray_demo
```

The GTK backend works with the display backend selected by GTK, including X11
and Wayland. Window positioning and maximization remain subject to the window
manager/compositor. Native Wayland behavior still requires separate validation.

### Conan 2

The repository includes local recipes. Export/build the appropriate one first:

```sh
conan profile detect

# Linux: metadata for distribution-installed GTK/WebKitGTK libraries.
conan create recipes/linux-system --build=missing

# Windows: pinned Microsoft SDK headers and architecture-matched static loader.
conan create recipes/webview2 --build=missing
```

macOS uses the frameworks supplied with the platform SDK and needs neither
recipe. Then, on any supported platform:

```sh
conan install . -of build-conan -s build_type=Debug -s compiler.cppstd=17 --build=missing
cmake --preset conan-debug
cmake --build --preset conan-debug
```

Multi-configuration generators such as Visual Studio may emit `conan-default`
as the configure preset instead. Run `cmake --list-presets` and use the emitted
configure preset; build using `cmake --build <build-directory> --config Debug`.

Linux dependencies remain distribution-managed shared libraries. The Conan
recipe discovers them with pkg-config; it does not compile GTK/WebKit or install
system packages. `mote-webview2` packages the official SDK, not the WebView2
browser runtime. Windows requires the separately installed Microsoft WebView2
Runtime; the SDK loader is linked statically, so no `WebView2Loader.dll` is needed.

To create a local package of Mote itself:

```sh
conan create . -o '&:examples=False' --build=missing
```

## Independent modules

Build only the window module, without requiring a browser development package:

```sh
cmake -S . -B build-window -DMOTE_BUILD_WEBVIEW=OFF
cmake --build build-window --parallel
```

The webview module also builds without the window module using
`-DMOTE_BUILD_WINDOW=OFF -DMOTE_BUILD_EXAMPLES=OFF`. It accepts a native host
supplied by another application. External hosts must remain valid until
`on_closed`; GTK hosts must be `GtkFixed` containers, and Cocoa hosts are
`NSView` objects, not `NSWindow` objects.

After installation, CMake consumers can use:

```cmake
find_package(Mote CONFIG REQUIRED COMPONENTS window webview)
target_link_libraries(app PRIVATE mote::window mote::webview)
```

## Examples

- [`window_controls`](examples/window_controls.cpp): native window controls,
  resize events, and work posted from another thread.
- [`browser`](examples/browser.cpp): load a URL in a native webview and resize it
  with the window.
- [`ipc`](examples/ipc.cpp): embedded local HTML, JavaScript-to-C++ messages,
  and a C++ response evaluated in the page. Its HTML has no external resources.
- [`frameless_tray`](examples/frameless_tray.cpp): a native frameless window
  with 16px rounded corners, draggable across its entire surface, with a
  Show / Hide / Quit tray menu
  (menu bar on macOS). Escape exits. Linux requires an XEmbed-compatible tray.

Set `WindowOptions::decorated = false` for a frameless window and
`WindowOptions::draggable = true` to drag its native background. Embedded
controls and WebViews retain their own mouse handling. The tray example draws
directly on the native surface, so every part of its window can be dragged.

The JavaScript bridge sends UTF-8 strings:

```js
window.mote.postMessage(JSON.stringify({ type: "greeting", message: "Hello" }));
```

This is a low-level message channel, not yet a permissioned RPC system. A page
with the bridge can send messages to its host; applications decide which pages
they load and how to interpret those messages.

## Lifecycle

Create `Application`, windows, runtimes and views on the process main thread.
Keep the application alive until all native resources are released. Calls and
destructors are UI-thread-only, except thread-safe `Application::post/quit`.
Event callbacks must not throw.

Webview creation is asynchronous. Navigate, load HTML or execute scripts after
`on_ready`. Initialization failures report `on_error` then `on_closed`;
navigation/script errors report `on_error` without forcing closure. JavaScript
execution is fire-and-forget; return values through the message bridge.

Native close buttons emit `close_requested` without immediately destroying the
host. Close attached views first; `on_closed` is the point at which the host can
be released or the application can exit. `close()` is idempotent and handles
initialization still in progress. Without a window event handler, a close
request quits the application.

Sizes currently use native client units: device pixels on Windows, logical
units on GTK and points on macOS. A uniform DPI model is planned.

## Validation

```sh
cmake -S . -B build -DMOTE_BUILD_TESTS=ON -DMOTE_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Tests need a graphical session. For a virtual Linux display, use `xvfb-run -a ctest ...`.
They cover worker dispatch, window controls, JavaScript messaging and layout,
embedded NUL/Unicode messages, early/repeated closure, and retained native hosts.
Platform-specific evidence and remaining limits are in
[`docs/verification.md`](docs/verification.md).

See [`docs/roadmap.md`](docs/roadmap.md) for the framework direction.

## Download native build outputs

Download the latest development preview from
[GitHub Releases](https://github.com/x93008/mote/releases). Each preview contains
six native archives: static and shared builds for Windows, macOS and Linux.
Each archive includes the libraries, public headers, CMake package files and
all four example executables. Windows links the loader statically and includes its SDK license;
shared examples include their required Mote DLLs or relative library paths.

All six variants must pass their build, tests and relocated-install checks
before a preview is published. Only then are older automatically managed
previews removed. User-created stable releases are preserved. Actions artifacts
are temporary transport, not the download location.

This is a C++ ABI: use a compatible compiler, standard library, build mode and
runtime. Windows shared builds require the dynamic CRT (`/MD` or `/MDd`);
do not mix Debug/Release STL ABIs or unload a module while its objects/callbacks
are alive. See [`docs/artifacts.md`](docs/artifacts.md) for extraction, runtime
dependencies and preview retention.
