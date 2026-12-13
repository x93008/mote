#include "detail/window_backend.hpp"
#include <stdexcept>
#include <utility>

namespace mote {
Application::Application() : backend_(detail::make_application()) {}
Application::~Application() { backend_->shutdown(); }
int Application::run() { auto keep = backend_; return keep->run(); }
void Application::post(std::function<void()> task) {
  if (!task) throw std::invalid_argument("Empty task");
  backend_->post(std::move(task));
}
void Application::quit(int code) { backend_->quit(code); }
Window::Window(Application& app, const WindowOptions& options) {
  if (options.size.width <= 0 || options.size.height <= 0)
    throw std::invalid_argument("Size must be positive");
  backend_ = detail::make_window(app.backend_, options);
}
Window::~Window() { backend_->set_event_handler({}); }
void Window::show() { auto keep = backend_; keep->show(); }
void Window::hide() { auto keep = backend_; keep->hide(); }
void Window::set_title(const std::string& title) { auto keep = backend_; keep->set_title(title); }
void Window::set_size(Size value) {
  if (value.width <= 0 || value.height <= 0)
    throw std::invalid_argument("Size must be positive");
  auto keep = backend_; keep->set_size(value);
}
Size Window::size() const { auto keep = backend_; return keep->size(); }
void Window::set_position(int x, int y) { auto keep = backend_; keep->set_position(x, y); }
void Window::minimize() { auto keep = backend_; keep->minimize(); }
void Window::maximize() { auto keep = backend_; keep->maximize(); }
void Window::restore() { auto keep = backend_; keep->restore(); }
void Window::request_close() { auto keep = backend_; keep->request_close(); }
void Window::set_event_handler(std::function<void(const WindowEvent&)> handler) {
  auto keep = backend_; keep->set_event_handler(std::move(handler));
}
NativeHost Window::native_host() const { auto keep = backend_; return {keep->native_handle(), keep}; }
} // namespace mote
