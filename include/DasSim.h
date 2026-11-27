// DasSim: public API for firmware that wants to know it's in the simulator.
// Firmware never has to include this; everything here is optional.
#pragma once
#include <stdint.h>
#include <string>

#ifndef DASSIM
#define DASSIM 1
#endif

namespace dassim {

// Fake hardware state, changed from the keyboard (see README) or by code.
struct State {
  int batteryLevel = 80;      // percent 0..100
  bool charging = false;
  bool usbPower = false;
  int brightness = 255;       // last value the firmware set
  bool displayAsleep = false;
  int vibration = 0;          // last value passed to Power.setVibration
  bool wifiConnected = true;  // sim treats the Mac's network as "joined"
  int rssi = -55;
};

State& state();

// Folder that holds this firmware's NVS (Preferences) and LittleFS files.
// Default: ~/Library/Application Support/DasSim/<app name>/
const std::string& dataDir();

// Save the current screen as a PNG (also bound to Cmd+S / F12).
bool saveScreenshot(const char* path = nullptr);

// --- used by DasSim itself ---
void parseArgs(int argc, char** argv);
void onFirmwareStart();
void onLoopPass();
bool quitRequested();
void requestQuit();

}  // namespace dassim
