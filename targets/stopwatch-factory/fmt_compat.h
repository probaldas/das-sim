// Included before every file of this target (see platformio.ini).
// The factory firmware's bundled fmt 11.0 trips over consteval in Apple
// clang 21 (fixed in fmt 11.1). Saying this is an older Apple clang makes
// fmt skip consteval, as the watch's GCC build effectively does.
#pragma once
#if defined(__apple_build_version__) && __apple_build_version__ >= 14000029L
#undef __apple_build_version__
#define __apple_build_version__ 13000000
#endif
