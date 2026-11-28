# DasSim project setup (think: an Xcode "Run Script" phase that runs first).
#
# Add to the firmware's sim environment:
#   extra_scripts = pre:<path to DasSim>/scripts/dassim_project.py
# It
#  1. points the firmware and every library at Homebrew's SDL2 (+ libcurl),
#  2. adds DasSim's Arduino/ESP headers and a prefix header (<Arduino.h>),
#  3. picks the StopWatch board for M5GFX/M5Unified unless the project chose one.
import inspect, os, subprocess
Import("env")
glob = env

def brew_prefix():
    p = os.environ.get("HOMEBREW_PREFIX")
    if p: return p
    try:
        return subprocess.check_output(["brew", "--prefix"], text=True).strip()
    except Exception:
        return "/opt/homebrew" if os.path.isdir("/opt/homebrew") else "/usr/local"

prefix = brew_prefix()
for e in (glob, env):
    e.Append(CPPPATH=[os.path.join(prefix, "include"), os.path.join(prefix, "include", "SDL2")])
glob.Append(LIBPATH=[os.path.join(prefix, "lib")], LIBS=["SDL2", "curl"])
# The window chrome is drawn with Core Graphics / Core Text (macOS).
glob.Append(LINKFLAGS=["-framework", "CoreFoundation", "-framework", "CoreGraphics",
                       "-framework", "CoreText", "-framework", "ImageIO"])

# Prefix header (like an Xcode .pch): on the watch, <M5Unified.h> pulls in
# <Arduino.h>, and firmware relies on that. Give every C++ file the same.
DASSIM_DIR = os.path.dirname(os.path.dirname(os.path.abspath(inspect.getframeinfo(inspect.currentframe()).filename)))
glob.Append(CPPPATH=[os.path.join(DASSIM_DIR, "include")])
glob.Append(CXXFLAGS=["-include", "Arduino.h"])

glob.Append(CPPDEFINES=["DASSIM",
    # ArduinoJson only accepts String/Stream/Print when it sees ARDUINO; say so.
    ("ARDUINOJSON_ENABLE_ARDUINO_STRING", 1), ("ARDUINOJSON_ENABLE_ARDUINO_STREAM", 1),
    ("ARDUINOJSON_ENABLE_ARDUINO_PRINT", 1), ("ARDUINOJSON_ENABLE_PROGMEM", 0)])

defines = [d if isinstance(d, str) else d[0] for d in glob.get("CPPDEFINES", [])]
if "M5GFX_BOARD" not in defines:
    glob.Append(CPPDEFINES=[("M5GFX_BOARD", "board_M5StopWatch")])

