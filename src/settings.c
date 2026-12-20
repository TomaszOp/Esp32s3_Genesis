/*
 * settings.c - loading and saving settings_t in NVS (see settings.h).
 *
 * NVS namespace "genesis", one key per field:
 *   vol3 bright fskip wifi region lcdtest mute lang boot (uint8), lastrom (string).
 * ("vol3" replaced an older volume key with a different scale.)
 */
#include "settings.h"
#include "lang.h"
#include "board.h"
#include "audio.h"
#include "nvs.h"
#include "log.h"
#include <string.h>


settings_t settings;   // the global settings (see settings.h)

void settings_defaults(void)
{
    settings.volume = DEF_VOLUME;
    settings.brightness = DEF_BRIGHTNESS;
    settings.frameskip = DEF_FRAMESKIP;
    settings.wifi = DEF_WIFI;
    settings.region = DEF_REGION;
    settings.lcd_test = DEF_LCD_TEST;
    settings.mute = DEF_MUTE;
    settings.lang = DEF_LANG;
    settings.boot_mode = DEF_BOOT_MODE;
}

// Limits v to the range lo..hi (protects against bad values in NVS)
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void settings_load(void)
{
    // start from the board.h defaults, then overwrite with whatever is stored in NVS
    settings_defaults();
    settings.last_rom[0] = 0;
    nvs_handle_t h;
    if (nvs_open("genesis", NVS_READONLY, &h) == ESP_OK) {
        uint8_t v;
        if (nvs_get_u8(h, "vol3", &v) == ESP_OK) settings.volume = clampi(v, 0, AUDIO_VOL_MAX);
        if (nvs_get_u8(h, "bright", &v) == ESP_OK) settings.brightness = clampi(v, 10, 100);
        if (nvs_get_u8(h, "fskip", &v) == ESP_OK) settings.frameskip = clampi(v, 0, 3);
        if (nvs_get_u8(h, "wifi", &v) == ESP_OK) settings.wifi = v != 0;
        if (nvs_get_u8(h, "region", &v) == ESP_OK) settings.region = clampi(v, 0, REGION_COUNT - 1);
        if (nvs_get_u8(h, "lcdtest", &v) == ESP_OK) settings.lcd_test = v != 0;
        if (nvs_get_u8(h, "mute", &v) == ESP_OK) settings.mute = v != 0;
        if (nvs_get_u8(h, "lang", &v) == ESP_OK) settings.lang = clampi(v, 0, LANG_COUNT - 1);
        if (nvs_get_u8(h, "boot", &v) == ESP_OK) settings.boot_mode = clampi(v, BOOT_LAST_GAME, BOOT_SELECT);
        size_t len = sizeof(settings.last_rom);
        if (nvs_get_str(h, "lastrom", settings.last_rom, &len) != ESP_OK) settings.last_rom[0] = 0;
        nvs_close(h);
    }
    // apply the sound settings right away
    audio_set_volume(settings.volume);
    audio_set_mute(settings.mute);
    LOGF_SETTINGS("głośność %d%s, jasność %d%%, frameskip %d, Wi-Fi %s, region %d, test LCD %s, język %s, start: %s",
             settings.volume, settings.mute ? " (mute)" : "", settings.brightness, settings.frameskip,
             settings.wifi ? "wł." : "wył.", settings.region, settings.lcd_test ? "wł." : "wył.", settings.lang == LANG_EN ? "EN" : "PL",
             settings.boot_mode == BOOT_SELECT ? "wybór gry" : "ostatnia gra");
}

void settings_save(void)
{
    nvs_handle_t h;
    if (nvs_open("genesis", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "vol3", settings.volume);
    nvs_set_u8(h, "bright", settings.brightness);
    nvs_set_u8(h, "fskip", settings.frameskip);
    nvs_set_u8(h, "wifi", settings.wifi);
    nvs_set_u8(h, "region", settings.region);
    nvs_set_u8(h, "lcdtest", settings.lcd_test);
    nvs_set_u8(h, "mute", settings.mute);
    nvs_set_u8(h, "lang", settings.lang);
    nvs_set_u8(h, "boot", settings.boot_mode);
    nvs_set_str(h, "lastrom", settings.last_rom);
    nvs_commit(h);   // one flash write for all keys
    nvs_close(h);
}
