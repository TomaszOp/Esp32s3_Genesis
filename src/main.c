/*
 * main.c - Sega Mega Drive / Genesis emulator for the ESP32-S3 N16R8: start-up.
 *
 * Core 1: emulation (Gwenesis). Core 0: YM2612 synthesis + I2S, LCD (DMA), Wi-Fi and
 * the web server. app_main() initialises everything in order and then returns; the
 * work continues in the tasks created by the modules.
 */
#include "board.h"
#include <stdio.h>
#include "display.h"
#include "audio.h"
#include "input.h"
#include "storage.h"
#include "emu.h"
#include "wifi.h"
#include "webpad.h"
#include "settings.h"
#include "log.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


// Fatal error: log the reason and stop here (the device needs a fix and a restart).
static void halt(const char *why)
{
    LOGE("sys", "%s", why);
    // TODO: show the message on the LCD as well
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

void app_main(void)
{
    // NVS (settings such as volume; Wi-Fi uses it as well)
    esp_err_t nerr = nvs_flash_init();
    if (nerr == ESP_ERR_NVS_NO_FREE_PAGES || nerr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    LOGF_SYS("Start. PSRAM: %u KB", (unsigned)(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024));

    settings_load();
    input_init();
    // Emergency: MENU held at power-on turns Wi-Fi back on (in case it was disabled in the menu)
    if ((input_read() & (1u << BTN_MENU)) && !settings.wifi) {
        settings.wifi = true;
        settings_save();
        LOGF_SYS("MENU przy starcie: Wi-Fi włączone z powrotem");
    }
    display_init();
    display_set_backlight(settings.brightness);
    if (settings.lcd_test)
        display_test(LCD_TEST_MS);
    audio_init();

    void *rom = NULL;
    size_t rom_size = 0;
    char path[300];

    path[0] = 0;
    const bool storage_ok = storage_init();
    // After a crash (panic or watchdog reset) the last game is not started again, so a game
    // that crashes the console cannot cause a boot loop: this time the menu opens instead.
    const esp_reset_reason_t rr = esp_reset_reason();
    const bool crashed = rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT;
    if (crashed && settings.boot_mode == BOOT_LAST_GAME)
        LOGE("sys", "Poprzedni start zakończył się błędem (reset %d) - zamiast ostatniej gry otwieram menu", (int)rr);
    if (storage_ok && settings.boot_mode == BOOT_LAST_GAME && !crashed) {
        // the last chosen game, or if it is missing, the first one in ROM_DIR
        // (the ROM is loaded into PSRAM, so it can be freed when the game changes)
        if (settings.last_rom[0])
            rom = storage_load_rom(settings.last_rom, &rom_size);
        if (rom)
            snprintf(path, sizeof(path), "%s", settings.last_rom);
        else if (storage_find_first_rom(path, sizeof(path)))
            rom = storage_load_rom(path, &rom_size);
    }
    if (!storage_ok)
#if STORAGE == STORAGE_FLASH
        halt("Brak partycji flash z grami (" FLASH_PART "): wgraj program z nowym partitions.csv");
#else
        halt("Brak karty SD: włóż kartę z grami w /roms/md");
#endif
    // No game yet ("choose game" mode, or no game found): the emulator task starts
    // with the menu, which shows the game list (or how to upload a game) until one is chosen.
    if (!rom && (settings.boot_mode == BOOT_SELECT || crashed))
        LOGF_SYS("Start: wybór gry w menu");
    else if (!rom)
        LOGF_SYS("Brak gry w %s - menu", ROM_DIR);

    // Emulator first (VRAM and its stack in SRAM), Wi-Fi afterwards with what is left
    if (!emu_init(rom, rom_size, path, true))
        halt("Za mało pamięci na emulator");
    emu_start_task();

    // Wi-Fi and the pad server run on core 0, also during the game
    if (settings.wifi && wifi_start())
        webpad_start();
    LOGF_SYS("Po starcie Wi-Fi wolny SRAM: %u B (najw. blok %u B)",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
