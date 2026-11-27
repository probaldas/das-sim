// DasSim entry point.
//
// On the watch, the Arduino core owns main(): it starts FreeRTOS and runs
// setup() once and loop() forever on the "loopTask". On the Mac we own main().
// SDL insists on drawing from the process's main thread (like AppKit wanting
// the main thread), so the firmware's setup()/loop() run on a second thread
// while the main thread pumps window events and presents frames.
#include <M5GFX.h>
#include "DasSim.h"

void setup(void);
void loop(void);

static int firmware_thread(bool* running) {
  dassim::onFirmwareStart();
  setup();
  while (*running && !dassim::quitRequested()) {
    loop();
    dassim::onLoopPass();
  }
  return 0;
}

namespace dassim { void rememberArgs(int argc, char** argv); }

int main(int argc, char** argv) {
  dassim::rememberArgs(argc, argv);
  dassim::parseArgs(argc, argv);
  // 2nd argument: step-execution interval for debugger breakpoints (ms).
  return lgfx::Panel_sdl::main(firmware_thread, 128);
}
