#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "detail/window_backend.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace mote::detail {
namespace {
std::atomic<bool> application_exists{false};
std::wstring utf16(const std::string& value) {
  if (value.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
      value.data(), static_cast<int>(value.size()), nullptr, 0);
  if (!n) throw std::invalid_argument("Invalid UTF-8 string");
  std::wstring result(n, L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
      static_cast<int>(value.size()), result.data(), n);
  return result;
}
class WinWindow;
LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
class WinApplication final : public ApplicationBackend {
public:
  DWORD thread = GetCurrentThreadId();
  HWND wake_window = nullptr;
  WinApplication() {
    if (application_exists.exchange(true)) throw std::logic_error("Only one Application may exist");
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance = instance; wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"Mote.MessageLoop";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      application_exists = false; throw std::runtime_error("Cannot register message window class");
    }
    wc.lpfnWndProc = window_proc; wc.lpszClassName = L"Mote.Window";
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      application_exists = false; throw std::runtime_error("Cannot register window class");
    }
    wake_window = CreateWindowExW(0, L"Mote.MessageLoop", L"", 0, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, instance, nullptr);
    if (!wake_window) { application_exists = false; throw std::runtime_error("Cannot create wake window"); }
  }
  ~WinApplication() override { DestroyWindow(wake_window); application_exists = false; }
  void check() const {
    if (GetCurrentThreadId() != thread) throw std::logic_error("Window operation must run on the UI thread");
  }
  void post(std::function<void()> task) override {
    { std::lock_guard<std::mutex> lock(mutex_);
      if (!accepting_) throw std::logic_error("Application is no longer accepting work");
      tasks_.push_back(std::move(task)); }
    PostMessageW(wake_window, WM_APP, 0, 0);
  }
  void quit(int code) override { code_ = code; quitting_ = true; PostMessageW(wake_window, WM_APP, 0, 0); }
  void shutdown() override {
    quitting_ = true;
    PostMessageW(wake_window, WM_APP, 0, 0);
    std::deque<std::function<void()>> discarded;
    { std::lock_guard<std::mutex> lock(mutex_); accepting_ = false; tasks_.swap(discarded); }
  }
  int run() override {
    check(); if (ran_) throw std::logic_error("Application::run may only be called once");
    ran_ = true;
    while (!quitting_) {
      for (int i = 0; i < 64 && !quitting_; ++i) {
        std::function<void()> task;
        { std::lock_guard<std::mutex> lock(mutex_);
          if (tasks_.empty()) break;
          task = std::move(tasks_.front()); tasks_.pop_front(); }
        task();
      }
      MSG message{};
      for (int i = 0; i < 64 && !quitting_ && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE); ++i) {
        if (message.message == WM_QUIT) { quit(static_cast<int>(message.wParam)); break; }
        TranslateMessage(&message); DispatchMessageW(&message);
      }
      if (quitting_) break;
      bool pending;
      { std::lock_guard<std::mutex> lock(mutex_); pending = !tasks_.empty(); }
      if (pending) continue;
      if (MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_FAILED)
        throw std::runtime_error("Message-loop wait failed");
    }
    shutdown(); return code_;
  }
private:
  std::mutex mutex_;
  std::deque<std::function<void()>> tasks_;
  std::atomic<bool> quitting_{false};
  std::atomic<int> code_{0};
  bool ran_ = false;
  bool accepting_ = true;
};

class WinWindow final : public WindowBackend, public std::enable_shared_from_this<WinWindow> {
public:
  WinWindow(std::shared_ptr<WinApplication> app, const WindowOptions& options)
      : app_(std::move(app)), draggable_(options.draggable) {
    app_->check();
    style_ = options.decorated ? WS_OVERLAPPEDWINDOW : WS_POPUP | WS_MINIMIZEBOX;
    if (!options.resizable) style_ &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    RECT rect{0, 0, options.size.width, options.size.height};
    if (!AdjustWindowRectEx(&rect, style_, FALSE, 0)) throw std::runtime_error("AdjustWindowRectEx failed");
    auto title = utf16(options.title);
    hwnd_ = CreateWindowExW(0, L"Mote.Window", title.c_str(), style_, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd_) throw std::runtime_error("CreateWindowExW failed");
    if (options.visible) show();
  }
  ~WinWindow() override {
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    DestroyWindow(hwnd_);
  }
  void show() override { app_->check(); ShowWindow(hwnd_, SW_SHOW); }
  void hide() override { app_->check(); ShowWindow(hwnd_, SW_HIDE); }
  void set_title(const std::string& value) override {
    app_->check(); auto title = utf16(value);
    if (!SetWindowTextW(hwnd_, title.c_str())) throw std::runtime_error("SetWindowTextW failed");
  }
  void set_size(Size value) override {
    app_->check(); RECT rect{0, 0, value.width, value.height};
    if (!AdjustWindowRectEx(&rect, style_, FALSE, 0) ||
        !SetWindowPos(hwnd_, nullptr, 0, 0, rect.right-rect.left, rect.bottom-rect.top,
          SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
      throw std::runtime_error("Cannot resize window");
  }
  Size size() const override {
    app_->check(); RECT rect{};
    if (!GetClientRect(hwnd_, &rect)) throw std::runtime_error("GetClientRect failed");
    return {rect.right - rect.left, rect.bottom - rect.top};
  }
  void set_position(int x, int y) override {
    app_->check();
    if (!SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE))
      throw std::runtime_error("Cannot move window");
  }
  void minimize() override { app_->check(); ShowWindow(hwnd_, SW_MINIMIZE); }
  void maximize() override { app_->check(); ShowWindow(hwnd_, SW_MAXIMIZE); }
  void restore() override { app_->check(); ShowWindow(hwnd_, SW_RESTORE); }
  void request_close() override { app_->check(); emit(WindowEventType::close_requested); }
  void set_event_handler(std::function<void(const WindowEvent&)> value) override {
    app_->check(); handler_ = std::move(value);
  }
  NativeHandle native_handle() const override { app_->check(); return Win32Handle{hwnd_}; }
  void emit(WindowEventType type) {
    auto keep = weak_from_this().lock();
    if (!keep) return;
    auto handler = handler_;
    if (handler) handler({type, size()});
    else if (type == WindowEventType::close_requested) app_->quit(0);
  }
  void native_failure() { app_->quit(1); }
  bool draggable() const { return draggable_; }
private:
  std::shared_ptr<WinApplication> app_;
  HWND hwnd_ = nullptr;
  DWORD style_ = 0;
  bool draggable_ = false;
  std::function<void(const WindowEvent&)> handler_;
};
LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* window = reinterpret_cast<WinWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (message == WM_NCCREATE) {
    window = static_cast<WinWindow*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
  }
  auto keep = window ? window->weak_from_this().lock() : nullptr;
  if (keep) {
    try {
      switch (message) {
        case WM_NCHITTEST: {
          const auto hit = DefWindowProcW(hwnd, message, wparam, lparam);
          return window->draggable() && hit == HTCLIENT ? HTCAPTION : hit;
        }
        case WM_CLOSE: window->emit(WindowEventType::close_requested); return 0;
        case WM_SIZE: window->emit(WindowEventType::resized); break;
        case WM_SETFOCUS: window->emit(WindowEventType::focus_gained); break;
        case WM_KILLFOCUS: window->emit(WindowEventType::focus_lost); break;
      }
    } catch (...) { window->native_failure(); }
    if (message == WM_CLOSE) return 0;
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}
} // namespace
std::shared_ptr<ApplicationBackend> make_application() { return std::make_shared<WinApplication>(); }
std::shared_ptr<WindowBackend> make_window(std::shared_ptr<ApplicationBackend> app, const WindowOptions& options) {
  auto native = std::dynamic_pointer_cast<WinApplication>(app);
  if (!native) throw std::invalid_argument("Invalid Win32 application");
  return std::make_shared<WinWindow>(native, options);
}
} // namespace mote::detail
