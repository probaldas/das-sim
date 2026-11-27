# DasSim build hook (think: an Xcode "Run Script" build phase).
#
# PlatformIO runs this when a project lists DasSim in lib_deps. It
#  1. points every library at Homebrew's SDL2 (headers + link),
#  2. picks the StopWatch board for M5GFX/M5Unified unless the project chose one,
#  3. adds one small hook to M5GFX so DasSim can size the SDL window and draw
#     the round bezel (M5GFX has no SDL size for the StopWatch yet).
import os, subprocess
Import("env")
glob = DefaultEnvironment()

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

defines = [d if isinstance(d, str) else d[0] for d in glob.get("CPPDEFINES", [])]
if "M5GFX_BOARD" not in defines:
    glob.Append(CPPDEFINES=[("M5GFX_BOARD", "board_M5StopWatch")])

HOOK_TAG = "/* DasSim hook */"

def patch_m5gfx(path):
    src = open(path, encoding="utf-8").read()
    if HOOK_TAG in src:
        return
    decl_anchor = "  bool M5GFX::init_impl(bool use_reset, bool use_clear)\n  {\n    _detect_started = true;\n    // SDL"
    call_anchor = "#if defined (M5GFX_SHORTCUT_MOD)\n    p->setShortcutKeymod"
    if decl_anchor not in src or call_anchor not in src:
        print("DasSim: WARNING could not patch %s (M5GFX changed?)" % path)
        return
    src = src.replace(decl_anchor,
        "  " + HOOK_TAG + " extern \"C\" void dassim_configure_panel(void* panel, int board, int_fast16_t* w, int_fast16_t* h);\n" + decl_anchor, 1)
    src = src.replace(call_anchor,
        "    " + HOOK_TAG + " dassim_configure_panel(p, board, &w, &h);\n\n" + call_anchor, 1)
    open(path, "w", encoding="utf-8").write(src)
    print("DasSim: patched " + path)

libdeps = glob.subst("$PROJECT_LIBDEPS_DIR")
envname = glob.subst("$PIOENV")
for root in (os.path.join(libdeps, envname), glob.subst("$PROJECT_DIR/lib")):
    p = os.path.join(root, "M5GFX", "src", "M5GFX.cpp")
    if os.path.isfile(p):
        patch_m5gfx(p)
