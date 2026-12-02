// Entry point for ESP-IDF firmware (DasSim). DasSim's main() runs setup()
// and loop(), like the Arduino core. ESP-IDF firmware has neither; it has
// app_main(), which usually never returns. This file only gets linked when
// the firmware doesn't define setup() itself (it is its own archive member).
#include <chrono>
#include <cstdio>
#include <thread>
#include <unistd.h>
#include "DasSim.h"

extern "C" void app_main(void);

void setup(void) {
  // DasSim's per-loop work (scripts, timed screenshots, --exit-at) normally
  // runs between loop() calls. app_main() never comes back, so give that
  // work its own thread.
  std::thread([] {
    while (!dassim::quitRequested()) {
      dassim::onLoopPass();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // DasSim waits for the firmware thread to finish before it exits, but
    // app_main() never returns. Give the window a moment to close, then end
    // the program the way pulling the power would.
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    std::fflush(nullptr);
    _exit(0);
  }).detach();
  app_main();
}
void loop(void) {}
