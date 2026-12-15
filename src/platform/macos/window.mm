#import <Cocoa/Cocoa.h>
#include "detail/window_backend.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace mote::detail { class CocoaWindow; }
@interface MoteWindowDelegate : NSObject <NSWindowDelegate> {
@public
  std::weak_ptr<mote::detail::CocoaWindow> state;
}
@end

@interface MoteNativeWindow : NSWindow
@end
@implementation MoteNativeWindow
- (BOOL)canBecomeKeyWindow { return YES; }
@end

@interface MoteContentView : NSView
@property(nonatomic) BOOL draggable;
@end
@implementation MoteContentView
- (BOOL)mouseDownCanMoveWindow { return self.draggable; }
- (void)mouseDown:(NSEvent*)event {
  if (self.draggable) [self.window performWindowDragWithEvent:event];
  else [super mouseDown:event];
}
@end

namespace mote::detail {
namespace {
std::atomic<bool> application_exists{false};
void check_main() {
  if (![NSThread isMainThread]) throw std::logic_error("AppKit requires the process main thread");
}
NSString* text(const std::string& value) {
  NSString* result = [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
  if (!result) throw std::invalid_argument("Invalid UTF-8 string");
  return result;
}
void wake() {
  NSEvent* event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
      location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil
      subtype:0 data1:0 data2:0];
  [NSApp postEvent:event atStart:NO];
}
class CocoaApplication final : public ApplicationBackend, public std::enable_shared_from_this<CocoaApplication> {
public:
  CocoaApplication() {
    check_main();
    if (application_exists.exchange(true)) throw std::logic_error("Only one Application may exist");
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
  }
  ~CocoaApplication() override { application_exists = false; }
  int run() override {
    check_main();
    if (ran_) throw std::logic_error("Application::run may only be called once");
    ran_ = true;
    if (!quitting_) {
      @autoreleasepool {
        [NSApp finishLaunching];
        if (@available(macOS 14.0, *)) [NSApp activate];
        else {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
          [NSApp activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
        }
        running_ = true;
        [NSApp run];
        running_ = false;
      }
    }
    shutdown(); return code_;
  }
  void post(std::function<void()> task) override {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!accepting_) throw std::logic_error("Application is no longer accepting work");
      tasks_.push_back(std::move(task));
      if (!scheduled_) { scheduled_ = true; schedule_drain(); }
    }
    wake();
  }
  void shutdown() override {
    quitting_ = true;
    if (running_) { [NSApp stop:nil]; wake(); }
    std::deque<std::function<void()>> discarded;
    { std::lock_guard<std::mutex> lock(mutex_); accepting_ = false; tasks_.swap(discarded); }
  }
  void quit(int code) override {
    code_ = code; quitting_ = true;
    std::weak_ptr<CocoaApplication> weak = shared_from_this();
    dispatch_async(dispatch_get_main_queue(), ^{
      if (auto self = weak.lock()) if (self->running_) { [NSApp stop:nil]; wake(); }
    });
    wake();
  }
private:
  bool ran_ = false;
  bool running_ = false;
  std::atomic<bool> quitting_{false};
  std::atomic<int> code_{0};
  std::mutex mutex_;
  std::deque<std::function<void()>> tasks_;
  bool accepting_ = true;
  bool scheduled_ = false;
  void schedule_drain() {
    std::weak_ptr<CocoaApplication> weak = shared_from_this();
    dispatch_async(dispatch_get_main_queue(), ^{
      @autoreleasepool {
        try { if (auto self = weak.lock()) self->drain(); } catch (...) { std::terminate(); }
      }
    });
  }
  void drain() {
    for (unsigned i = 0; i < 64; ++i) {
      std::function<void()> task;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!accepting_ || tasks_.empty()) { scheduled_ = false; return; }
        task = std::move(tasks_.front()); tasks_.pop_front();
      }
      task();
    }
    schedule_drain();
  }
};
} // namespace

class CocoaWindow final : public WindowBackend, public std::enable_shared_from_this<CocoaWindow> {
public:
  CocoaWindow(std::shared_ptr<CocoaApplication> app, const WindowOptions& options) : app_(std::move(app)) {
    check_main();
    NSWindowStyleMask style = options.decorated
        ? NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        : NSWindowStyleMaskBorderless;
    if (options.resizable) style |= NSWindowStyleMaskResizable;
    window_ = [[MoteNativeWindow alloc] initWithContentRect:NSMakeRect(0, 0, options.size.width, options.size.height)
        styleMask:style backing:NSBackingStoreBuffered defer:NO];
    if (!window_) throw std::runtime_error("Cannot create NSWindow");
    window_.releasedWhenClosed = NO;
    window_.title = text(options.title);
    if (options.draggable) {
      MoteContentView* content = [[MoteContentView alloc] initWithFrame:NSMakeRect(0, 0, options.size.width, options.size.height)];
      content.draggable = YES;
      content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
      window_.contentView = content;
    }
    window_.movableByWindowBackground = options.draggable;
    [window_ center];
    if (options.visible) [window_ makeKeyAndOrderFront:nil];
  }
  void connect() {
    delegate_ = [MoteWindowDelegate new];
    delegate_->state = shared_from_this();
    window_.delegate = delegate_;
  }
  ~CocoaWindow() override {
    window_.delegate = nil; delegate_->state.reset(); delegate_ = nil;
    [window_ close]; window_ = nil;
  }
  void show() override { check_main(); [window_ makeKeyAndOrderFront:nil]; }
  void hide() override { check_main(); [window_ orderOut:nil]; }
  void set_title(const std::string& value) override { check_main(); window_.title = text(value); }
  void set_size(Size value) override { check_main(); [window_ setContentSize:NSMakeSize(value.width, value.height)]; }
  Size size() const override {
    check_main(); const auto bounds = window_.contentView.bounds;
    return {static_cast<int>(bounds.size.width), static_cast<int>(bounds.size.height)};
  }
  void set_position(int x, int y) override { check_main(); [window_ setFrameOrigin:NSMakePoint(x, y)]; }
  void minimize() override { check_main(); [window_ miniaturize:nil]; }
  void maximize() override { check_main(); if (!window_.zoomed) [window_ zoom:nil]; }
  void restore() override {
    check_main(); if (window_.miniaturized) [window_ deminiaturize:nil];
    if (window_.zoomed) [window_ zoom:nil];
  }
  void request_close() override { check_main(); emit(WindowEventType::close_requested); }
  void set_event_handler(std::function<void(const WindowEvent&)> callback) override {
    check_main(); handler_ = std::move(callback);
  }
  NativeHandle native_handle() const override { check_main(); return CocoaHandle{(__bridge void*)window_.contentView}; }
  void emit(WindowEventType type) {
    auto keep = shared_from_this(); auto callback = handler_;
    if (callback) callback({type, size()});
    else if (type == WindowEventType::close_requested) app_->quit(0);
  }
private:
  std::shared_ptr<CocoaApplication> app_;
  NSWindow* __strong window_ = nil;
  MoteWindowDelegate* __strong delegate_ = nil;
  std::function<void(const WindowEvent&)> handler_;
};
std::shared_ptr<ApplicationBackend> make_application() { return std::make_shared<CocoaApplication>(); }
std::shared_ptr<WindowBackend> make_window(std::shared_ptr<ApplicationBackend> app, const WindowOptions& options) {
  auto native = std::dynamic_pointer_cast<CocoaApplication>(app);
  if (!native) throw std::invalid_argument("Invalid AppKit application");
  auto window = std::make_shared<CocoaWindow>(native, options);
  window->connect(); return window;
}
} // namespace mote::detail

@implementation MoteWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender {
  (void)sender;
  try { if (auto keep = state.lock()) keep->request_close(); } catch (...) { std::terminate(); }
  return NO;
}
- (void)windowDidResize:(NSNotification*)notification {
  (void)notification;
  try { if (auto keep = state.lock()) keep->emit(mote::WindowEventType::resized); } catch (...) { std::terminate(); }
}
- (void)windowDidBecomeKey:(NSNotification*)notification {
  (void)notification;
  try { if (auto keep = state.lock()) keep->emit(mote::WindowEventType::focus_gained); } catch (...) { std::terminate(); }
}
- (void)windowDidResignKey:(NSNotification*)notification {
  (void)notification;
  try { if (auto keep = state.lock()) keep->emit(mote::WindowEventType::focus_lost); } catch (...) { std::terminate(); }
}
@end
