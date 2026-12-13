# Direction

Mote is intended to become a C++ application framework that can serve the same
kind of desktop applications as Tauri. The native window/webview foundation is
the first milestone, not the final product.

## Foundation

Keep `mote::window` and `mote::webview` independently usable. Complete and verify
native lifecycle, asynchronous initialization, thread dispatch and error
reporting across Windows, macOS and Linux. Preserve an uncomplicated CMake
consumer interface and reproducible Conan dependency recipes.

The current baseline supplies native window controls, native WebView embedding,
HTML/URL loading, JavaScript execution and string IPC. It has no bundled browser
engine or separate CEF fork. Its C++17 interface is still subject to revision.

## Application runtime

Build structured, asynchronous request/response IPC above the raw channel, with
request IDs, cancellation, typed errors and an explicit capability model.
Navigation/origin decisions must precede exposing privileged native operations.
Support trusted local assets through a custom protocol with canonical path
validation, MIME types and appropriate content security policy.

Add a small application configuration format and a JavaScript/TypeScript client
for invoking commands and receiving events. Keep those conveniences separate
from the low-level host interfaces; do not bake an application-specific command
registry into native backend code.

## Desktop capabilities and tooling

Add menus, tray support, dialogs, clipboard and filesystem capabilities through
explicit modules rather than unconditional dependencies. Introduce a consistent
DPI model, accessibility coverage, multi-window coordination and crash behavior.

Build a development workflow with frontend server integration, production asset
embedding, packaging, signing/notarization and platform installers. Design update
verification before adding an updater. These are planned features, not current
capabilities.

## Release gate

A version suitable for application developers needs tested native platform
matrices, documented browser/runtime baselines, isolated failure handling,
installation/consumer tests, IPC and asset-boundary tests, a selected project
license, and release artifacts whose dependencies and provenance are clear.
Passing Linux rendering tests alone does not establish this gate.
