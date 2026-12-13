#include <mote/window.hpp>
#include <mote/webview.hpp>
#include "demo_html.hpp"
#include <iostream>

namespace {
// Quote an arbitrary UTF-8 message as a JavaScript string literal.
std::string quote(const std::string& input) {
  const char* hex = "0123456789abcdef";
  std::string result = "\"";
  for (unsigned char ch : input) {
    if (ch == '"' || ch == '\\') { result += '\\'; result += static_cast<char>(ch); }
    else if (ch < 0x20) { result += "\\u00"; result += hex[ch >> 4]; result += hex[ch & 15]; }
    else result += static_cast<char>(ch);
  }
  return result + '"';
}
}
int main() {
  try {
    mote::Application app;
    mote::Window window(app, {"Mote — JavaScript / C++", {1000, 780}});
    mote::WebRuntime runtime;
    std::unique_ptr<mote::WebView> view;
    bool failed = false;
    bool closing = false;
    mote::WebViewOptions options;
    auto size = window.size(); options.bounds = {0, 0, size.width, size.height};
    options.on_ready = [&] { view->load_html(mote_demo_html); };
    options.on_message = [&](const std::string& message) {
      std::cout << "JavaScript: " << message << '\n';
      view->evaluate_js("window.onMoteMessage(" + quote("C++ received: " + message) + ");");
    };
    options.on_error = [&](const std::string& message) { std::cerr << message << '\n'; failed = true; };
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
