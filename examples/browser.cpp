#include <mote/window.hpp>
#include <mote/webview.hpp>
#include <iostream>

int main(int argc, char** argv) {
  try {
    mote::Application app;
    mote::Window window(app, {"Mote — Browser", {1000, 700}});
    mote::WebRuntime runtime;
    std::unique_ptr<mote::WebView> view;
    bool failed = false;
    bool closing = false;
    mote::WebViewOptions options;
    const auto size = window.size();
    options.bounds = {0, 0, size.width, size.height};
    options.url = argc > 1 ? argv[1] : "https://example.com";
    options.on_error = [&](const std::string& message) {
      std::cerr << message << '\n'; failed = true;
    };
    options.on_closed = [&] { closing = true; app.quit(failed ? 1 : 0); };
    view = std::make_unique<mote::WebView>(runtime, window.native_host(), std::move(options));
    window.set_event_handler([&](const mote::WindowEvent& event) {
      if (event.type == mote::WindowEventType::close_requested) view->close();
      else if (!closing && event.type == mote::WindowEventType::resized && event.size.width > 0 && event.size.height > 0)
        view->set_bounds({0, 0, event.size.width, event.size.height});
    });
    return app.run();
  } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
