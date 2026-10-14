#include <tonc.h>
#include "main.h"
#include "memory.h"
#include "metatiles.h"
#include "physics_defines.h"
#include "level_select.h"
#include "title_screen.h"
#include "icon_kit.h"
#include "math.h"

void game_loop();
void hblank_lvl_select_handler();
u32 paused_routines();

void vblank_handler() {

    // Only use the update handler on a level
    if (game_state == STATE_PLAYING && frame_finished) {
        frame_finished = FALSE;
        if (!player_death) mirror_transition();

        if (swap_queue) swap_screen_dir();

        load_chr_in_buffer();
        unload_chr_in_buffer();

        if (update_flags & UPDATE_OAM) {
            // Copy OAM buffer into OAM
            obj_copy(oam_mem, shadow_oam, 128);
            obj_aff_copy(obj_aff_mem, obj_aff_buffer, 32);
        }

        if (update_flags & UPDATE_SCROLL) {        
            // If screen is mirrored, flip screen position so it goes left instead of right
            update_scroll();
            // Run scroll routines
            screen_scroll_load();
        }
        
        if (update_flags & REFRESH_SCREEN) {
            load_camera_screen();
            update_flags &= ~REFRESH_SCREEN;
        }

        if (update_flags & UPDATE_VRAM) {
            // Run color stuff
            run_col_trigger_changes();
            
            // Handle fading blocks
            handle_fading_blocks();
            
            // Update animated sprites
            run_animated_sprites();

            // Copy palette from buffer
            memcpy32(pal_bg_mem, palette_buffer, 256);

            handle_gamemode_uploads();
        }

        if (update_flags & CLEAR_OAM_BUFFER) {
            // Clear OAM
            memset32(shadow_oam, ATTR0_HIDE, nextSpr << 1);
            // Clear rotation buffer
            memset16(rotation_buffer, 0x0000, NUM_ROT_SLOTS);
            memset16(rotation_flags_buffer, 0x0000, NUM_ROT_SLOTS);
        }
    }

    if (game_state == STATE_PLAYING) {
        if (in_practice_mode) {
            if (key_hit(KEY_R)) {
                delete_last_checkpoint();
            }
        }
    }

    // Increment global timer
    global_timer++;

    // Advance rng seed
    qran();

}


void main_loop();

void init_variables() {
    gamemode_upload_buffer[ID_PLAYER_1] = -1;
    gamemode_upload_buffer[ID_PLAYER_2] = -1;
}

/* Entry point called by the platform layer (port/platform_*.c).
 * GBA-only start-up (Maxmod init, ROM wait-state probing, VBlank/GamePak IRQ
 * set-up, inline-asm register save) is gone; the VBlank handler is now called
 * from VBlankIntrWait() once per frame (see port/frame.c). */
int game_main() {
    irq_init(NULL);
    irq_set(II_HBLANK, hblank_lvl_select_handler, 0);
    irq_disable(II_HBLANK);

    init_sram();

    init_variables();

    game_state = STATE_TITLE_SCREEN;


    // Set blending registers
    REG_BLDCNT = BLD_BUILD(BLD_OBJ, BLD_BG0 | BLD_BG1 | BLD_BG2, BLD_MODE(1));

    // Set additive blending
    REG_BLDALPHA = BLDA_BUILD(16, 16);

    main_loop();

    return 0;
}

void main_loop() {
    while(1) {
        switch (game_state) {
            case STATE_TITLE_SCREEN:
                title_screen_loop();
                break;

            case STATE_LEVEL_SELECT:
                level_select_loop();
                break;
                
            case STATE_ICON_KIT:
                icon_kit_loop();
                break;

            case STATE_PLAYING:
                game_loop();
                break;
        }
    }
}
void level_loop();

void game_loop() {
    mirror_scaling = float2fx(1.0);

    REG_BG0CNT  = BG_CBB(0) | BG_SBB(27) | BG_REG_32x32 | BG_PRIO(1);
    REG_BG0HOFS = 0;
    REG_BG0VOFS = 0;

    REG_BG1CNT  = BG_CBB(0) | BG_SBB(28) | BG_REG_32x32 | BG_PRIO(2);
    REG_BG1HOFS = 0;
    REG_BG1VOFS = 0;

    REG_BG2CNT  = BG_CBB(2) | BG_SBB(29) | BG_REG_32x32 | BG_PRIO(3);
    REG_BG2HOFS = 0;
    REG_BG2VOFS = 0;

    REG_BG3CNT  = BG_CBB(2) | BG_SBB(30) | BG_REG_32x64 | BG_PRIO(0);
    REG_BG3HOFS = 0;
    REG_BG3VOFS = 256;

    // Set window registers

    REG_WININ = WIN_BG0 | WIN_BG1 | WIN_BG2 | WIN_BG3 | WIN_BLD | WIN_OBJ;
    REG_WINOUT = WIN_BG2;

    REG_WIN0H = SCREEN_WIDTH;
    REG_WIN0V = SCREEN_HEIGHT;

    // Init OAM and VRAM
    oam_init(shadow_oam, 128);
    memcpy32(&tile_mem[0][0], blockset, sizeof(blockset) / 4);

    memcpy16(&palette_buffer[240], &menu_palette[16], 16);
    
    memcpy32(&tile_mem_obj[0][992], level_text_chr, sizeof(TILE) * 32 / 4);
    memcpy32(&tile_mem_obj[0][928], &level_text_chr[32], sizeof(TILE) * 12 / 4);
    memcpy16(&palette_buffer[256], spritePalette, sizeof(spritePalette) / sizeof(COLOR));

    REG_DISPCNT = DCNT_OBJ | DCNT_OBJ_1D | DCNT_MODE0 | DCNT_BG0 | DCNT_BG1 | DCNT_BG2 | DCNT_BG3 | DCNT_WIN0;
    
    copy_pulsing_sprite();

    load_level(loaded_level_id);
    
    attempt_count = 1;

    frame_finished = TRUE;
    fade_in_level();

    level_loop();
}

void level_loop() {
    while (1) { 
        key_poll();
        
        // Reset next sprite index
        nextSpr = 0;

        // If pressed start, pause the game
        if (key_hit(KEY_START) && !complete_cutscene) {
            if (paused_routines()) {
                game_state = STATE_LEVEL_SELECT;      
                memcpy32(palette_buffer, pal_bg_mem, 256);
                clear_checkpoints();
                in_practice_mode = FALSE;
                screen_mirrored = FALSE;

                fade_out();

                return;
            }
        }

        if (cutscene_frame == EXIT_CUTSCENE_FRAME) {
            game_state = STATE_LEVEL_SELECT;      
            memcpy32(palette_buffer, pal_bg_mem, 256);
            fade_out();
            clear_checkpoints();
            complete_cutscene = FALSE;        
            cutscene_frame = 0;
            screen_mirrored = FALSE;
            screen_mirrored_transition = FALSE;
            in_practice_mode = FALSE;
            screen_mirrored = FALSE;
            return;
        }
        
#ifdef DEBUG
        if (key_hit(KEY_RIGHT)) {
            debug_mode ^= 1;
            hitbox_display = 0;
        }

        if (key_hit(KEY_LEFT)) {
            noclip ^= 1;
        }

        if (debug_mode) {
            if (key_hit(KEY_DOWN)) {
                hitbox_display ^= 1;
            }
            
            draw_sprite_number(232, 120, player_profile, FIRST_NUMBER_ID, numberSpr, 0);
            draw_sprite_number(232, 128, display_profile, FIRST_NUMBER_ID, numberSpr, 0);
        }

        if (noclip) oam_metaspr(0, 0, noclipSpr, 0, 0, 0, -1, 0, 0, TRUE, FALSE); 
#endif

        // Draw level progress
#ifdef INCLUDE_ENDLESS
        if (loaded_level_id != endless_ID) draw_percentage(108, 8, get_level_progress(), numberSpr, 0);
        else draw_endless_distance(108, 8, get_level_progress(), numberSpr, 0);
#else
        draw_percentage(108, 8, get_level_progress(), numberSpr, 0);
#endif
        

        if (player_death) {
            set_new_best(get_level_progress(), in_practice_mode);
            reset_level();
        }

        // Run player code
        player_code();

        // Run object routines
        load_objects(TRUE, FALSE);
        deoccupy_chr_slots();
        display_objects();
        rotate_saws();
        scale_pulsing_objects();
        draw_attempt_counter();
        
        // Run use effects first
        run_use_effects();

        if (in_practice_mode) {
            if (key_hit(KEY_L)) {
                store_practice_vars();
            }

            draw_checkpoints();
        }

        // Sort OAM
        sort_oam_by_prio();

#ifdef DEBUG
        if (debug_mode) {
            // I know this copies more bytes than it should, but some time has to be wasted for the line to cover an entire scanline
            memset32(pal_bg_mem, 0x7fff7fff, 512);
            memcpy32(pal_bg_mem, palette_buffer, 256);
        }
#endif
        // Mark the frame as finished
        frame_finished = TRUE;

        // Wait for VSYNC
        VBlankIntrWait();
    }
}

u32 paused_routines() {
    update_flags = UPDATE_NONE;
    // Dim screen
    clr_blend_fast(palette_buffer, (COLOR*) black_buffer, pal_bg_mem, 512, 16);

    while (1) {
        key_poll();
        
        // Unpause
        if (key_hit(KEY_START)) {
            update_flags = UPDATE_ALL;
            break;
        }

        // Practice mode
#ifdef INCLUDE_ENDLESS
        if (key_hit(KEY_SELECT) && loaded_level_id != endless_ID) {
#else
        if (key_hit(KEY_SELECT)) {
#endif
            clear_checkpoints();
            
            in_practice_mode ^= 1;
            update_flags = UPDATE_ALL;

            if (!in_practice_mode) {
                fade_out_level();

                oam_init(shadow_oam, 128);
                load_level(loaded_level_id);

                frame_finished = TRUE;

                fade_in_level();
            } else {
                put_practice_gui();
            }
            break;
        }

        // Exit level
        if (key_hit(KEY_B)) {
            return 1;
        }

        // Wait for VSYNC
        VBlankIntrWait();
    }

    clr_blend_fast(palette_buffer, (COLOR*) black_buffer, pal_bg_mem, 512, 0);


    return 0;
}
