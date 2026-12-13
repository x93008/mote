#include <mote/webview.hpp>
#include <iostream>
int main(int argc, char**) {
  if (argc > 1) { mote::WebRuntime runtime; return runtime.has_live_views() ? 1 : 0; }
  std::cout << "mote::webview consumer linked independently\n";
}
