# Mote

Mote is being developed as independent `window` and `webview` C++ modules.
Both static and shared builds must remain supported by CMake and Conan. Public
non-inline methods use generated per-module export macros. Native downloads
belong in managed preview Releases; Actions artifacts are temporary transport.
Windows uses Win32/WebView2; macOS uses AppKit/WKWebView; Linux uses GTK 3/WebKitGTK 4.1.
The user explicitly approved GTK after comparing the alternatives. Do not introduce CEF.
Do not describe unbuilt backends as
verified, or a precompiled browser SDK as a source-built engine.

## Cloned Dependency Source

Read-only dependency source repositories are available under
`.slim/clonedeps/repos/` for inspection. Do not edit these clones.

- `.slim/clonedeps/repos/chromiumembedded__cef/` - `chromiumembedded/cef` at `148aa70c7f1de07fdc916ca31cb74a3e94daa97b`; inspect its GN build and binary-distribution CMake templates to establish the engine source-build boundary.
