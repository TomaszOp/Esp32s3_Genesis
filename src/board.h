/*
 * board.h - konfiguracja sprzętu i programu w jednym miejscu.
 * EN: hardware and program configuration in one place.
 *
 * ESP32-S3 N16R8 + ILI9341 (SPI) + MAX98357A (I2S) + karta SD + 9 przycisków.
 * EN: ESP32-S3 N16R8 + ILI9341 (SPI) + MAX98357A (I2S) + SD card + 9 buttons.
 *
 * Sekcje / EN sections: LCD, karta SD / SD card, I2S, przyciski / buttons, Wi-Fi,
 * ustawienia domyślne / defaults, logi / logs, rdzenie i priorytety / cores and priorities.
 */
#pragma once
#include "driver/gpio.h"
#include "driver/spi_master.h"

// --- LCD ILI9341 (SPI2 / FSPI, piny IO_MUX -> możliwe 80 MHz) ---
// EN: ILI9341 LCD on SPI2 / FSPI; IO_MUX pins allow up to 80 MHz
#define LCD_HOST        SPI2_HOST
#define LCD_PIN_SCK     GPIO_NUM_12
#define LCD_PIN_MOSI    GPIO_NUM_11
#define LCD_PIN_MISO    GPIO_NUM_NC   // nieużywany (GPIO13 poszło na SD) / EN: not used (GPIO13 is used by the SD card)
#define LCD_PIN_CS      GPIO_NUM_10
#define LCD_PIN_DC      GPIO_NUM_9
#define LCD_PIN_RST     GPIO_NUM_14
#define LCD_PIN_BL      GPIO_NUM_21   // podświetlenie (PWM) / EN: backlight (PWM)
#define LCD_SPI_HZ      (40 * 1000 * 1000)   // zegar SPI; 40 MHz bezpiecznie, niektóre LCD działają na 80 MHz / EN: SPI clock; 40 MHz is safe, some LCDs work at 80 MHz
#define LCD_WIDTH       320
#define LCD_HEIGHT      240
// MADCTL: 0x28 = poziomo (MV|BGR). Jeśli obraz jest odwrócony: 0xE8, lustrzany: 0x68 / 0xA8
// EN: MADCTL: 0x28 = landscape (MV|BGR). Upside down: 0xE8, mirrored: 0x68 / 0xA8
#define LCD_ROTATE_180  1     // 1 = obraz obrócony o 180 stopni, 0 = normalnie / EN: 1 = picture rotated by 180 degrees
#if LCD_ROTATE_180
#define LCD_MADCTL      0xE8  // MY|MX|MV|BGR
#else
#define LCD_MADCTL      0x28  // MV|BGR
#endif

// --- Gdzie są gry i zapisy / EN: where games and save states are kept ---
// STORAGE_SD:    karta SD (/sd/roms/md, /sd/saves/md).
// STORAGE_FLASH: partycja "storage" (LittleFS) we flash, bez karty SD (karta nie jest
//                w ogóle inicjowana). Te same katalogi: /flash/roms/md, /flash/saves/md.
//                Gry wgrywa się ze strony WWW albo z katalogu data/roms/md poleceniem
//                "pio run -t uploadfs" (UWAGA: uploadfs kasuje całą partycję, także zapisy).
// EN: STORAGE_SD:    SD card (/sd/roms/md, /sd/saves/md).
//     STORAGE_FLASH: the "storage" partition (LittleFS) in flash, no SD card (the card is
//                    not initialised at all). Same folders: /flash/roms/md, /flash/saves/md.
//                    Games are uploaded from the web page or from data/roms/md with
//                    "pio run -t uploadfs" (NOTE: uploadfs erases the whole partition, saves too).
#define STORAGE_SD      1
#define STORAGE_FLASH   2
#define STORAGE         STORAGE_SD    // STORAGE_SD albo STORAGE_FLASH / EN: STORAGE_SD or STORAGE_FLASH

// --- Karta SD / EN: SD card ---
// SD_USE_SPI 1: zwykły moduł czytnika z pinami CS/SCK/MOSI/MISO (magistrala SPI3, osobna od LCD).
// SD_USE_SPI 0: gołe gniazdo microSD na kontrolerze SDMMC (szybsze).
// EN: SD_USE_SPI 1: a common reader module with CS/SCK/MOSI/MISO (SPI3 bus, separate from the LCD).
//     SD_USE_SPI 0: a bare microSD socket on the SDMMC controller (faster).
#define SD_USE_SPI      1

#if SD_USE_SPI
#define SD_SPI_HOST     SPI3_HOST
// Piny 4/5/6 przeszły na I2S (tak jak w emulatorze C64), stąd nowe piny karty:
// EN: pins 4/5/6 are used by I2S (as in the C64 emulator), hence these SD pins:
#define SD_PIN_SCK      GPIO_NUM_7
#define SD_PIN_MOSI     GPIO_NUM_38
#define SD_PIN_MISO     GPIO_NUM_13
#define SD_PIN_CS       GPIO_NUM_3    // GPIO3 to pin "strapping" JTAG - bez znaczenia przy domyślnych eFuse / EN: JTAG strapping pin, harmless with default eFuses
#define SD_FREQ_KHZ     20000         // przy błędach zmniejsz do 10000 albo 4000 / EN: lower to 10000 or 4000 on errors
#else
// Tryb 1-bit: CLK, CMD, D0 + pull-upy 10 kΩ do 3,3 V na CMD, D0, D1, D2, D3
// (D3 MUSI być w stanie wysokim). Tryb 4-bit: dodatkowo D1, D2, D3 do pinów poniżej.
// EN: 1-bit mode: CLK, CMD, D0 + 10 kOhm pull-ups to 3.3 V on CMD, D0, D1, D2, D3
//     (D3 MUST be high). 4-bit mode: also D1, D2, D3 to the pins below.
#define SD_BUS_WIDTH    1             // 1 albo 4 / EN: 1 or 4
#define SD_PIN_CLK      GPIO_NUM_7
#define SD_PIN_CMD      GPIO_NUM_38
#define SD_PIN_D0       GPIO_NUM_13
#define SD_PIN_D1       GPIO_NUM_15
#define SD_PIN_D2       GPIO_NUM_16
#define SD_PIN_D3       GPIO_NUM_3
#define SD_FREQ_KHZ     20000
#endif
#define SD_MOUNT        "/sd"                  // punkt montowania karty / EN: SD card mount point
#define FLASH_PART      "storage"              // partycja LittleFS z partitions.csv / EN: LittleFS partition label
#define FLASH_MOUNT     "/flash"               // punkt montowania flash / EN: flash mount point

#if STORAGE == STORAGE_FLASH
#define STORAGE_MOUNT   FLASH_MOUNT
#else
#define STORAGE_MOUNT   SD_MOUNT
#endif
#define ROM_DIR         STORAGE_MOUNT "/roms/md"    // gry / EN: games
#define SAVE_DIR        STORAGE_MOUNT "/saves/md"   // zapisy stanu / EN: save states
#define ROM_UPLOAD_MAX  (4 * 1024 * 1024)   // największy ROM wgrywany ze strony WWW / EN: largest ROM accepted by the web upload

// --- I2S -> MAX98357A --- (jak w emulatorze C64; na GPIO15/16/17 dźwięk był zniekształcony)
// EN: I2S to the MAX98357A amplifier (as in the C64 emulator; on GPIO15/16/17 the sound was distorted)
#define I2S_PIN_BCLK    GPIO_NUM_5
#define I2S_PIN_WS      GPIO_NUM_6    // LRC
#define I2S_PIN_DOUT    GPIO_NUM_4    // DIN wzmacniacza / EN: amplifier DIN

// --- Przyciski (do GND, wewnętrzny pull-up) / EN: buttons (to GND, internal pull-up) ---
#define BTN_PIN_UP      GPIO_NUM_1
#define BTN_PIN_DOWN    GPIO_NUM_2
#define BTN_PIN_LEFT    GPIO_NUM_42
#define BTN_PIN_RIGHT   GPIO_NUM_41
#define BTN_PIN_A       GPIO_NUM_40
#define BTN_PIN_B       GPIO_NUM_39
#define BTN_PIN_C       GPIO_NUM_47
#define BTN_PIN_START   GPIO_NUM_18
#define BTN_PIN_MENU    GPIO_NUM_8

// --- Wi-Fi / wirtualny pad / EN: Wi-Fi / web pad ---
// Sieć ustawia się na stronie WWW (przycisk WIFI). Poniżej wartości domyślne własnej sieci
// ESP32 (tryb "ap"); strona pada: http://192.168.4.1
// EN: the network is set on the web page (WIFI button). Below are the defaults of the
//     ESP32's own network ("ap" mode); pad page: http://192.168.4.1
#define WIFI_AP_SSID    "Genesis"
#define WIFI_AP_PASS    ""   // puste = sieć otwarta, inaczej min. 8 znaków (WPA2) / EN: empty = open network, otherwise 8+ characters (WPA2)
#define WIFI_AP_CHANNEL 6
#define WIFI_STA_TIMEOUT_MS 15000  // tryb "router": po tylu ms bez połączenia ESP32 tworzy własną sieć / EN: router mode: own network after this many ms without a connection

// =====================================================================
// --- USTAWIENIA DOMYŚLNE / EN: DEFAULT SETTINGS ---
// Używane, gdy w pamięci NVS nie ma jeszcze danego ustawienia (pierwsze uruchomienie,
// nowe ustawienie po aktualizacji) albo po "Przywróć domyślne" w menu Ustawienia.
// Każde ustawienie jest sprawdzane osobno: brakujące dostaje wartość stąd, a zapisane
// w menu zostają bez zmian.
// EN: used when NVS has no value for a setting yet (first boot, a new setting after an
//     update) and after "Restore defaults" in the Settings menu. Each setting is checked
//     separately: a missing one gets the value from here, saved ones stay unchanged.
// =====================================================================
#define DEF_VOLUME       8      // głośność 0..15, co 3,5 dB (15 = pełna, 1 = -49 dB) / EN: volume 0..15, 3.5 dB steps
#define DEF_BRIGHTNESS   80     // jasność podświetlenia LCD 10..100 % / EN: LCD backlight 10..100 %
#define DEF_FRAMESKIP    1      // pomijanie klatek 0..3: 0 = rysuj każdą (do 60 kl/s), 1 = co drugą / EN: minimum frame skip 0..3
#define DEF_WIFI         1      // 1 = Wi-Fi i pad WWW włączone, 0 = wyłączone / EN: 1 = Wi-Fi and web pad on
#define DEF_REGION       0      // 0 = auto (z nagłówka gry), 1 = USA, 2 = Europa, 3 = Japonia / EN: 0 = auto, 1 = USA, 2 = Europe, 3 = Japan
#define DEF_LCD_TEST     1      // 1 = test LCD (napis i pasy kolorów) przy starcie / EN: 1 = LCD test at boot
#define DEF_MUTE         0      // 1 = start z wyciszonym dźwiękiem / EN: 1 = start muted
#define BOOT_LAST_GAME   0      // start: od razu ostatnia gra / EN: boot: the last game right away
#define BOOT_SELECT      1      // start: lista gier, gracz wybiera / EN: boot: game list, the player chooses
#define DEF_BOOT_MODE    BOOT_LAST_GAME // zachowanie po włączeniu (zmiana też w menu Ustawienia) / EN: behaviour at power-on (also in Settings)
// Pady WWW: wspólne wartości domyślne pada 1 i 2, każdy zmienia się osobno na stronie /settings
// EN: web pads: the same defaults for pad 1 and 2, each is changed separately on the /settings page
#define DEF_PAD_SENS_X   100    // gałka, czułość lewo/prawo 30..100 % / EN: stick sensitivity left/right
#define DEF_PAD_SENS_Y   100    // gałka, czułość góra/dół 30..100 % / EN: stick sensitivity up/down
#define DEF_PAD_ANALOG   0      // 1 = małe wychylenie gałki to wolniejszy ruch / EN: 1 = a slight tilt moves slower
#define DEF_PAD_LEFTY    0      // 1 = układ dla leworęcznych / EN: 1 = left-handed layout
#define DEF_LANG         LANG_PL // język menu i strony WWW: LANG_PL, LANG_EN, LANG_ES, LANG_FR, LANG_DE, LANG_CS, LANG_RU (napisy: lang.h, lang_xx.json) / EN: menu and web page language
// =====================================================================

#define LCD_TEST_MS      5000   // czas testu LCD przy starcie [ms] / EN: LCD test duration [ms]
#define AUDIO_TEST_BEEPS 0      // 1 = 3 piski testowe 1 kHz przy starcie (diagnostyka I2S) / EN: 1 = three 1 kHz test beeps at boot

// zgodność ze starszymi nazwami / EN: old names kept for compatibility
#define AUDIO_VOLUME_DEFAULT DEF_VOLUME
#define FRAMESKIP_MIN        DEF_FRAMESKIP

// =====================================================================
// --- LOGI NA KONSOLĘ (port szeregowy) / EN: CONSOLE LOGS (serial port) ---
// Każda grupa ma swój przełącznik. Napis to znacznik w logu:
//   LOG_SOUND "sound"  ->  "[sound] Głośność 8/15"
// Zakomentuj linię (//#define ...), a w programie nie będzie w ogóle kodu tej grupy
// (argumenty też nie są liczone). Błędy i ostrzeżenia zależą tylko od LOG_ERRORS,
// więc wyłączenie grupy nie ukryje np. braku karty SD.
// EN: every group has its own switch; the string is the tag printed in the log.
//     Comment a line out and the program contains no code for that group.
//     Errors and warnings depend only on LOG_ERRORS.
// =====================================================================
#define LOG_SYS      "sys"      // start: PSRAM, wolny SRAM, MENU przy starcie / EN: boot, memory
#define LOG_SETTINGS "settings" // ustawienia wczytane z NVS / EN: settings loaded from NVS
#define LOG_SD       "sd"       // karta SD zamontowana, wczytane ROM-y / EN: SD card, loaded ROMs
#define LOG_EMU      "emu"      // gra, region, zapis / wczytanie stanu / EN: game, region, save states
#define LOG_SOUND    "sound"    // I2S, głośność, wyciszenie / EN: I2S, volume, mute
#define LOG_LCD      "lcd"      // ILI9341, SPI, test LCD / EN: display
#define LOG_INPUT    "input"    // piny przycisków przy starcie / EN: button pins at boot
#define LOG_MENU     "menu"     // menu otwarte / zamknięte / EN: menu opened / closed
#define LOG_WIFI     "wifi"     // sieć Wi-Fi, adres strony, telefon połączony z siecią / EN: network, page address
#define LOG_WEBPAD   "webpad"   // serwer strony, telefon połączony (WebSocket) / EN: web server, phones, uploads
#define LOG_STAT     "stat"     // co LOG_INTERVAL_MS: kl/s, czas rdzeni, szczyty dźwięku / EN: periodic speed statistics
#define LOG_INTERVAL_MS  5000   //   co ile log [stat] (ms) / EN: [stat] interval (ms)
#define LOG_ERRORS              // błędy i ostrzeżenia wszystkich grup ("[sd] BŁĄD: ...") / EN: errors and warnings of all groups
// =====================================================================

// --- Rdzenie i priorytety / EN: CPU cores and task priorities ---
#define CORE_EMU        1    // emulacja (68000, Z80, VDP) / EN: emulation
#define CORE_IO         0    // YM2612, LCD, Wi-Fi, serwer WWW / EN: YM2612, LCD, Wi-Fi, web server
#define PRIO_EMU        10
#define PRIO_DISPLAY    12   // LCD nad YM2612: zadanie tylko szybko przelicza pasek i oddaje rdzeń,
                             // a I2S ma 4 x 16,7 ms zapasu, więc dźwięk nie ucierpi
                             // EN: above YM2612: it only converts a strip and yields; I2S has ~66 ms of buffer
#define PRIO_AUDIO      11   // synteza YM2612 + I2S na rdzeniu 0 / EN: YM2612 synthesis + I2S on core 0
