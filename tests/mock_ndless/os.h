/* Minimal stand-in for Ndless's <os.h>, only to type-check platform_nspire.c on a PC. */
#ifndef MOCK_OS_H
#define MOCK_OS_H
#include <stdint.h>
typedef int BOOL;
typedef int t_key;
typedef int scr_type_t;
#define SCR_320x240_565   1
#define SCR_TYPE_INVALID  0
#define KEY_NSPIRE_CTRL 1
#define KEY_NSPIRE_SPACE 2
#define KEY_NSPIRE_CLICK 3
#define KEY_NSPIRE_SHIFT 4
#define KEY_NSPIRE_DEL 5
#define KEY_NSPIRE_ENTER 6
#define KEY_NSPIRE_TAB 7
#define KEY_NSPIRE_Z 8
#define KEY_NSPIRE_X 9
#define KEY_NSPIRE_UP 10
#define KEY_NSPIRE_DOWN 11
#define KEY_NSPIRE_LEFT 12
#define KEY_NSPIRE_RIGHT 13
#define KEY_NSPIRE_8 14
#define KEY_NSPIRE_2 15
#define KEY_NSPIRE_4 16
#define KEY_NSPIRE_6 17
#define KEY_NSPIRE_ESC 18
static inline BOOL isKeyPressed(t_key k) { (void)k; return 0; }
static inline void lcd_init(scr_type_t t) { (void)t; }
static inline void lcd_blit(void *b, scr_type_t t) { (void)b; (void)t; }
static inline void enable_relative_paths(char **argv) { (void)argv; }
#endif
