#include <mote/window.hpp>
#include <exception>
#include <iostream>
#include <string>
#include <cstdlib>

namespace frameless_tray {
bool install(mote::NativeHandle, mote::Window&, mote::Application&);
bool available();
void schedule_smoke(mote::Window&, mote::Application&);
void uninstall();
struct Cleanup { ~Cleanup() { uninstall(); } };
}

int main(int argc, char** argv) {
  try {
    mote::Application app;
    mote::WindowOptions options;
    options.title = "Mote · Quietly here";
    options.size = {560, 360};
    options.resizable = false;
    options.decorated = false;
    options.draggable = true;
    options.visible = false;
    mote::Window window(app, options);
    frameless_tray::Cleanup cleanup;
    const bool installed = frameless_tray::install(window.native_host().handle, window, app);
    window.set_event_handler([&](const mote::WindowEvent& event) {
      if (event.type == mote::WindowEventType::close_requested) {
        if (frameless_tray::available()) window.hide(); else app.quit();
      }
    });
    window.show();
    if (!installed) {
#if defined(__linux__)
      std::cerr << "Mote tray example: no legacy XEmbed system tray was found. "
                   "Xvfb and some GNOME sessions have no tray. Press Escape to quit.\n";
#else
      std::cerr << "Mote tray example: could not create the native tray item. Press Escape to quit.\n";
#endif
    }
    const bool smoke = std::getenv("MOTE_TRAY_SMOKE_TEST") != nullptr ||
                       (argc > 1 && std::string(argv[1]) == "--smoke-test");
    if (smoke) frameless_tray::schedule_smoke(window, app);
    const int result = app.run();
    return result;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
