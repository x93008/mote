#include "detail/webview_backend.hpp"
#include <webkit2/webkit2.h>
#include <exception>
#include <thread>
#include <utility>

namespace mote::detail {
namespace {
class GtkRuntime final : public RuntimeBackend {
public:
  std::thread::id owner = std::this_thread::get_id();
  WebKitWebContext* context = nullptr;
  unsigned live = 0;
  GtkRuntime() {
    if (!gtk_init_check(nullptr, nullptr))
      throw std::runtime_error("Cannot initialize GTK; a graphical display is required");
    context = webkit_web_context_new();
    if (!context) throw std::runtime_error("Cannot create WebKit context");
  }
  ~GtkRuntime() override { g_object_unref(context); }
  void check() const {
    if (std::this_thread::get_id() != owner)
      throw std::logic_error("WebView operation must run on its UI thread");
  }
  bool has_live_views() const override { check(); return live != 0; }
};

class GtkWebView final : public WebViewBackend, public std::enable_shared_from_this<GtkWebView> {
public:
  GtkWebView(std::shared_ptr<GtkRuntime> runtime, NativeHost host, WebViewOptions options)
      : runtime_(std::move(runtime)), host_(std::move(host)), options_(std::move(options)) {
    runtime_->check();
    auto* native = std::get_if<GtkHandle>(&host_.handle);
    if (!native || !native->container || !GTK_IS_FIXED(native->container))
      throw std::invalid_argument("WebKitGTK requires a live GtkFixed host");
    ++runtime_->live;
  }
  ~GtkWebView() override = default;
  void start() override {
    auto* keep = new std::shared_ptr<GtkWebView>(shared_from_this());
    source_ = g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer data) noexcept -> gboolean {
      auto self = *static_cast<std::shared_ptr<GtkWebView>*>(data);
      self->source_ = 0;
      try { self->initialize(); } catch (const std::exception& error) { self->fail(error.what()); }
      catch (...) { std::terminate(); }
      return G_SOURCE_REMOVE;
    }, keep, [](gpointer data) { delete static_cast<std::shared_ptr<GtkWebView>*>(data); });
  }
  bool ready() const override { runtime_->check(); return ready_ && !closed_; }
  void navigate(const std::string& url) override {
    require_ready(); webkit_web_view_load_uri(view_, url.c_str());
  }
  void load_html(const std::string& html) override {
    require_ready(); webkit_web_view_load_html(view_, html.c_str(), "about:blank");
  }
  void evaluate_js(const std::string& script) override {
    require_ready();
    auto* weak = new std::weak_ptr<GtkWebView>(shared_from_this());
    webkit_web_view_evaluate_javascript(view_, script.data(), static_cast<gssize>(script.size()),
        nullptr, nullptr, cancellable_, [](GObject* object, GAsyncResult* result, gpointer data) noexcept {
      std::unique_ptr<std::weak_ptr<GtkWebView>> weak(static_cast<std::weak_ptr<GtkWebView>*>(data));
      GError* error = nullptr;
      auto* value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, &error);
      if (value) g_object_unref(value);
      if (error) {
        if (auto self = weak->lock()) {
          if (!self->closed_ && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
            self->report(error->message);
        }
        g_error_free(error);
      }
    }, weak);
  }
  void set_bounds(Rect bounds) override {
    runtime_->check();
    if (closed_) throw std::logic_error("WebView is closed");
    options_.bounds = bounds;
    if (view_) {
      gtk_fixed_move(GTK_FIXED(std::get<GtkHandle>(host_.handle).container), GTK_WIDGET(view_), bounds.x, bounds.y);
      if (closed_) return;
      gtk_widget_set_size_request(GTK_WIDGET(view_), bounds.width, bounds.height);
    }
  }
  void close() override {
    runtime_->check();
    if (closed_) return;
    auto keep = shared_from_this();
    closed_ = true; ready_ = false;
    if (source_) { g_source_remove(source_); source_ = 0; }
    if (cancellable_) { g_cancellable_cancel(cancellable_); g_object_unref(cancellable_); cancellable_ = nullptr; }
    if (view_) {
      auto* manager = webkit_web_view_get_user_content_manager(view_);
      g_signal_handlers_disconnect_by_data(manager, this);
      webkit_user_content_manager_unregister_script_message_handler(manager, "mote");
      g_signal_handlers_disconnect_by_data(view_, this);
      webkit_web_view_stop_loading(view_);
      gtk_widget_destroy(GTK_WIDGET(view_));
      g_object_unref(view_); view_ = nullptr;
    }
    host_.keep_alive.reset();
    --runtime_->live;
    auto callback = std::move(options_.on_closed);
    options_.on_ready = {}; options_.on_message = {}; options_.on_error = {};
    if (callback) callback();
  }
private:
  std::shared_ptr<GtkRuntime> runtime_;
  NativeHost host_;
  WebViewOptions options_;
  WebKitWebView* view_ = nullptr;
  GCancellable* cancellable_ = nullptr;
  guint source_ = 0;
  bool ready_ = false;
  bool closed_ = false;
  void require_ready() const {
    if (!ready()) throw std::logic_error("WebView is not ready");
  }
  void initialize() {
    if (closed_) return;
    view_ = WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(runtime_->context));
    if (!view_) { fail("Cannot create WebKitGTK view"); return; }
    g_object_ref_sink(view_);
    auto* manager = webkit_web_view_get_user_content_manager(view_);
    g_signal_connect(manager, "script-message-received::mote", G_CALLBACK(on_message), this);
    if (!webkit_user_content_manager_register_script_message_handler(manager, "mote")) {
      fail("Cannot register JavaScript bridge"); return;
    }
    const char* bridge = "window.mote={postMessage:function(s){window.webkit.messageHandlers.mote.postMessage(String(s));}};";
    auto* script = webkit_user_script_new(bridge, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(manager, script);
    webkit_user_script_unref(script);
    g_signal_connect(view_, "load-failed", G_CALLBACK(on_load_failed), this);
    cancellable_ = g_cancellable_new();
    const auto bounds = options_.bounds;
    gtk_fixed_put(GTK_FIXED(std::get<GtkHandle>(host_.handle).container), GTK_WIDGET(view_), bounds.x, bounds.y);
    if (closed_) return;
    gtk_widget_set_size_request(GTK_WIDGET(view_), bounds.width, bounds.height);
    if (closed_) return;
    gtk_widget_show(GTK_WIDGET(view_));
    if (closed_) return;
    ready_ = true;
    webkit_web_view_load_uri(view_, options_.url.c_str());
    auto callback = options_.on_ready;
    if (callback) callback();
  }
  void report(const std::string& error) noexcept {
    try { auto keep = shared_from_this(); auto callback = options_.on_error; if (callback) callback(error); }
    catch (...) { std::terminate(); }
  }
  void fail(const std::string& error) noexcept {
    report(error);
    try { close(); } catch (...) { std::terminate(); }
  }
  static void on_message(WebKitUserContentManager*, WebKitJavascriptResult* result, gpointer data) noexcept {
    try {
      auto self = static_cast<GtkWebView*>(data)->shared_from_this();
      if (self->closed_) return;
      auto* value = webkit_javascript_result_get_js_value(result);
      if (!jsc_value_is_string(value)) return;
      auto* bytes = jsc_value_to_string_as_bytes(value);
      gsize length = 0;
      auto* text = static_cast<const char*>(g_bytes_get_data(bytes, &length));
      std::string message = length ? std::string(text, length) : std::string{}; g_bytes_unref(bytes);
      auto callback = self->options_.on_message;
      if (callback) callback(message);
    } catch (...) { std::terminate(); }
  }
  static gboolean on_load_failed(WebKitWebView*, WebKitLoadEvent, const gchar*, GError* error, gpointer data) noexcept {
    auto* self = static_cast<GtkWebView*>(data);
    if (!g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED)) self->report(error->message);
    return FALSE;
  }
};
} // namespace
std::shared_ptr<RuntimeBackend> make_runtime() { return std::make_shared<GtkRuntime>(); }
std::shared_ptr<WebViewBackend> make_webview(std::shared_ptr<RuntimeBackend> runtime,
                                           NativeHost host, WebViewOptions options) {
  auto native = std::dynamic_pointer_cast<GtkRuntime>(runtime);
  if (!native) throw std::invalid_argument("Invalid WebKitGTK runtime");
  return std::make_shared<GtkWebView>(native, std::move(host), std::move(options));
}
} // namespace mote::detail
