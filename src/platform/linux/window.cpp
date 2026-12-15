#include "detail/window_backend.hpp"
#include <gtk/gtk.h>
#include <atomic>
#include <exception>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace mote::detail {
namespace {
std::atomic<bool> application_exists{false};
class GtkApplicationBackend final : public ApplicationBackend, public std::enable_shared_from_this<GtkApplicationBackend> {
public:
  std::thread::id owner = std::this_thread::get_id();
  GMainContext* context = nullptr;
  GtkApplicationBackend() {
    if (application_exists.exchange(true)) throw std::logic_error("Only one Application may exist");
    if (!gtk_init_check(nullptr, nullptr)) {
      application_exists = false;
      throw std::runtime_error("Cannot initialize GTK; a graphical display is required");
    }
    context = g_main_context_ref(g_main_context_default());
    loop_ = g_main_loop_new(context, FALSE);
  }
  ~GtkApplicationBackend() override {
    shutdown();
    g_main_loop_unref(loop_); g_main_context_unref(context); application_exists = false;
  }
  void check() const {
    if (std::this_thread::get_id() != owner)
      throw std::logic_error("Window operation must run on the UI thread");
  }
  int run() override {
    check(); if (ran_) throw std::logic_error("Application::run may only be called once");
    ran_ = true;
    if (!quitting_) g_main_loop_run(loop_);
    shutdown();
    return code_;
  }
  void post(std::function<void()> task) override {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!accepting_) throw std::logic_error("Application is no longer accepting work");
    tasks_.push_back(std::move(task));
    attach_source();
  }
  void quit(int code) override {
    code_ = code; quitting_ = true;
    // Queue the stop to cover a worker racing between run's check and entry.
    // The source retains only a weak owner, never a loop/task ownership cycle.
    std::lock_guard<std::mutex> lock(mutex_);
    if (!accepting_) return;
    std::weak_ptr<GtkApplicationBackend> weak = shared_from_this();
    tasks_.push_back([weak] { if (auto self = weak.lock()) g_main_loop_quit(self->loop_); });
    attach_source();
  }
  void shutdown() override {
    quitting_ = true;
    g_main_loop_quit(loop_);
    guint source;
    std::deque<std::function<void()>> discarded;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      accepting_ = false; source = source_; source_ = 0;
      tasks_.swap(discarded);
    }
    if (source) g_source_remove(source);
  }
private:
  GMainLoop* loop_ = nullptr;
  bool ran_ = false;
  std::atomic<bool> quitting_{false};
  std::atomic<int> code_{0};
  std::mutex mutex_;
  std::deque<std::function<void()>> tasks_;
  guint source_ = 0;
  bool accepting_ = true;
  void attach_source() {
    if (source_) return;
    auto* weak = new std::weak_ptr<GtkApplicationBackend>(shared_from_this());
    source_ = g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer data) noexcept -> gboolean {
      try {
        auto self = static_cast<std::weak_ptr<GtkApplicationBackend>*>(data)->lock();
        return self ? self->drain() : G_SOURCE_REMOVE;
      } catch (...) { std::terminate(); }
    }, weak, [](gpointer data) { delete static_cast<std::weak_ptr<GtkApplicationBackend>*>(data); });
  }
  gboolean drain() {
    for (unsigned i = 0; i < 64; ++i) {
      std::function<void()> task;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!accepting_ || tasks_.empty()) { source_ = 0; return G_SOURCE_REMOVE; }
        task = std::move(tasks_.front()); tasks_.pop_front();
      }
      task();
    }
    return G_SOURCE_CONTINUE;
  }
};
class GtkWindowBackend final : public WindowBackend,
                               public std::enable_shared_from_this<GtkWindowBackend> {
public:
  GtkWindowBackend(std::shared_ptr<GtkApplicationBackend> app, const WindowOptions& options)
      : app_(std::move(app)), draggable_(options.draggable) {
    app_->check();
    window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_object_ref_sink(window_);
    container_ = gtk_fixed_new();
    gtk_container_add(GTK_CONTAINER(window_), container_);
    gtk_window_set_title(GTK_WINDOW(window_), options.title.c_str());
    gtk_window_set_default_size(GTK_WINDOW(window_), options.size.width, options.size.height);
    gtk_window_set_resizable(GTK_WINDOW(window_), options.resizable);
    gtk_window_set_decorated(GTK_WINDOW(window_), options.decorated);
    if (draggable_) gtk_widget_add_events(window_, GDK_BUTTON_PRESS_MASK);
    if (options.visible) gtk_widget_show_all(window_);
  }
  void connect() {
    g_signal_connect(window_, "delete-event", G_CALLBACK(on_delete), this);
    g_signal_connect(container_, "size-allocate", G_CALLBACK(on_size), this);
    g_signal_connect(window_, "focus-in-event", G_CALLBACK(on_focus_in), this);
    g_signal_connect(window_, "focus-out-event", G_CALLBACK(on_focus_out), this);
    if (draggable_) g_signal_connect(window_, "button-press-event", G_CALLBACK(on_button), this);
  }
  ~GtkWindowBackend() override {
    g_signal_handlers_disconnect_by_data(window_, this);
    g_signal_handlers_disconnect_by_data(container_, this);
    gtk_widget_destroy(window_); g_object_unref(window_);
  }
  void show() override { app_->check(); gtk_widget_show_all(window_); gtk_window_present(GTK_WINDOW(window_)); }
  void hide() override { app_->check(); gtk_widget_hide(window_); }
  void set_title(const std::string& title) override { app_->check(); gtk_window_set_title(GTK_WINDOW(window_), title.c_str()); }
  void set_size(Size value) override { app_->check(); gtk_window_resize(GTK_WINDOW(window_), value.width, value.height); }
  Size size() const override {
    app_->check(); int width, height;
    gtk_window_get_size(GTK_WINDOW(window_), &width, &height);
    return {width, height};
  }
  void set_position(int x, int y) override { app_->check(); gtk_window_move(GTK_WINDOW(window_), x, y); }
  void minimize() override { app_->check(); gtk_window_iconify(GTK_WINDOW(window_)); }
  void maximize() override { app_->check(); gtk_window_maximize(GTK_WINDOW(window_)); }
  void restore() override {
    app_->check(); gtk_window_unmaximize(GTK_WINDOW(window_)); gtk_window_deiconify(GTK_WINDOW(window_));
  }
  void request_close() override { app_->check(); emit({WindowEventType::close_requested, size()}); }
  void set_event_handler(std::function<void(const WindowEvent&)> callback) override {
    app_->check(); handler_ = std::move(callback);
  }
  NativeHandle native_handle() const override { app_->check(); return GtkHandle{container_}; }
private:
  std::shared_ptr<GtkApplicationBackend> app_;
  GtkWidget* window_ = nullptr;
  GtkWidget* container_ = nullptr;
  bool draggable_ = false;
  std::function<void(const WindowEvent&)> handler_;
  void emit(const WindowEvent& event) {
    auto keep = shared_from_this();
    auto callback = handler_;
    if (callback) callback(event);
    else if (event.type == WindowEventType::close_requested) app_->quit(0);
  }
  static gboolean on_delete(GtkWidget*, GdkEvent*, gpointer data) noexcept {
    try { static_cast<GtkWindowBackend*>(data)->request_close(); }
    catch (...) { std::terminate(); }
    return TRUE; // Retain the host until Window and all attached views release it.
  }
  static gboolean on_button(GtkWidget* widget, GdkEventButton* event, gpointer data) noexcept {
    if (event->type != GDK_BUTTON_PRESS || event->button != GDK_BUTTON_PRIMARY) return FALSE;
    const auto* self = static_cast<GtkWindowBackend*>(data);
    auto* target = gtk_get_event_widget(reinterpret_cast<GdkEvent*>(event));
    if (target != widget && target != self->container_) return FALSE;
    gtk_window_begin_move_drag(GTK_WINDOW(widget), static_cast<gint>(event->button),
        static_cast<gint>(event->x_root), static_cast<gint>(event->y_root), event->time);
    return TRUE;
  }
  static void on_size(GtkWidget*, GtkAllocation* size, gpointer data) noexcept {
    try { static_cast<GtkWindowBackend*>(data)->emit({WindowEventType::resized, {size->width, size->height}}); }
    catch (...) { std::terminate(); }
  }
  static gboolean on_focus_in(GtkWidget*, GdkEvent*, gpointer data) noexcept {
    try { auto* self = static_cast<GtkWindowBackend*>(data); self->emit({WindowEventType::focus_gained, self->size()}); }
    catch (...) { std::terminate(); }
    return FALSE;
  }
  static gboolean on_focus_out(GtkWidget*, GdkEvent*, gpointer data) noexcept {
    try { auto* self = static_cast<GtkWindowBackend*>(data); self->emit({WindowEventType::focus_lost, self->size()}); }
    catch (...) { std::terminate(); }
    return FALSE;
  }
};
} // namespace
std::shared_ptr<ApplicationBackend> make_application() { return std::make_shared<GtkApplicationBackend>(); }
std::shared_ptr<WindowBackend> make_window(std::shared_ptr<ApplicationBackend> app, const WindowOptions& options) {
  auto native = std::dynamic_pointer_cast<GtkApplicationBackend>(app);
  if (!native) throw std::invalid_argument("Invalid GTK application");
  auto window = std::make_shared<GtkWindowBackend>(native, options);
  window->connect();
  return window;
}
} // namespace mote::detail
