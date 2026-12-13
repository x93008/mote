#pragma once
#include <mote/native_handle.hpp>
#include <mote/webview_export.hpp>
#include <functional>
#include <memory>
#include <string>

namespace mote {
namespace detail { class RuntimeBackend; class WebViewBackend; }

class WebRuntime {
public:
  // Uses the host platform's UI thread and native event loop. Construct after
  // Application (or initialize the corresponding native UI environment).
  MOTE_WEBVIEW_EXPORT WebRuntime();
  MOTE_WEBVIEW_EXPORT ~WebRuntime();
  WebRuntime(const WebRuntime&) = delete;
  WebRuntime& operator=(const WebRuntime&) = delete;
  MOTE_WEBVIEW_EXPORT bool has_live_views() const;
private:
  std::shared_ptr<detail::RuntimeBackend> backend_;
  friend class WebView;
};

struct WebViewOptions {
  Rect bounds;
  std::string url = "about:blank";
  // Callbacks run on the UI thread and must not throw. Initialization is
  // asynchronous; do not navigate/evaluate until on_ready. Initialization
  // failures report on_error then close. Navigation/script errors report
  // on_error and leave the view available for recovery.
  std::function<void()> on_ready;
  std::function<void(const std::string&)> on_message;
  std::function<void(const std::string&)> on_error;
  std::function<void()> on_closed;
};

class WebView {
public:
  MOTE_WEBVIEW_EXPORT WebView(WebRuntime&, NativeHost, WebViewOptions = {});
  MOTE_WEBVIEW_EXPORT ~WebView();
  WebView(const WebView&) = delete;
  WebView& operator=(const WebView&) = delete;
  MOTE_WEBVIEW_EXPORT bool ready() const;
  MOTE_WEBVIEW_EXPORT void navigate(const std::string& url);
  MOTE_WEBVIEW_EXPORT void load_html(const std::string& html);
  // Fire-and-forget. Use window.mote.postMessage(string) to return results.
  MOTE_WEBVIEW_EXPORT void evaluate_js(const std::string& script);
  MOTE_WEBVIEW_EXPORT void set_bounds(Rect);
  // Idempotent; on_closed marks completion, including initialization races.
  MOTE_WEBVIEW_EXPORT void close();
private:
  std::shared_ptr<detail::WebViewBackend> backend_;
};
} // namespace mote
