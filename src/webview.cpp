#include "detail/webview_backend.hpp"
#include <utility>

namespace mote {
WebRuntime::WebRuntime() : backend_(detail::make_runtime()) {}
WebRuntime::~WebRuntime() = default;
bool WebRuntime::has_live_views() const { return backend_->has_live_views(); }
WebView::WebView(WebRuntime& runtime, NativeHost host, WebViewOptions options) {
  detail::validate_size(options.bounds.width, options.bounds.height);
  backend_ = detail::make_webview(runtime.backend_, std::move(host), std::move(options));
  backend_->start();
}
WebView::~WebView() { backend_->close(); }
bool WebView::ready() const { auto keep = backend_; return keep->ready(); }
void WebView::navigate(const std::string& url) { auto keep = backend_; keep->navigate(url); }
void WebView::load_html(const std::string& html) { auto keep = backend_; keep->load_html(html); }
void WebView::evaluate_js(const std::string& script) { auto keep = backend_; keep->evaluate_js(script); }
void WebView::set_bounds(Rect bounds) {
  detail::validate_size(bounds.width, bounds.height);
  auto keep = backend_; keep->set_bounds(bounds);
}
void WebView::close() { auto keep = backend_; keep->close(); }
} // namespace mote
