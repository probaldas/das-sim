# DasSim library build hook (runs because library.json names it).
# Adds one small hook to M5GFX so DasSim can size the SDL window and draw the
# round bezel (M5GFX has no SDL size for the StopWatch yet). The edit is
# idempotent and only touches this project's .pio/libdeps copy of M5GFX.
import os
Import("env")
glob = DefaultEnvironment()

TAG = "/* DasSim */"

# (library, file inside <library>/src, text to find, replacement). Each edit is tagged so it
# is applied once. Keep this list short: every entry is a candidate for an
# upstream pull request to M5Stack.
EDITS = [
    # 1. Let DasSim pick the SDL window size and bezel for the board.
    ("M5GFX", "M5GFX.cpp",
     "  bool M5GFX::init_impl(bool use_reset, bool use_clear)\n  {\n    _detect_started = true;\n    // SDL",
     "  " + TAG + " extern \"C\" void dassim_configure_panel(void* panel, int board, int_fast16_t* w, int_fast16_t* h);\n"
     "  bool M5GFX::init_impl(bool use_reset, bool use_clear)\n  {\n    _detect_started = true;\n    // SDL"),
    ("M5GFX", "M5GFX.cpp",
     "#if defined (M5GFX_SHORTCUT_MOD)\n    p->setShortcutKeymod",
     "    " + TAG + " dassim_configure_panel(p, board, &w, &h);\n\n#if defined (M5GFX_SHORTCUT_MOD)\n    p->setShortcutKeymod"),
    # 2. Arduino String overloads (drawString(String), textWidth(String), ...).
    #    M5GFX only offers them when ARDUINO is defined; DasSim has String too.
    ("M5GFX", "lgfx/v1/LGFXBase.hpp",
     "  #if defined (ARDUINO)\n    inline int32_t textLength(const String& string",
     "  #if defined (ARDUINO) || defined (DASSIM_STRING) " + TAG + "\n    inline int32_t textLength(const String& string"),
    ("M5GFX", "lgfx/v1/LGFXBase.hpp",
     "#ifdef ARDUINO\n    void qrcode(const String &string",
     "#if defined (ARDUINO) || defined (DASSIM_STRING) " + TAG + "\n    void qrcode(const String &string"),
    # 3. M5.config().serial_baudrate, which Arduino firmware sets (DasSim's
    #    Serial is always open, so the value is simply accepted).
    ("M5Unified", "M5Unified.hpp",
     "    struct config_t\n    {\n#if defined ( ARDUINO )\n",
     "    struct config_t\n    {\n#if defined ( ARDUINO ) || defined (DASSIM) " + TAG + "\n"),
    # 4. A fake RTC chip on the Mac clock, so M5.Rtc works (isEnabled() true).
    ("M5Unified", "utility/RTC_Class.inl",
     "    if (instance == nullptr)\n    {\n      instance.reset(new PCF8563_Class(",
     "    " + TAG + " if (instance == nullptr) { extern RTC_Base* dassim_create_rtc(void); instance.reset(dassim_create_rtc()); }\n"
     "    if (instance == nullptr)\n    {\n      instance.reset(new PCF8563_Class("),
    # 4b. M5.begin() copies the RTC into the system clock, as on the watch
    #     (DasSim's time() is a pretend system clock, see src/clock.cpp).
    ("M5Unified", "utility/RTC_Class.inl",
     "  void RTC_Class::setSystemTimeFromRtc(struct timezone* tz)\n  {\n#if defined (M5UNIFIED_PC_BUILD)\n",
     "  void RTC_Class::setSystemTimeFromRtc(struct timezone* tz)\n  {\n#if defined (M5UNIFIED_PC_BUILD) && !defined (DASSIM) " + TAG + "\n"),
    ("M5Unified", "M5Unified.inl",
     "    if (cfg.internal_rtc && In_I2C.isEnabled())",
     "    if (cfg.internal_rtc && (In_I2C.isEnabled() || true " + TAG + "))"),
    # 6. Scripted touches (dassim --script) feed the SDL touch panel.
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "  uint_fast8_t Panel_sdl::getTouchRaw(touch_point_t* tp, uint_fast8_t count)\n  {\n",
     "  uint_fast8_t Panel_sdl::getTouchRaw(touch_point_t* tp, uint_fast8_t count)\n  {\n"
     "    " + TAG + " { extern bool dassim_touch_override(touch_point_t* tp); if (dassim_touch_override(tp)) return tp->size; }\n"),
    # 7. DasSim draws the window (StopWatch frame, button pills, sidebar) and
    #    tells the panel when to redraw. Returning false keeps M5GFX's drawing.
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "    if (_invalidated || (_display_counter != _texupdate_counter))\n",
     "    " + TAG + " extern bool dassim_window_dirty(void); extern bool dassim_render_window(SDL_Renderer*, SDL_Texture*);\n"
     "    if (dassim_window_dirty()) { _invalidated = true; }\n"
     "    if (_invalidated || (_display_counter != _texupdate_counter))\n"),
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "      render_texture(monitor.texture, monitor.frame_inner_x, monitor.frame_inner_y, _cfg.panel_width, _cfg.panel_height, angle);\n"
     "      render_texture(monitor.texture_frameimage, 0, 0, monitor.frame_width, monitor.frame_height, angle);\n"
     "      SDL_RenderPresent(monitor.renderer);\n      _display_counter",
     "      if (!dassim_render_window(monitor.renderer, monitor.texture)) { " + TAG + "\n"
     "      render_texture(monitor.texture, monitor.frame_inner_x, monitor.frame_inner_y, _cfg.panel_width, _cfg.panel_height, angle);\n"
     "      render_texture(monitor.texture_frameimage, 0, 0, monitor.frame_width, monitor.frame_height, angle);\n"
     "      }\n      SDL_RenderPresent(monitor.renderer);\n      _display_counter"),
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "        render_texture(monitor.texture, monitor.frame_inner_x, monitor.frame_inner_y, _cfg.panel_width, _cfg.panel_height, angle);\n"
     "        render_texture(monitor.texture_frameimage, 0, 0, monitor.frame_width, monitor.frame_height, angle);\n",
     "        if (!dassim_render_window(monitor.renderer, monitor.texture)) { " + TAG + "\n"
     "        render_texture(monitor.texture, monitor.frame_inner_x, monitor.frame_inner_y, _cfg.panel_width, _cfg.panel_height, angle);\n"
     "        render_texture(monitor.texture_frameimage, 0, 0, monitor.frame_width, monitor.frame_height, angle);\n"
     "        }\n"),
    # 8. QR codes. lgfx_qrcode.c is C, and before C23 its header makes `bool`
    #    an unsigned char, so getModule() hands C++ (where bool is 0 or 1) the
    #    raw masked bit: 0x80, 0x40, ... Clang's C++ then tests only bit 0, so
    #    7 of 8 dark modules come out light and the code can't be scanned.
    #    (GCC 15 defaults to C23, where bool is real, which hides it there.)
    ("M5GFX", "lgfx/utility/lgfx_qrcode.c",
     "    return qrcode->modules[offset >> 3] & (1 << (7 - (offset & 0x07)));\n",
     "    return (qrcode->modules[offset >> 3] & (1 << (7 - (offset & 0x07)))) != 0; " + TAG + "\n"),
    #    And tell DasSim what a QR code on screen says (the sidebar shows the link).
    ("M5GFX", "lgfx/utility/lgfx_qrcode.c",
     "    return lgfx_qrcode_initBytes(qrcode, modules, version, ecc, (uint8_t*)data, strlen(data));\n",
     "    " + TAG + " extern void dassim_qr_seen(const char*);\n"
     "    int8_t r = lgfx_qrcode_initBytes(qrcode, modules, version, ecc, (uint8_t*)data, strlen(data));\n"
     "    if (r == 0) dassim_qr_seen(data);\n"
     "    return r;\n"),
    # 9. Whole-screen pushes and fills mark a new frame on the panel, so DasSim
    #    can tell when a QR code has left the screen (see src/qr_link.cpp).
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "  void Panel_sdl::writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, uint32_t rawcolor)\n  {\n",
     "  void Panel_sdl::writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, uint32_t rawcolor)\n  {\n"
     "    " + TAG + " { extern void dassim_panel_write(int, int); dassim_panel_write(w, h); }\n"),
    ("M5GFX", "lgfx/v1/platforms/sdl/Panel_sdl.inl",
     "  void Panel_sdl::writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, pixelcopy_t* param, bool use_dma)\n  {\n",
     "  void Panel_sdl::writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, pixelcopy_t* param, bool use_dma)\n  {\n"
     "    " + TAG + " { extern void dassim_panel_write(int, int); dassim_panel_write(w, h); }\n"),
    # 10. ESP-IDF firmware that builds its own AMOLED device (Panel_AMOLED +
    #     Bus_SPI) gets DasSim's SDL stand-ins for both (include/idf/dassim).
    ("M5GFX", "lgfx/v1/panel/Panel_AMOLED.hpp",
     "#pragma once\n\n#if defined (ESP_PLATFORM)\n",
     "#pragma once\n\n#if defined (DASSIM_ESPIDF) && !defined (ESP_PLATFORM) " + TAG + "\n#include <dassim/Panel_AMOLED_sdl.hpp>\n#elif defined (ESP_PLATFORM)\n"),
    # 11. M5Unified's Mac build declares a few ESP-IDF types itself; take them
    #     from DasSim's shared header so they match DasSim's ESP-IDF headers.
    ("M5Unified", "utility/m5unified_common.h",
     "typedef enum {\n  ESP_LOG_NONE,",
     "#if defined (DASSIM) " + TAG + "\n#include <dassim/idf_shared_types.h>\n#else\ntypedef enum {\n  ESP_LOG_NONE,"),
    ("M5Unified", "utility/m5unified_common.h",
     "} i2s_port_t;\n\n#endif\n",
     "} i2s_port_t;\n#endif " + TAG + "\n\n#endif\n"),
    # 12. ESP-IDF firmware may carry its own copy of M5Unified's Button_Class
    #     (M5Stack's factory firmware does). Rename M5Unified's so both link.
    ("M5Unified", "utility/Button_Class.hpp",
     "#define __M5_BUTTON_CLASS_H__\n",
     "#define __M5_BUTTON_CLASS_H__\n#if defined (DASSIM_ESPIDF) " + TAG + "\n#define Button_Class dassim_M5Unified_Button_Class\n#endif\n"),
] + [
    # 5. Battery, charging and vibration come from DasSim's adjustable state.
    ("M5Unified", "utility/Power_Class.inl", sig + "\n  {\n",
     sig + "\n  {\n    " + TAG + " { extern int dassim_hw(int, int); " + body + " }\n")
    for sig, body in [
        ("  std::int32_t Power_Class::getBatteryLevel(void)", "return dassim_hw(0, 0);"),
        ("  int16_t Power_Class::getBatteryVoltage(void)", "return (int16_t)dassim_hw(1, 0);"),
        ("  bool Power_Class::isCharging(void)", "return dassim_hw(2, 0) != 0;"),
        ("  bool Power_Class::setVibration(uint8_t level)", "return dassim_hw(3, level) != 0;"),
    ]
]

# Older DasSim versions wrote some edits differently; rewrite them in place.
UPGRADES = [
    ("M5GFX", "lgfx/v1/LGFXBase.hpp", "#if defined (ARDUINO) || defined (DASSIM) " + TAG,
     "#if defined (ARDUINO) || defined (DASSIM_STRING) " + TAG),
]

def apply_edits(libs_root):
    for lib, rel, old, new in UPGRADES:
        path = os.path.join(libs_root, lib, "src", rel)
        if os.path.isfile(path):
            text = open(path, encoding="utf-8").read()
            if old in text:
                open(path, "w", encoding="utf-8").write(text.replace(old, new))
    for lib, rel, find, repl in EDITS:
        path = os.path.join(libs_root, lib, "src", rel)
        if not os.path.isfile(path):
            continue
        text = open(path, encoding="utf-8").read()
        if repl in text:
            continue
        if find not in text:
            print("DasSim: WARNING could not patch %s/%s (library changed?)" % (lib, rel))
            continue
        open(path, "w", encoding="utf-8").write(text.replace(find, repl, 1))
        print("DasSim: patched %s/src/%s" % (lib, rel))

# M5GFX and M5Unified probe for ESP-IDF with __has_include(<sdkconfig.h>),
# (<driver/i2c_master.h>) and the like. DasSim's ESP-IDF headers
# (include/idf) would make those probes succeed on the Mac and pull in
# ESP32-only code, so each probe for one of them becomes (0), exactly what
# it evaluated to on the Mac before DasSim had these headers.
import inspect, re
DASSIM_DIR = os.path.dirname(os.path.dirname(os.path.abspath(inspect.getframeinfo(inspect.currentframe()).filename)))

def idf_only_headers():
    root = os.path.join(DASSIM_DIR, "include", "idf")
    names = {"esp_err.h"}  # in include/, but new with the ESP-IDF layer
    for d, _, files in os.walk(root):
        for f in files:
            names.add(os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/"))
    names.add("soc/")  # ESP32 register headers: never on the Mac
    return names

def neutralise_probes(libs_root):
    names = idf_only_headers()
    probe = re.compile(r"__has_include\s*\(\s*<([^>]+)>\s*\)")
    def repl(m):
        h = m.group(1).strip()
        if h in names or h.startswith("soc/"):
            return "(0 " + TAG + ")"
        return m.group(0)
    for lib in ("M5GFX", "M5Unified"):
        src = os.path.join(libs_root, lib, "src")
        for d, _, files in os.walk(src):
            for f in files:
                if not f.endswith((".h", ".hpp", ".inl", ".c", ".cpp")):
                    continue
                path = os.path.join(d, f)
                text = open(path, encoding="utf-8", errors="surrogateescape").read()
                if "__has_include" not in text:
                    continue
                new = probe.sub(repl, text)
                if new != text:
                    open(path, "w", encoding="utf-8", errors="surrogateescape").write(new)
                    print("DasSim: neutralised ESP-IDF probes in %s" % os.path.relpath(path, libs_root))

libdeps = glob.subst("$PROJECT_LIBDEPS_DIR")
envname = glob.subst("$PIOENV")
for root in (os.path.join(libdeps, envname), glob.subst("$PROJECT_DIR/lib")):
    if os.path.isdir(root):
        apply_edits(root)
        neutralise_probes(root)
