idf_component_register(
    SRCS "main.c" "emu.c" "display.c" "audio.c" "input.c" "storage.c" "wifi.c" "webpad.c" "settings.c" "menu.c" "lang.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "webpad.html" "lang_pl.json" "lang_en.json" "lang_es.json" "lang_fr.json"
                   "lang_de.json" "lang_cs.json" "lang_ru.json"
    REQUIRES gwenesis esp_lcd esp_driver_spi esp_driver_gpio esp_driver_i2s esp_driver_ledc
             esp_driver_sdmmc esp_driver_sdspi sdmmc fatfs esp_littlefs esp_partition esp_timer esp_psram esp_wifi esp_netif esp_event nvs_flash esp_http_server
)
