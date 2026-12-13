#include <mote/window.hpp>
#include <chrono>
#include <iostream>
#include <thread>

int main() {
  try {
    mote::Application app;
    mote::Window window(app, {"Mote — Window controls", {800, 520}});
    window.set_event_handler([&](const mote::WindowEvent& event) {
      if (event.type == mote::WindowEventType::close_requested) app.quit();
      if (event.type == mote::WindowEventType::resized)
        std::cout << "Client size: " << event.size.width << 'x' << event.size.height << '\n';
    });
    // Demonstrate posting work from another thread without touching native UI.
    std::thread worker([&] {
      app.post([&] { window.set_title("Mote — Updated from Application::post"); });
    });
    worker.join();
    window.set_size({900, 600});
    window.set_position(100, 100);
    return app.run();
  } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
