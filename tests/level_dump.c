/*
 * level_dump.c - drives the game's REAL RLE decoder (unpack_rle_packet / decompress_column)
 * over the complete width of every level and writes what it produced to a file, so an
 * independent decoder (tests/level_check.py) can compare it value by value.
 *
 * File format (little endian): per level: u32 id, w, h, words_used[2]; then for each layer
 * w*h u16 block ids, column by column, top row first.
 */
#include <stdio.h>
#include <string.h>
#include "tonc.h"
#include "defines.h"
#include "memory.h"
#include "levels.h"
#include "includes.h"

extern s32 length[LEVEL_LAYERS];
extern u64 bitstream[LEVEL_LAYERS];
extern s32 bits_left[LEVEL_LAYERS];
void unpack_rle_packet(u32 layer);
void decompress_column(u32 layer);

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "/tmp/level_dump.bin", "wb");
    if (!f) return 1;
    for (u32 id = 0; id < LEVEL_COUNT; id++) {
        const u32 *props = (const u32 *)level_defines[id][LEVEL_PROPERTIES_INDEX];
        u32 h = props[LEVEL_HEIGHT_INDEX], w = props[LEVEL_WIDTH_INDEX];
        if (h >= MAX_LEVEL_HEIGHT) h = MAX_LEVEL_HEIGHT - 1;           /* same limit as load_level() */
        curr_level_height = (u8)h;
        u32 used[2] = {0, 0};
        static u16 cols[2][4096 * 64];
        for (u32 layer = 0; layer < LEVEL_LAYERS; layer++) {
            const u32 *start = (const u32 *)level_defines[id][layer];
            level_pointer[layer] = (u32 *)start;
            bitstream[layer] = 0; bits_left[layer] = 0; length[layer] = -1;
            unpack_rle_packet(layer);                                    /* priming, as decompress_first_screen() */
            for (u32 c = 0; c < w; c++) {
                curr_column = (u8)(c & (LEVEL_BUFFER_WIDTH - 1));
                decompress_column(layer);
                for (u32 r = 0; r < h; r++)
                    cols[layer][c * h + r] = level_buffer[layer][curr_column + (GROUND_HEIGHT - h + r) * LEVEL_BUFFER_WIDTH];
            }
            used[layer] = (u32)(level_pointer[layer] - start);
        }
        u32 hdr[5] = { id, w, h, used[0], used[1] };
        fwrite(hdr, 4, 5, f);
        for (u32 layer = 0; layer < LEVEL_LAYERS; layer++) fwrite(cols[layer], 2, (size_t)w * h, f);
    }
    fclose(f);
    printf("dumped %d levels\n", LEVEL_COUNT);
    return 0;
}
