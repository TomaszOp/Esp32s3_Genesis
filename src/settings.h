/*
 * settings.h - user settings kept in NVS (namespace "genesis") and changed in the menu.
 * Missing keys get the DEF_* defaults from board.h.
 */
#pragma once
#include <stdbool.h>

/** Console region forced on the game (REGION_AUTO = read it from the ROM header). */
typedef enum { REGION_AUTO = 0, REGION_USA, REGION_EUROPE, REGION_JAPAN, REGION_COUNT } region_t;

/** All persistent settings. */
typedef struct {
    int volume;        // 0..AUDIO_VOL_MAX
    int brightness;    // LCD backlight 10..100 %
    int frameskip;     // 0..3: minimum number of frames skipped between drawn frames
    bool wifi;         // Wi-Fi (and the web pad) enabled
    int region;        // region_t
    bool lcd_test;     // show the LCD test at boot
    bool mute;         // sound muted (MUTE on the web pad)
    int lang;          // LANG_PL / LANG_EN (lang.h)
    int boot_mode;     // BOOT_LAST_GAME / BOOT_SELECT (board.h): what happens at power-on
    char last_rom[256];// path of the last started game, loaded at boot
} settings_t;

/** The current settings (global, used by all modules). */
extern settings_t settings;

/** Loads settings from NVS on top of the defaults and applies volume and mute. */
void settings_load(void);

/** Writes all settings to NVS immediately. */
void settings_save(void);

/** Sets every field except last_rom to the board.h defaults (does not save). */
void settings_defaults(void);
