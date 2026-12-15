#pragma once
#include <mote/native_handle.hpp>
#include <mote/window_export.hpp>
#include <functional>
#include <memory>
#include <string>

namespace mote {
namespace detail { class ApplicationBackend; class WindowBackend; }

// Construct and run on the process main thread. Only post()/quit() are
// thread-safe. Windows and views must be released before the Application.
class Application {
public:
  MOTE_WINDOW_EXPORT Application();
  MOTE_WINDOW_EXPORT ~Application();
  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;
  MOTE_WINDOW_EXPORT int run();
  // Posted tasks must not throw; work still queued at exit is cancelled.
  MOTE_WINDOW_EXPORT void post(std::function<void()> task);
  MOTE_WINDOW_EXPORT void quit(int exit_code = 0);
private:
  std::shared_ptr<detail::ApplicationBackend> backend_;
  friend class Window;
};

enum class WindowEventType { close_requested, resized, focus_gained, focus_lost };
struct WindowEvent { WindowEventType type; Size size; };
struct WindowOptions {
  std::string title = "Mote";
  Size size;
  bool visible = true;
  bool resizable = true;
  bool decorated = true;
  // Drag empty native client/background areas with the primary mouse button.
  // Embedded controls/WebViews keep their own input handling.
  bool draggable = false;
};

// All operations, including destruction, are main-thread-only. Size/bounds use
// native client coordinates (device pixels on Win32; logical units on GTK;
// points on macOS). NativeHost and its views must be used on that same thread.
class Window {
public:
  MOTE_WINDOW_EXPORT Window(Application&, const WindowOptions& = {});
  MOTE_WINDOW_EXPORT ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  MOTE_WINDOW_EXPORT void show();
  MOTE_WINDOW_EXPORT void hide();
  MOTE_WINDOW_EXPORT void set_title(const std::string&);
  MOTE_WINDOW_EXPORT void set_size(Size);
  MOTE_WINDOW_EXPORT Size size() const;
  MOTE_WINDOW_EXPORT void set_position(int x, int y);
  MOTE_WINDOW_EXPORT void minimize();
  MOTE_WINDOW_EXPORT void maximize();
  MOTE_WINDOW_EXPORT void restore();
  // Emits close_requested. Native close buttons do the same. The host is
  // retained until Window and attached WebViews release it. A handler should
  // close its views, then quit (or release the window). No handler: quit().
  MOTE_WINDOW_EXPORT void request_close();
  // Native event callbacks must not throw.
  MOTE_WINDOW_EXPORT void set_event_handler(std::function<void(const WindowEvent&)>);
  MOTE_WINDOW_EXPORT NativeHost native_host() const;
private:
  std::shared_ptr<detail::WindowBackend> backend_;
};
} // namespace mote
