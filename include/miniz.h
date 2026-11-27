// The ESP32 ROM has miniz's inflate; on the Mac use M5GFX's copy of miniz,
// which prefixes every name with lgfx_.
#pragma once
#include <lgfx/utility/lgfx_miniz.h>
#define tinfl_decompressor lgfx_tinfl_decompressor
#define tinfl_init lgfx_tinfl_init
#define tinfl_decompress lgfx_tinfl_decompress
#define tinfl_decompress_mem_to_mem lgfx_tinfl_decompress_mem_to_mem
#define tinfl_decompress_mem_to_heap lgfx_tinfl_decompress_mem_to_heap
#define tinfl_status lgfx_tinfl_status
