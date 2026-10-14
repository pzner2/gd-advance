/* gba_sram.h - replaced: "SRAM" is a RAM block that platform code persists to a file. */
#ifndef GBA_SRAM_STUB_H
#define GBA_SRAM_STUB_H
#include "../tonc.h"
void sram_read (u32 offset, u8 *dst, u32 size);
void sram_write(u32 offset, const u8 *src, u32 size);
#endif
