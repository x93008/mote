#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include "detail/webview_backend.hpp"
#include <utility>

namespace mote::detail { class CocoaWebView; }
@interface MoteScriptHandler : NSObject <WKScriptMessageHandler, WKNavigationDelegate> {
@public
  std::weak_ptr<mote::detail::CocoaWebView> state;
}
@end

namespace mote::detail {
namespace {
void check_main() {
  if (![NSThread isMainThread]) throw std::logic_error("WebKit requires the process main thread");
}
NSString* text(const std::string& value) {
  NSString* result = [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
  if (!result) throw std::invalid_argument("Invalid UTF-8 string");
  return result;
}
class CocoaRuntime final : public RuntimeBackend {
public:
  unsigned live = 0;
  CocoaRuntime() { check_main(); }
  bool has_live_views() const override { check_main(); return live != 0; }
};
} // namespace

class CocoaWebView final : public WebViewBackend, public std::enable_shared_from_this<CocoaWebView> {
public:
  CocoaWebView(std::shared_ptr<CocoaRuntime> runtime, NativeHost host, WebViewOptions options)
      : runtime_(std::move(runtime)), host_(std::move(host)), options_(std::move(options)) {
    check_main(); auto* native = std::get_if<CocoaHandle>(&host_.handle);
    if (!native || !native->ns_view) throw std::invalid_argument("WKWebView requires an NSView host");
    ++runtime_->live;
  }
  void start() override {
    auto self = shared_from_this();
    dispatch_async(dispatch_get_main_queue(), ^{
      @autoreleasepool {
        try { self->initialize(); } catch (const std::exception& error) { self->fail(error.what()); }
        catch (...) { std::terminate(); }
      }
    });
  }
  bool ready() const override { check_main(); return ready_ && !closed_; }
  void navigate(const std::string& url) override {
    require_ready(); NSURL* target = [NSURL URLWithString:text(url)];
    if (!target) throw std::invalid_argument("Invalid URL");
    [view_ loadRequest:[NSURLRequest requestWithURL:target]];
  }
  void load_html(const std::string& html) override {
    require_ready(); [view_ loadHTMLString:text(html) baseURL:[NSURL URLWithString:@"about:blank"]];
  }
  void evaluate_js(const std::string& script) override {
    require_ready(); std::weak_ptr<CocoaWebView> weak = shared_from_this();
    [view_ evaluateJavaScript:text(script) completionHandler:^(id value, NSError* error) {
      (void)value;
      if (error) if (auto self = weak.lock()) if (!self->closed_) self->report(error.localizedDescription.UTF8String);
    }];
  }
  void set_bounds(Rect bounds) override {
    check_main(); if (closed_) throw std::logic_error("WebView is closed");
    options_.bounds = bounds;
    if (view_) {
      NSView* parent = (__bridge NSView*)std::get<CocoaHandle>(host_.handle).ns_view;
      const auto y = parent.flipped ? bounds.y : parent.bounds.size.height - bounds.y - bounds.height;
      view_.frame = NSMakeRect(bounds.x, y, bounds.width, bounds.height);
    }
  }
  void close() override {
    check_main(); if (closed_) return;
    auto keep = shared_from_this(); closed_ = true; ready_ = false;
    if (view_) {
      view_.navigationDelegate = nil;
      [view_.configuration.userContentController removeScriptMessageHandlerForName:@"mote"];
      [view_ stopLoading]; [view_ removeFromSuperview]; view_ = nil;
    }
    if (handler_) { handler_->state.reset(); handler_ = nil; }
    host_.keep_alive.reset(); --runtime_->live;
    auto callback = std::move(options_.on_closed);
    options_.on_ready = {}; options_.on_message = {}; options_.on_error = {};
    if (callback) callback();
  }
  void message(NSString* value) noexcept {
    try {
      auto keep = shared_from_this(); if (closed_) return;
      auto callback = options_.on_message;
      NSData* bytes = [value dataUsingEncoding:NSUTF8StringEncoding];
      if (callback) callback(bytes.length ? std::string(static_cast<const char*>(bytes.bytes), bytes.length) : std::string{});
    } catch (...) { std::terminate(); }
  }
  void report(const std::string& value) noexcept {
    try { auto keep = shared_from_this(); auto callback = options_.on_error; if (callback) callback(value); }
    catch (...) { std::terminate(); }
  }
private:
  std::shared_ptr<CocoaRuntime> runtime_;
  NativeHost host_;
  WebViewOptions options_;
  WKWebView* __strong view_ = nil;
  MoteScriptHandler* __strong handler_ = nil;
  bool ready_ = false;
  bool closed_ = false;
  void require_ready() const { if (!ready()) throw std::logic_error("WebView is not ready"); }
  void fail(const std::string& error) noexcept {
    report(error); try { close(); } catch (...) { std::terminate(); }
  }
  void initialize() {
    if (closed_) return;
    handler_ = [MoteScriptHandler new]; handler_->state = shared_from_this();
    WKWebViewConfiguration* config = [WKWebViewConfiguration new];
    WKUserContentController* content = [WKUserContentController new];
    [content addScriptMessageHandler:handler_ name:@"mote"];
    NSString* bridge = @"window.mote={postMessage:function(s){window.webkit.messageHandlers.mote.postMessage(String(s));}};";
    [content addUserScript:[[WKUserScript alloc] initWithSource:bridge
        injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
    config.userContentController = content;
    view_ = [[WKWebView alloc] initWithFrame:NSZeroRect configuration:config];
    if (!view_) { fail("Cannot create WKWebView"); return; }
    view_.navigationDelegate = handler_;
    NSView* parent = (__bridge NSView*)std::get<CocoaHandle>(host_.handle).ns_view;
    [parent addSubview:view_]; set_bounds(options_.bounds);
    parent = nil;
    ready_ = true; navigate(options_.url);
    auto callback = options_.on_ready; if (callback) callback();
  }
};
std::shared_ptr<RuntimeBackend> make_runtime() { return std::make_shared<CocoaRuntime>(); }
std::shared_ptr<WebViewBackend> make_webview(std::shared_ptr<RuntimeBackend> runtime,
                                           NativeHost host, WebViewOptions options) {
  auto native = std::dynamic_pointer_cast<CocoaRuntime>(runtime);
  if (!native) throw std::invalid_argument("Invalid WebKit runtime");
  return std::make_shared<CocoaWebView>(native, std::move(host), std::move(options));
}
} // namespace mote::detail

@implementation MoteScriptHandler
- (void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)message {
  (void)controller;
  if (![message.name isEqualToString:@"mote"] || ![message.body isKindOfClass:[NSString class]]) return;
  if (auto keep = state.lock()) keep->message((NSString*)message.body);
}
- (void)webView:(WKWebView*)view didFailProvisionalNavigation:(WKNavigation*)navigation withError:(NSError*)error {
  (void)view; (void)navigation;
  if (error.code != NSURLErrorCancelled) if (auto keep = state.lock()) keep->report(error.localizedDescription.UTF8String);
}
- (void)webView:(WKWebView*)view didFailNavigation:(WKNavigation*)navigation withError:(NSError*)error {
  [self webView:view didFailProvisionalNavigation:navigation withError:error];
}
@end
