# DasSim library build hook (runs because library.json names it).
# Adds one small hook to M5GFX so DasSim can size the SDL window and draw the
# round bezel (M5GFX has no SDL size for the StopWatch yet). The edit is
# idempotent and only touches this project's .pio/libdeps copy of M5GFX.
import os
Import("env")
glob = DefaultEnvironment()

TAG = "/* DasSim */"

# (file inside M5GFX/src, text to find, replacement). Each edit is tagged so it
# is applied once. Keep this list short: every entry is a candidate for an
# upstream pull request to M5GFX.
EDITS = [
    # 1. Let DasSim pick the SDL window size and bezel for the board.
    ("M5GFX.cpp",
     "  bool M5GFX::init_impl(bool use_reset, bool use_clear)\n  {\n    _detect_started = true;\n    // SDL",
     "  " + TAG + " extern \"C\" void dassim_configure_panel(void* panel, int board, int_fast16_t* w, int_fast16_t* h);\n"
     "  bool M5GFX::init_impl(bool use_reset, bool use_clear)\n  {\n    _detect_started = true;\n    // SDL"),
    ("M5GFX.cpp",
     "#if defined (M5GFX_SHORTCUT_MOD)\n    p->setShortcutKeymod",
     "    " + TAG + " dassim_configure_panel(p, board, &w, &h);\n\n#if defined (M5GFX_SHORTCUT_MOD)\n    p->setShortcutKeymod"),
    # 2. Arduino String overloads (drawString(String), textWidth(String), ...).
    #    M5GFX only offers them when ARDUINO is defined; DasSim has String too.
    ("lgfx/v1/LGFXBase.hpp",
     "  #if defined (ARDUINO)\n    inline int32_t textLength(const String& string",
     "  #if defined (ARDUINO) || defined (DASSIM) " + TAG + "\n    inline int32_t textLength(const String& string"),
    ("lgfx/v1/LGFXBase.hpp",
     "#ifdef ARDUINO\n    void qrcode(const String &string",
     "#if defined (ARDUINO) || defined (DASSIM) " + TAG + "\n    void qrcode(const String &string"),
]

def apply_edits(src_root):
    for rel, find, repl in EDITS:
        path = os.path.join(src_root, rel)
        text = open(path, encoding="utf-8").read()
        if repl in text:
            continue
        if find not in text:
            print("DasSim: WARNING could not patch %s (M5GFX changed?)" % rel)
            continue
        open(path, "w", encoding="utf-8").write(text.replace(find, repl, 1))
        print("DasSim: patched M5GFX/src/" + rel)

libdeps = glob.subst("$PROJECT_LIBDEPS_DIR")
envname = glob.subst("$PIOENV")
for root in (os.path.join(libdeps, envname), glob.subst("$PROJECT_DIR/lib")):
    src_root = os.path.join(root, "M5GFX", "src")
    if os.path.isdir(src_root):
        apply_edits(src_root)
