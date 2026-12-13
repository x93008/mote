#pragma once
#include <mote/window.hpp>

namespace mote::detail {
class ApplicationBackend {
public:
  virtual ~ApplicationBackend() = default;
  virtual int run() = 0;
  virtual void post(std::function<void()>) = 0;
  virtual void quit(int) = 0;
  // Cancel queued work before the public Application owner goes away.
  virtual void shutdown() {}
};
class WindowBackend {
public:
  virtual ~WindowBackend() = default;
  virtual void show() = 0;
  virtual void hide() = 0;
  virtual void set_title(const std::string&) = 0;
  virtual void set_size(Size) = 0;
  virtual Size size() const = 0;
  virtual void set_position(int, int) = 0;
  virtual void minimize() = 0;
  virtual void maximize() = 0;
  virtual void restore() = 0;
  virtual void request_close() = 0;
  virtual void set_event_handler(std::function<void(const WindowEvent&)>) = 0;
  virtual NativeHandle native_handle() const = 0;
};
std::shared_ptr<ApplicationBackend> make_application();
std::shared_ptr<WindowBackend> make_window(
    std::shared_ptr<ApplicationBackend>, const WindowOptions&);
} // namespace mote::detail
