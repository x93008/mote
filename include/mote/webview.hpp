#pragma once
#include <mote/native_handle.hpp>
#include <functional>
#include <memory>
#include <string>

namespace mote {
namespace detail { class RuntimeBackend; class WebViewBackend; }

class WebRuntime {
public:
  // Uses the host platform's UI thread and native event loop. Construct after
  // Application (or initialize the corresponding native UI environment).
  WebRuntime();
  ~WebRuntime();
  WebRuntime(const WebRuntime&) = delete;
  WebRuntime& operator=(const WebRuntime&) = delete;
  bool has_live_views() const;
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
  WebView(WebRuntime&, NativeHost, WebViewOptions = {});
  ~WebView();
  WebView(const WebView&) = delete;
  WebView& operator=(const WebView&) = delete;
  bool ready() const;
  void navigate(const std::string& url);
  void load_html(const std::string& html);
  // Fire-and-forget. Use window.mote.postMessage(string) to return results.
  void evaluate_js(const std::string& script);
  void set_bounds(Rect);
  // Idempotent; on_closed marks completion, including initialization races.
  void close();
private:
  std::shared_ptr<detail::WebViewBackend> backend_;
};
} // namespace mote
