#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include "detail/webview_backend.hpp"
#include <sstream>
#include <filesystem>
#include <cstdint>
#include <utility>

namespace mote::detail {
namespace {
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
std::wstring utf16(const std::string& value) {
  if (value.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
  if (!n) throw std::invalid_argument("Invalid UTF-8 string");
  std::wstring result(n, L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), n);
  return result;
}
std::string utf8(const wchar_t* text) {
  const int length = static_cast<int>(wcslen(text));
  const int n = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
  std::string result(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, length, result.data(), n, nullptr, nullptr);
  return result;
}
std::string error_text(const char* operation, HRESULT error) {
  std::ostringstream output; output << operation << " failed (HRESULT 0x" << std::hex << static_cast<unsigned long>(error) << ')';
  return output.str();
}
std::wstring profile_path() {
  wchar_t local[MAX_PATH]{};
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,
                             nullptr, SHGFP_TYPE_CURRENT, local)))
    throw std::runtime_error("Cannot locate LocalAppData for WebView2");
  std::wstring executable(32768, L'\0');
  const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
  if (!length || length == executable.size()) throw std::runtime_error("Cannot identify application path");
  executable.resize(length);
  std::uint64_t hash = 14695981039346656037ULL;
  for (wchar_t ch : executable) { hash ^= static_cast<std::uint16_t>(ch); hash *= 1099511628211ULL; }
  std::wostringstream identifier; identifier << std::hex << hash;
  auto path = std::filesystem::path(local) / L"Mote" / L"WebView2" / identifier.str();
  std::filesystem::create_directories(path);
  return path.wstring();
}
std::string decode_message(const std::string& value) {
  auto digit = [](char ch) -> int {
    if (ch >= '0' && ch <= '9') return ch-'0';
    if (ch >= 'a' && ch <= 'f') return ch-'a'+10;
    if (ch >= 'A' && ch <= 'F') return ch-'A'+10;
    return -1;
  };
  std::string result;
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '%') {
      if (i+2 >= value.size() || digit(value[i+1]) < 0 || digit(value[i+2]) < 0)
        throw std::invalid_argument("Invalid bridge message encoding");
      result += static_cast<char>((digit(value[i+1]) << 4) | digit(value[i+2])); i += 2;
    } else result += value[i];
  }
  return result;
}
class WinRuntime final : public RuntimeBackend {
public:
  using CreateEnvironment = HRESULT (STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
      ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
  CreateEnvironment create_environment = nullptr;
  unsigned live = 0;
  WinRuntime() : profile_(profile_path()) {
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(result)) throw std::runtime_error(error_text("CoInitializeEx(STA)", result));
    module_ = LoadLibraryExW(L"WebView2Loader.dll", nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module_) { CoUninitialize(); throw std::runtime_error("Cannot load WebView2Loader.dll; copy the matching SDK loader beside the executable"); }
    create_environment = reinterpret_cast<CreateEnvironment>(GetProcAddress(module_, "CreateCoreWebView2EnvironmentWithOptions"));
    if (!create_environment) {
      FreeLibrary(module_); CoUninitialize(); throw std::runtime_error("Invalid WebView2 loader");
    }
  }
  ~WinRuntime() override { FreeLibrary(module_); CoUninitialize(); }
  void check() const {
    if (GetCurrentThreadId() != thread_) throw std::logic_error("WebView2 requires its initializing STA thread");
  }
  bool has_live_views() const override { check(); return live != 0; }
  const wchar_t* profile() const { return profile_.c_str(); }
private:
  std::wstring profile_;
  DWORD thread_ = GetCurrentThreadId();
  HMODULE module_ = nullptr;
};

class WinWebView final : public WebViewBackend, public std::enable_shared_from_this<WinWebView> {
public:
  WinWebView(std::shared_ptr<WinRuntime> runtime, NativeHost host, WebViewOptions options)
      : runtime_(std::move(runtime)), host_(std::move(host)), options_(std::move(options)) {
    runtime_->check(); auto* native = std::get_if<Win32Handle>(&host_.handle);
    if (!native || !IsWindow(static_cast<HWND>(native->hwnd)))
      throw std::invalid_argument("WebView2 requires a live HWND host");
    if (GetWindowThreadProcessId(static_cast<HWND>(native->hwnd), nullptr) != GetCurrentThreadId())
      throw std::invalid_argument("WebView2 host must belong to the initializing STA thread");
    ++runtime_->live;
  }
  void start() override {
    pending_creation_ = true;
    auto self = shared_from_this();
    const HRESULT result = runtime_->create_environment(nullptr, runtime_->profile(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
          [self](HRESULT error, ICoreWebView2Environment* environment) -> HRESULT {
      try {
        if (self->closing_) { self->pending_creation_ = false; self->finish_close(); return S_OK; }
        if (FAILED(error) || !environment) {
          self->pending_creation_ = false; self->fail(error_text("Create WebView2 environment (install the WebView2 Runtime)", FAILED(error) ? error : E_FAIL)); return S_OK;
        }
        self->environment_ = environment;
        const auto parent = static_cast<HWND>(std::get<Win32Handle>(self->host_.handle).hwnd);
        const HRESULT created = environment->CreateCoreWebView2Controller(parent,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
              [self](HRESULT status, ICoreWebView2Controller* controller) -> HRESULT {
          try {
            if (controller) self->controller_ = controller;
            if (self->closing_) { self->pending_creation_ = false; self->finish_close(); return S_OK; }
            if (FAILED(status) || !controller) {
              self->pending_creation_ = false;
              self->fail(error_text("Create WebView2 controller", FAILED(status) ? status : E_FAIL)); return S_OK;
            }
            self->initialize_controller();
          } catch (const std::exception& exception) { self->pending_creation_ = false; self->fail(exception.what()); }
          catch (...) { std::terminate(); }
          return S_OK;
        }).Get());
        if (FAILED(created)) { self->pending_creation_ = false; self->fail(error_text("CreateCoreWebView2Controller", created)); }
      } catch (const std::exception& exception) { self->pending_creation_ = false; self->fail(exception.what()); }
      catch (...) { std::terminate(); }
      return S_OK;
    }).Get());
    if (FAILED(result)) { pending_creation_ = false; fail(error_text("CreateCoreWebView2EnvironmentWithOptions", result)); }
  }
  bool ready() const override { runtime_->check(); return ready_ && !closing_; }
  void navigate(const std::string& url) override {
    require_ready(); auto value = utf16(url); require(webview_->Navigate(value.c_str()), "Navigate");
  }
  void load_html(const std::string& html) override {
    require_ready(); auto value = utf16(html); require(webview_->NavigateToString(value.c_str()), "NavigateToString");
  }
  void evaluate_js(const std::string& script) override {
    require_ready(); auto value = utf16(script); std::weak_ptr<WinWebView> weak = shared_from_this();
    require(webview_->ExecuteScript(value.c_str(), Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [weak](HRESULT error, LPCWSTR) -> HRESULT {
      if (FAILED(error)) if (auto self = weak.lock()) if (!self->closing_) self->report(error_text("ExecuteScript", error));
      return S_OK;
    }).Get()), "ExecuteScript");
  }
  void set_bounds(Rect bounds) override {
    runtime_->check(); if (closing_) throw std::logic_error("WebView is closing");
    options_.bounds = bounds;
    if (controller_) require(controller_->put_Bounds({bounds.x, bounds.y, bounds.x+bounds.width, bounds.y+bounds.height}), "Set bounds");
  }
  void close() override {
    runtime_->check(); if (closed_) return;
    closing_ = true; ready_ = false;
    if (!pending_creation_) finish_close();
  }
private:
  std::shared_ptr<WinRuntime> runtime_;
  NativeHost host_;
  WebViewOptions options_;
  ComPtr<ICoreWebView2Environment> environment_;
  ComPtr<ICoreWebView2Controller> controller_;
  ComPtr<ICoreWebView2> webview_;
  EventRegistrationToken message_token_{};
  bool subscribed_ = false;
  bool pending_creation_ = false;
  bool ready_ = false;
  bool closing_ = false;
  bool closed_ = false;
  void require_ready() const { if (!ready()) throw std::logic_error("WebView is not ready"); }
  static void require(HRESULT result, const char* operation) {
    if (FAILED(result)) throw std::runtime_error(error_text(operation, result));
  }
  void report(const std::string& error) noexcept {
    try { auto keep = shared_from_this(); auto callback = options_.on_error; if (callback) callback(error); }
    catch (...) { std::terminate(); }
  }
  void fail(const std::string& error) noexcept {
    if (!closing_) report(error);
    try { close(); } catch (...) { std::terminate(); }
  }
  void finish_close() {
    if (closed_) return;
    auto keep = shared_from_this(); closing_ = true; closed_ = true; ready_ = false;
    if (subscribed_ && webview_) webview_->remove_WebMessageReceived(message_token_);
    subscribed_ = false;
    if (controller_) controller_->Close();
    webview_.Reset(); controller_.Reset(); environment_.Reset(); host_.keep_alive.reset();
    --runtime_->live;
    auto callback = std::move(options_.on_closed);
    options_.on_ready = {}; options_.on_message = {}; options_.on_error = {};
    if (callback) callback();
  }
  void initialize_controller() {
    require(controller_->get_CoreWebView2(&webview_), "Get CoreWebView2");
    if (cancel_setup()) return;
    set_bounds(options_.bounds);
    if (cancel_setup()) return;
    require(controller_->put_IsVisible(TRUE), "Show WebView2");
    if (cancel_setup()) return;
    std::weak_ptr<WinWebView> weak = shared_from_this();
    require(webview_->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
      try {
        auto self = weak.lock(); if (!self || self->closing_) return S_OK;
        LPWSTR text = nullptr;
        if (SUCCEEDED(args->TryGetWebMessageAsString(&text)) && text) {
          std::string message;
          try { message = decode_message(utf8(text)); }
          catch (const std::invalid_argument&) {
            CoTaskMemFree(text); self->report("Invalid JavaScript bridge message encoding"); return S_OK;
          }
          catch (...) { CoTaskMemFree(text); throw; }
          CoTaskMemFree(text);
          auto callback = self->options_.on_message; if (callback) callback(message);
        }
      } catch (...) { std::terminate(); }
      return S_OK;
    }).Get(), &message_token_), "Register WebMessageReceived");
    subscribed_ = true;
    if (cancel_setup()) return;
    auto self = shared_from_this();
    pending_creation_ = true;
    const HRESULT added = webview_->AddScriptToExecuteOnDocumentCreated(
        L"if(window.top===window){window.mote={postMessage:function(s){window.chrome.webview.postMessage(encodeURIComponent(String(s)));}};}",
        Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
          [self](HRESULT error, LPCWSTR) -> HRESULT {
      try {
        self->pending_creation_ = false;
        if (self->closing_) { self->finish_close(); return S_OK; }
        if (FAILED(error)) { self->fail(error_text("Install JavaScript bridge", error)); return S_OK; }
        self->ready_ = true; self->navigate(self->options_.url);
        auto callback = self->options_.on_ready; if (callback) callback();
      } catch (const std::exception& exception) { self->fail(exception.what()); }
      catch (...) { std::terminate(); }
      return S_OK;
    }).Get());
    if (FAILED(added)) { pending_creation_ = false; require(added, "AddScriptToExecuteOnDocumentCreated"); }
  }
  bool cancel_setup() {
    if (!closing_) return false;
    pending_creation_ = false; finish_close(); return true;
  }
};
} // namespace
std::shared_ptr<RuntimeBackend> make_runtime() { return std::make_shared<WinRuntime>(); }
std::shared_ptr<WebViewBackend> make_webview(std::shared_ptr<RuntimeBackend> runtime,
                                           NativeHost host, WebViewOptions options) {
  auto native = std::dynamic_pointer_cast<WinRuntime>(runtime);
  if (!native) throw std::invalid_argument("Invalid WebView2 runtime");
  return std::make_shared<WinWebView>(native, std::move(host), std::move(options));
}
} // namespace mote::detail
