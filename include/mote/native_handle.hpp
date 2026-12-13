#pragma once

#include <variant>
#include <memory>

namespace mote {

// Borrowed native hosts. The owner must outlive every view attached to it.
// Platform SDK headers are deliberately absent from the public API.
struct Win32Handle { void* hwnd = nullptr; };
struct CocoaHandle { void* ns_view = nullptr; };
struct GtkHandle { void* container = nullptr; };
using NativeHandle = std::variant<Win32Handle, CocoaHandle, GtkHandle>;

// keep_alive optionally retains a host supplied by mote::Window. For external
// hosts, the caller is responsible for retaining the native window.
struct NativeHost {
  NativeHandle handle;
  std::shared_ptr<void> keep_alive;
};

struct Size { int width = 800; int height = 600; };
struct Rect { int x = 0; int y = 0; int width = 800; int height = 600; };

} // namespace mote
