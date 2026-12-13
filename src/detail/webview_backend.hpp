#pragma once
#include <mote/webview.hpp>
#include <stdexcept>

namespace mote::detail {
class RuntimeBackend {
public:
  virtual ~RuntimeBackend() = default;
  virtual bool has_live_views() const = 0;
};
class WebViewBackend {
public:
  virtual ~WebViewBackend() = default;
  virtual void start() = 0;
  virtual bool ready() const = 0;
  virtual void navigate(const std::string&) = 0;
  virtual void load_html(const std::string&) = 0;
  virtual void evaluate_js(const std::string&) = 0;
  virtual void set_bounds(Rect) = 0;
  virtual void close() = 0;
};
std::shared_ptr<RuntimeBackend> make_runtime();
std::shared_ptr<WebViewBackend> make_webview(
    std::shared_ptr<RuntimeBackend>, NativeHost, WebViewOptions);
inline void validate_size(int width, int height) {
  if (width <= 0 || height <= 0) throw std::invalid_argument("Size must be positive");
}
} // namespace mote::detail
