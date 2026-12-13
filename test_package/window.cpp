#include <mote/window.hpp>
#include <iostream>
int main(int argc, char**) {
  // No graphical initialization in the package-consumption smoke test.
  // The optional path keeps native symbols in the link graph.
  if (argc > 1) { mote::Application app; mote::Window window(app); app.quit(); return app.run(); }
  std::cout << "mote::window consumer linked\n";
}
