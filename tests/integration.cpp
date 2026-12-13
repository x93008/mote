#include <mote/window.hpp>
#ifdef MOTE_TEST_WEBVIEW
#include <mote/webview.hpp>
#include "demo_html.hpp"
#endif
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>

namespace {
class Watchdog {
public:
  explicit Watchdog(mote::Application& app) : thread_([&, this] {
    std::unique_lock<std::mutex> lock(mutex_);
    if (!condition_.wait_for(lock, std::chrono::seconds(30), [&] { return finished_; })) app.quit(124);
  }) {}
  ~Watchdog() {
    { std::lock_guard<std::mutex> lock(mutex_); finished_ = true; }
    condition_.notify_one(); thread_.join();
  }
private:
  std::mutex mutex_;
  std::condition_variable condition_;
  bool finished_ = false;
  std::thread thread_;
};

int window_test() {
  mote::Application app;
  Watchdog timeout(app);
  mote::Window window(app, {"Mote lifecycle 微尘", {640, 480}});
  bool rejected = false;
  try { window.set_size({0, 100}); } catch (const std::invalid_argument&) { rejected = true; }
  bool posted = false;
  int closes = 0;
  window.set_event_handler([&](const mote::WindowEvent& event) {
    if (event.type == mote::WindowEventType::close_requested) { ++closes; app.quit(); }
  });
  std::thread worker([&] {
    app.post([&] {
      posted = true;
      window.set_title("Mote thread dispatch 微尘");
      window.set_size({700, 500}); window.set_position(30, 40);
      window.minimize(); window.restore(); window.maximize(); window.restore();
      window.hide(); window.show();
      window.request_close();
    });
  });
  worker.join();
  const int code = app.run();
  if (code || !rejected || !posted || closes != 1) {
    std::cerr << "Window lifecycle failed: " << code << ',' << rejected << ',' << posted << ',' << closes << '\n';
    return 1;
  }
  std::cout << "window_lifecycle: PASS (controls, validation, worker dispatch, close)\n";
  return 0;
}

int queue_test() {
  std::weak_ptr<int> resource;
  bool called = false;
  {
    mote::Application app;
    auto captured = std::make_shared<int>(42); resource = captured;
    app.post([captured, &called] { called = true; });
    captured.reset();
    app.quit();
    if (app.run() || called || !resource.expired()) return 1;
    bool rejected = false;
    try { app.post([] {}); } catch (const std::logic_error&) { rejected = true; }
    if (!rejected) return 1;
  }
  // An old queued quit must not stop a subsequent Application instance.
  mote::Application second;
  Watchdog timeout(second);
  second.post([&] { called = true; second.quit(7); });
  if (second.run() != 7 || !called) return 1;
  std::cout << "application_queue_lifetime: PASS (cancel, release, restart)\n";
  return 0;
}

int owner_release_test() {
  auto app = std::make_unique<mote::Application>();
  app->post([&] { app.reset(); });
  const int result = app->run();
  if (result || app) return 1;
  std::cout << "application_owner_release: PASS (running owner destruction stops loop)\n";
  return 0;
}

#ifdef MOTE_TEST_WEBVIEW
int webview_test(const std::string& mode) {
  mote::Application app;
  Watchdog timeout(app);
  auto window = std::make_unique<mote::Window>(app, mote::WindowOptions{"Mote integration", {640, 480}});
  mote::WebRuntime runtime;
  std::unique_ptr<mote::WebView> view;
  bool failed = false, initialized = false, rendered = false, evaluated = false, binary_message = false;
  bool demo_sent = false, demo_replied = false;
  bool malformed_rejected = false;
  int closed = 0;
  mote::WebViewOptions options;
  options.bounds = {0, 0, 640, 480};
  options.on_error = [&](const std::string& message) {
    if (mode == "malformed-message" && message == "Invalid JavaScript bridge message encoding") {
      malformed_rejected = true; view->close(); return;
    }
    std::cerr << "WebView error: " << message << '\n'; failed = true;
    if (view) view->close(); else app.quit(1);
  };
  options.on_closed = [&] {
    ++closed;
    if (runtime.has_live_views()) failed = true;
    app.quit(failed ? 1 : 0);
  };
  options.on_ready = [&] {
    initialized = true;
    if (mode == "close-ready") { view->close(); view->close(); view.reset(); return; }
    if (mode == "host-lifetime") window.reset();
    view->set_bounds({0, 0, 600, 400});
    if (mode == "malformed-message") {
      view->load_html("<script>window.chrome.webview.postMessage('%');</script>");
      return;
    }
    if (mode == "demo") {
      view->load_html(std::string(mote_demo_html) +
          "<script>requestAnimationFrame(function(){document.getElementById('sendButton').click();});</script>");
      return;
    }
    view->load_html(R"html(<!doctype html><meta charset="utf-8"><title>Mote test</title>
<div id="content" style="width:120px;height:40px;background:green">Mote</div>
<script>requestAnimationFrame(function(){
  var r=document.getElementById('content').getBoundingClientRect();
  window.mote.postMessage(r.width===120 && r.height===40 ? 'rendered 微尘' : 'bad-layout');
});</script>)html");
  };
  options.on_message = [&](const std::string& message) {
    if (mode == "demo") {
      if (message == "{\"type\":\"greeting\",\"message\":\"Hello from JavaScript\"}") {
        demo_sent = true;
        view->evaluate_js("window.onMoteMessage('Native response verified');"
            "window.mote.postMessage('demo:'+document.getElementById('response').textContent);");
      } else {
        demo_replied = message == "demo:Native response verified";
        failed = !demo_replied; view->close();
      }
      return;
    }
    if (message == "rendered 微尘") {
      rendered = true;
      view->evaluate_js("window.mote.postMessage('eval:'+document.getElementById('content').textContent)");
    } else if (message == "eval:Mote") {
      evaluated = true;
      view->evaluate_js("window.mote.postMessage('nul:a\\u0000b')");
    } else if (message == std::string("nul:a\0b", 7)) {
      binary_message = true; view->close(); view->close();
    } else {
      std::cerr << "Unexpected bridge message: " << message << '\n'; failed = true; view->close();
    }
  };
  view = std::make_unique<mote::WebView>(runtime, window->native_host(), std::move(options));
  if (mode == "close-pending") {
    bool rejected = false;
    try { view->navigate("about:blank"); } catch (const std::logic_error&) { rejected = true; }
    if (!rejected) failed = true;
    view->close(); view->close(); view.reset();
  }
  const int code = app.run();
  if (code || failed || closed != 1 || runtime.has_live_views()) {
    std::cerr << "Lifecycle failed: code=" << code << " closed=" << closed << '\n'; return 1;
  }
  if (mode == "close-pending" && initialized) return 1;
  if (mode != "close-pending" && !initialized) return 1;
  if ((mode == "bridge" || mode == "host-lifetime") && (!rendered || !evaluated || !binary_message)) return 1;
  if (mode == "demo" && (!demo_sent || !demo_replied)) return 1;
  if (mode == "malformed-message" && !malformed_rejected) return 1;
  std::cout << mode << ": PASS (ready=" << initialized << ", layout=" << rendered
            << ", evaluated=" << evaluated << ", nul_message=" << binary_message << ", closed=" << closed << ")\n";
  return 0;
}
#endif
} // namespace

int main(int argc, char** argv) {
  try {
    const std::string mode = argc > 1 ? argv[1] : "window";
    if (mode == "window") return window_test();
    if (mode == "queue-lifetime") return queue_test();
    if (mode == "owner-release") return owner_release_test();
#ifdef MOTE_TEST_WEBVIEW
    return webview_test(mode);
#else
    return 2;
#endif
  } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
