/* save_port.c - the game's "cartridge SRAM" lives in RAM and is persisted by the platform layer. */
#include "shim/tonc.h"
#include "shim/libsavgba/gba_sram.h"
#include "platform.h"

#define SRAM_SIZE 4096
static u8 sram_mem[SRAM_SIZE];
static int sram_loaded = 0;

static void sram_ensure(void)
{
    if (sram_loaded) return;
    memset(sram_mem, 0, sizeof(sram_mem));
    platform_save_load(sram_mem, SRAM_SIZE);
    sram_loaded = 1;
}

void sram_read(u32 offset, u8 *dst, u32 size)
{
    sram_ensure();
    if (offset + size > SRAM_SIZE) return;
    memcpy(dst, sram_mem + offset, size);
}

void sram_write(u32 offset, const u8 *src, u32 size)
{
    sram_ensure();
    if (offset + size > SRAM_SIZE) return;
    memcpy(sram_mem + offset, src, size);
    platform_save_store(sram_mem, SRAM_SIZE);
}
