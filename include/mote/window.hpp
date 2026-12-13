#pragma once
#include <mote/native_handle.hpp>
#include <functional>
#include <memory>
#include <string>

namespace mote {
namespace detail { class ApplicationBackend; class WindowBackend; }

// Construct and run on the process main thread. Only post()/quit() are
// thread-safe. Windows and views must be released before the Application.
class Application {
public:
  Application();
  ~Application();
  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;
  int run();
  // Posted tasks must not throw; work still queued at exit is cancelled.
  void post(std::function<void()> task);
  void quit(int exit_code = 0);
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
};

// All operations, including destruction, are main-thread-only. Size/bounds use
// native client coordinates (device pixels on Win32; logical units on GTK;
// points on macOS). NativeHost and its views must be used on that same thread.
class Window {
public:
  Window(Application&, const WindowOptions& = {});
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  void show();
  void hide();
  void set_title(const std::string&);
  void set_size(Size);
  Size size() const;
  void set_position(int x, int y);
  void minimize();
  void maximize();
  void restore();
  // Emits close_requested. Native close buttons do the same. The host is
  // retained until Window and attached WebViews release it. A handler should
  // close its views, then quit (or release the window). No handler: quit().
  void request_close();
  // Native event callbacks must not throw.
  void set_event_handler(std::function<void(const WindowEvent&)>);
  NativeHost native_host() const;
private:
  std::shared_ptr<detail::WindowBackend> backend_;
};
} // namespace mote
