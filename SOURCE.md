# Esp32s3_Genesis: source code guide

**English** | [Polski](#polski)

This file describes the program from a developer's point of view: the functional modules, which tasks run on which CPU core, and what every file is for. The user documentation (features, wiring, building) is in [README.md](README.md).

---

## 1. Architecture

```
                core 1 (CPU1)                              core 0 (CPU0)
 ┌──────────────────────────────────────┐   ┌──────────────────────────────────────────┐
 │ emu task (prio 10)                   │   │ display task (prio 12)                   │
 │  per frame: buttons → 68000 + Z80 +  │   │  8-bit frame → RGB565 strips → SPI DMA   │
 │  VDP line by line → YM register log  │   ├──────────────────────────────────────────┤
 │                                      │   │ ym2612 task (prio 11)                    │
 │  frame buffer (PSRAM) ───────────────┼──►│  replays YM register log → samples →     │
 │  audio slot (YM log + SN samples) ───┼──►│  mix + resample 53267→48000 Hz → I2S     │
 │                                      │   ├──────────────────────────────────────────┤
 │  menu_run() (when MENU pressed)      │   │ Wi-Fi, LwIP, HTTP server (web pad, API)  │
 └──────────────────────────────────────┘   └──────────────────────────────────────────┘
```

- **Core 1** runs only the emulation (`emu_task`). The 68000, Z80 and the VDP are emulated line by line (262 NTSC / 313 PAL lines per frame).
- **Core 0** runs everything else: the YM2612 synthesis, sending pictures to the LCD, Wi-Fi and the web server.
- **YM2612 offload.** Core 1 does not compute FM sound. It logs every register write together with its sample position (`(sample<<16)|(addr<<8)|value`) and keeps a copy of the timers, so status reads stay exact. Core 0 replays the log and computes the samples. Two audio slots go back and forth through FreeRTOS queues (`q_free` / `q_full`).
- **Timing.** The emulator waits for a free audio slot. I2S consumes 1/60 s of samples per frame, so the I2S clock paces the game at exactly 60 Hz (50 Hz PAL).
- **Video.** The VDP writes 8-bit palette indices into one of three frame buffers in PSRAM (triple buffering). The display task converts 8 lines at a time to big-endian RGB565 into one of three DMA strips in SRAM. Only the first strip carries the RAMWR command, so the following strips stream without gaps.
- **Frame skipping.** The emulator tracks how far it is behind the 16.6 ms budget (`lag_us`). It skips drawing while it is late, and still draws at least every 4th frame. The LCD gets about 30 frames/s.
- **Memory.** 68000 RAM (64 KB), Z80 RAM, VRAM (64 KB) and the DMA strips are in SRAM. The ROM, the frame buffers, the large YM2612 tables (`EXT_RAM_BSS_ATTR`) and the Wi-Fi/LwIP buffers are in PSRAM.

---

## 2. Functional modules

| Module | Files | Responsibility |
|---|---|---|
| Configuration | `board.h` | All pins, SPI clocks, Wi-Fi defaults, `DEF_*` setting defaults, log groups, core and priority assignment |
| Start-up | `main.c` | Boot order: NVS → settings → buttons → LCD (+test) → I2S → SD/ROM → emulator → Wi-Fi + web server |
| Emulator glue | `emu.c`, `emu.h` | Gwenesis frame loop, buttons → pads, MENU / volume / mute keys, frame skipping, statistics, YM2612 offload task, save states, game loading and reset, region, game requests from the web |
| Display | `display.c`, `display.h` | ILI9341 init, triple frame buffers, 8-bit → RGB565 conversion, queued SPI DMA, backlight PWM, `display_blit()` for the menu, LCD test |
| Sound | `audio.c`, `audio.h` | I2S 48 kHz stereo, YM2612 + SN76489 mix, linear resampling, volume table (3.5 dB steps), soft limiter, mute, peak meter |
| Input | `input.c`, `input.h` | 9 GPIO buttons with pull-ups; ORs in web pad 1, separate pad 2 |
| Storage | `storage.c`, `storage.h` | Game storage chosen by `STORAGE` in `board.h`: SD card (SPI or SDMMC) at `/sd`, or LittleFS partition `storage` at `/flash`; ROM search, free space, loading ROMs into PSRAM |
| Settings | `settings.c`, `settings.h` | `settings_t` in NVS namespace `genesis`: each key is read separately on top of `DEF_*` defaults |
| On-screen menu | `menu.c`, `menu.h`, `menu_font.h` | 40×20 text menu: game list, save/load state, reset, settings, information; auto-repeat keys |
| Languages | `lang.h`, `lang.c`, `lang_pl.json`, `lang_en.json` | `T(L_ID)` strings for the menu (PL/EN table) and JSON dictionaries for the web page |
| Wi-Fi | `wifi.c`, `wifi.h` | Access point or router mode with a 15 s fallback to AP; configuration in NVS (or `wifi.txt` in the storage root) |
| Web server | `webpad.c`, `webpad.h`, `webpad.html` | HTTP + WebSocket: pads, game list, Wi-Fi page, `/lang.js`, REST API for ROMs and Wi-Fi |
| Logs | `log.h` | `LOGF_<GROUP>()` macros switched by `#define LOG_<GROUP>` in `board.h`; `LOGE`/`LOGW` under `LOG_ERRORS` |
| Emulator core | `components/gwenesis/` | Gwenesis: 68000, Z80, VDP, YM2612, SN76489, bus, I/O, save state |

---

## 3. Files

### Project root
| File | Purpose |
|---|---|
| `platformio.ini` | PlatformIO environment `esp32s3_genesis`: ESP-IDF, 16 MB QIO flash, partitions, LittleFS file system, embedded web files, monitor 115200 |
| `CMakeLists.txt` | ESP-IDF project file |
| `sdkconfig.defaults` | Octal PSRAM 80 MHz, PSRAM XIP, 240 MHz CPU, 64 KB data cache, 1 kHz FreeRTOS tick, Wi-Fi/LwIP in PSRAM with fewer buffers, Wi-Fi/LwIP pinned to core 0, WebSocket support, long FAT file names |
| `partitions.csv` | `nvs` 24 KB, `phy_init`, `factory` app 3 MB, `storage` LittleFS about 13 MB (games with `STORAGE_FLASH`) |
| `scripts/littlefs_image.py` | PlatformIO extra script: builds the `uploadfs` image from `data/` with littlefs-python (long file names) |
| `data/roms/md/` | Games written to flash by `pio run -t uploadfs` |
| `components/esp_littlefs/` | LittleFS for ESP-IDF (joltwallet/esp_littlefs 1.23.4, only the files needed to build) |
| `README.md` | User documentation |
| `SOURCE.md` | This file |
| `docs/` | Screenshots used in README (menu rendered from `menu.c`, web pages in a phone-sized browser) |

### `src/` – application
| File | Purpose |
|---|---|
| `board.h` | Hardware and build-time configuration. Sections: LCD, SD (SPI/SDMMC), I2S, buttons, Wi-Fi, **defaults** (`DEF_VOLUME`, `DEF_BRIGHTNESS`, `DEF_FRAMESKIP`, `DEF_WIFI`, `DEF_REGION`, `DEF_LCD_TEST`, `DEF_MUTE`, `DEF_LANG`), **logs** (`LOG_SYS`, `LOG_SETTINGS`, `LOG_SD`, `LOG_EMU`, `LOG_SOUND`, `LOG_LCD`, `LOG_INPUT`, `LOG_MENU`, `LOG_WIFI`, `LOG_WEBPAD`, `LOG_STAT`, `LOG_INTERVAL_MS`, `LOG_ERRORS`), cores and priorities |
| `main.c` | `app_main()`: start-up order, emergency Wi-Fi on (MENU held), LCD test, choosing the game by `settings.boot_mode`: *last game* (last → first in `/roms/md`) or *choose game*; without a ROM `emu_init(NULL)` and the emulator task opens the menu (game list or the "no games" screen) until a game is chosen, `halt()` with a message |
| `emu.c` | Frontend symbols required by Gwenesis; save state I/O (`saveGwenesisState*`); `emu_init()` (VRAM in SRAM if possible); YM2612 task and audio slots; volume keys and delayed NVS save; region (`apply_region`); `emu_load_game()`, `emu_reset()`, `emu_request_game()`; main loop `emu_task()` with frame skipping and `[stat]` logs |
| `emu.h` | Emulator API for `main.c`, the menu and the web server |
| `display.c` | ILI9341 init sequence, MADCTL rotation, `display_acquire()` / `display_submit()` (triple buffer), `send_frame()` with 3 DMA strips, `black_screen()` when the picture size changes, `display_blit()` (blocking, for the menu), backlight LEDC PWM, `display_test()` |
| `display.h` | `frame_t` (8-bit pixels + 256-colour palette), `FB_STRIDE`, `FRAME_COUNT`, display API |
| `audio.c` | I2S standard mode (Philips, 16-bit, 4 DMA buffers × 1/60 s), `audio_submit()` mixing YM + SN, resampler, Q15 volume gains, soft limiter, peaks |
| `audio.h` | Sample rates (53267 Hz emulated, 48000 Hz output), buffer length, volume/mute API |
| `input.c` | GPIO configuration, `input_read()` = buttons OR web pad 1, `input_read_p2()` = web pad 2 |
| `input.h` | Button bits `BTN_UP … BTN_START` (Gwenesis order), `BTN_MENU`, `BTN_MUTE` |
| `storage.c` | SD mount over SPI3 or SDMMC with diagnostics, or LittleFS mount (formats an empty partition), `storage_space()`, `storage_find_first_rom()`, `storage_load_rom()` (PSRAM, padded to 64 KB) |
| `storage.h` | Storage API |
| `settings.c` | `settings_defaults()`, `settings_load()` (per-key on top of defaults), `settings_save()` |
| `settings.h` | `settings_t`: volume, brightness, frameskip, wifi, region, lcd_test, mute, lang, last_rom |
| `menu.c` | Drawing into a frame buffer with an 8×12 font (UTF-8, Polish letters, ▲▼◀▶), `draw_list()`, `get_key()` with auto-repeat, screens: main menu, games, settings, information |
| `menu.h` | `menu_run()` – blocks until the player returns to the game |
| `menu_font.h` | Generated 8×12 bitmap font (DejaVu Sans Mono) with a code point table |
| `lang.h` | `LANG_STRINGS(X)` table: `X(ID, "polski", "english")` → `lang_str_t` enum; `T()`, `lang_code()`, `lang_from_code()` |
| `lang.c` | String table built from `lang.h`; language from `settings.lang` |
| `lang_pl.json`, `lang_en.json` | Web page strings (same keys in both); embedded in the firmware and served as `/lang.js` |
| `wifi.c` | `wifi_start()` / `wifi_stop()`, AP or STA mode, fallback task, `wifi_get_cfg()` / `wifi_save_cfg()` (NVS keys `wmode wssid wpass apssid appass`), `wifi_info()` |
| `wifi.h` | `wifi_cfg_t` and Wi-Fi API |
| `webpad.c` | HTTP server on core 0 and all routes (table below); per-phone pad state, so several phones are ORed per pad |
| `webpad.h` | `webpad_start()`, `webpad_buttons_pad()` |
| `webpad.html` | The single-page web app: home, pads (D-pad / analog stick, left-handed, full screen), game list with upload, Wi-Fi form |
| `log.h` | Log macros (see `board.h`) |
| `CMakeLists.txt` | Component sources, embedded files (`EMBED_TXTFILES`), required IDF components |

### Web server routes (`webpad.c`)
| Route | Method | Function |
|---|---|---|
| `/`, `/pad1`, `/pad2`, `/roms`, `/wifi` | GET | the same page `webpad.html`; the view is chosen from the address |
| `/lang.js` | GET | `L={...}` in the current language (`?set=pl|en` changes it) |
| `/ws` | WebSocket | 3 bytes `[pad 1/2, mask low, mask high]` on change and every 0.5 s |
| `/api/roms` | GET | JSON: running game, list `{n, s}`, card size and free space |
| `/api/run?name=` | POST | asks the emulator task to load the game (`emu_request_game`) |
| `/api/delete?name=` | POST | deletes a ROM (not the running one) |
| `/api/upload?name=` | POST | streams the request body to `<name>.part` in `/roms/md` and renames it when complete (max 4 MB, checks free space) |
| `/api/wifi` | GET / POST | reads / saves the Wi-Fi configuration (form fields `mode ssid pass`) |
| `/api/restart` | POST | saves settings and restarts the device |

### `components/gwenesis/` – emulator core (AGPL-3.0)
| Path | Purpose |
|---|---|
| `gwenesis.h` | Core includes used by the frontend |
| `CMakeLists.txt` | Builds the core with `RETRO_GO=1` (ROM buffer used in place, without a 4 MB copy) and `-O2` |
| `src/bus/gwenesis_bus.c/.h` | 68000 memory map: ROM, RAM, I/O, VDP, Z80 bus, `load_cartridge()`, region byte |
| `src/cpus/M68K/` | 68000 CPU (Musashi-based); instruction tables and cycle counts |
| `src/cpus/Z80/` | Z80 CPU (Marat Fayzullin); `Codes*.h` opcode tables |
| `src/sound/ym2612.c/.h` | YM2612 FM synthesis. **Changed for this project:** register log and core 0 offload (`GW_YM_OFFLOAD`, `ym_offload_*`), timer shadow, int16 clamp, large tables in PSRAM |
| `src/sound/gwenesis_sn76489.c/.h` | SN76489 PSG |
| `src/sound/z80inst.c/.h` | Z80 glue: Z80 RAM, bank register, access to the sound chips and the 68000 bus |
| `src/vdp/gwenesis_vdp_mem.c` | VDP ports, VRAM/CRAM/VSRAM, DMA, interrupts |
| `src/vdp/gwenesis_vdp_gfx.c` | Line renderer: planes A/B, window, sprites, priorities, into 8-bit indices |
| `src/vdp/gwenesis_vdp.h` | VDP registers and macros used by the frame loop |
| `src/io/gwenesis_io.c/.h` | Controller ports (3-button pads) |
| `src/savestate/gwenesis_savestate.c/.h` | Tagged save-state format; the frontend supplies the file functions |

---

## 4. Common changes
- **Different pins:** only `src/board.h`.
- **New menu string:** add a line `X(L_NEW, "polski", "english")` to `lang.h` and use `T(L_NEW)`.
- **New web string:** add the key to both `lang_pl.json` and `lang_en.json`. Use `data-t="key"` in HTML or `t('key')` in JavaScript.
- **New setting:** a field in `settings_t`, a `DEF_*` in `board.h`, a key in `settings_load/save`, an item in `settings_screen()` and its strings in `lang.h`.
- **New log group:** `#define LOG_X "x"` in `board.h` and a `LOGF_X` block in `log.h`.

<br>

---
---

<a id="polski"></a>

# Esp32s3_Genesis: opis kodu źródłowego

[English](#esp32s3_genesis-source-code-guide) | **Polski**

Ten plik opisuje program od strony programisty: moduły funkcjonalne, które zadania działają na którym rdzeniu i do czego służy każdy plik. Opis dla użytkownika (możliwości, podłączenie, kompilacja) jest w [README.md](README.md).

---

## 1. Architektura

```
                rdzeń 1 (CPU1)                             rdzeń 0 (CPU0)
 ┌──────────────────────────────────────┐   ┌──────────────────────────────────────────┐
 │ zadanie emu (prio 10)                │   │ zadanie display (prio 12)                │
 │  co klatkę: przyciski → 68000 + Z80 +│   │  klatka 8-bit → paski RGB565 → SPI DMA   │
 │  VDP linia po linii → dziennik YM    │   ├──────────────────────────────────────────┤
 │                                      │   │ zadanie ym2612 (prio 11)                 │
 │  bufor klatki (PSRAM) ───────────────┼──►│  odtwarza dziennik rejestrów → próbki →  │
 │  slot audio (dziennik YM + SN) ──────┼──►│  miks + resampling 53267→48000 Hz → I2S  │
 │                                      │   ├──────────────────────────────────────────┤
 │  menu_run() (po naciśnięciu MENU)    │   │ Wi-Fi, LwIP, serwer HTTP (pad, API)      │
 └──────────────────────────────────────┘   └──────────────────────────────────────────┘
```

- **Rdzeń 1** liczy tylko emulację (`emu_task`). 68000, Z80 i VDP są emulowane linia po linii (262 linie NTSC / 313 PAL na klatkę).
- **Rdzeń 0** robi resztę: syntezę YM2612, wysyłanie obrazu do LCD, Wi-Fi i serwer WWW.
- **Przeniesienie YM2612.** Rdzeń 1 nie liczy dźwięku FM. Zapisuje każdy zapis rejestru razem z numerem próbki (`(próbka<<16)|(adres<<8)|wartość`) i trzyma kopię timerów, żeby odczyty statusu były dokładne. Rdzeń 0 odtwarza ten dziennik i liczy próbki. Dwa sloty audio krążą przez kolejki FreeRTOS (`q_free` / `q_full`).
- **Taktowanie.** Emulator czeka na wolny slot audio. I2S zużywa 1/60 s próbek na klatkę, więc zegar I2S trzyma grę dokładnie w 60 Hz (50 Hz PAL).
- **Obraz.** VDP zapisuje 8-bitowe indeksy palety do jednego z trzech buforów klatki w PSRAM (potrójne buforowanie). Zadanie display przelicza po 8 linii na RGB565 (big-endian) do jednego z trzech pasków DMA w SRAM. Tylko pierwszy pasek ma komendę RAMWR, więc kolejne idą bez przerw.
- **Pomijanie klatek.** Emulator liczy, o ile jest spóźniony względem budżetu 16,6 ms (`lag_us`). Gdy jest spóźniony, nie rysuje, ale co najmniej co 4. klatkę rysuje zawsze. LCD dostaje około 30 kl/s.
- **Pamięć.** RAM 68000 (64 KB), RAM Z80, VRAM (64 KB) i paski DMA są w SRAM. ROM, bufory klatek, duże tablice YM2612 (`EXT_RAM_BSS_ATTR`) i bufory Wi-Fi/LwIP są w PSRAM.

---

## 2. Moduły funkcjonalne

| Moduł | Pliki | Za co odpowiada |
|---|---|---|
| Konfiguracja | `board.h` | Wszystkie piny, zegary SPI, domyślna sieć Wi-Fi, wartości domyślne `DEF_*`, grupy logów, przydział rdzeni i priorytetów |
| Start | `main.c` | Kolejność startu: NVS → ustawienia → przyciski → LCD (+test) → I2S → SD/ROM → emulator → Wi-Fi + serwer WWW |
| Klej emulatora | `emu.c`, `emu.h` | Pętla klatki Gwenesis, przyciski → pady, klawisze MENU / głośność / wyciszenie, pomijanie klatek, statystyki, zadanie YM2612, zapis stanu, wczytywanie gry i reset, region, gry wybrane na stronie WWW |
| Ekran | `display.c`, `display.h` | Inicjalizacja ILI9341, potrójne bufory klatek, konwersja 8-bit → RGB565, kolejkowane SPI DMA, podświetlenie PWM, `display_blit()` dla menu, test LCD |
| Dźwięk | `audio.c`, `audio.h` | I2S 48 kHz stereo, miks YM2612 + SN76489, resampling liniowy, tablica głośności (co 3,5 dB), miękki ogranicznik, wyciszenie, pomiar szczytów |
| Wejście | `input.c`, `input.h` | 9 przycisków GPIO z podciąganiem; dokłada pad 1 ze strony WWW, osobno pad 2 |
| Pamięć masowa | `storage.c`, `storage.h` | Miejsce na gry wybierane przez `STORAGE` w `board.h`: karta SD (SPI albo SDMMC) w `/sd` albo partycja LittleFS `storage` w `/flash`; szukanie ROM-ów, wolne miejsce, wczytywanie do PSRAM |
| Ustawienia | `settings.c`, `settings.h` | `settings_t` w NVS (przestrzeń `genesis`): każdy klucz czytany osobno na wartości domyślne `DEF_*` |
| Menu na ekranie | `menu.c`, `menu.h`, `menu_font.h` | Menu tekstowe 40×20: lista gier, zapis/odczyt stanu, reset, ustawienia, informacje; powtarzanie klawiszy |
| Języki | `lang.h`, `lang.c`, `lang_pl.json`, `lang_en.json` | Napisy `T(L_ID)` dla menu (tablica PL/EN) i słowniki JSON dla strony WWW |
| Wi-Fi | `wifi.c`, `wifi.h` | Tryb własnej sieci albo routera z powrotem do własnej sieci po 15 s; konfiguracja w NVS (albo `wifi.txt` w głównym katalogu pamięci) |
| Serwer WWW | `webpad.c`, `webpad.h`, `webpad.html` | HTTP + WebSocket: pady, lista gier, strona Wi-Fi, `/lang.js`, API dla ROM-ów i Wi-Fi |
| Logi | `log.h` | Makra `LOGF_<GRUPA>()` włączane przez `#define LOG_<GRUPA>` w `board.h`; `LOGE`/`LOGW` zależne od `LOG_ERRORS` |
| Rdzeń emulatora | `components/gwenesis/` | Gwenesis: 68000, Z80, VDP, YM2612, SN76489, magistrala, wejście/wyjście, zapis stanu |

---

## 3. Pliki

### Katalog główny
| Plik | Do czego służy |
|---|---|
| `platformio.ini` | Środowisko PlatformIO `esp32s3_genesis`: ESP-IDF, flash 16 MB QIO, partycje, system plików LittleFS, wbudowane pliki strony, monitor 115200 |
| `CMakeLists.txt` | Plik projektu ESP-IDF |
| `sdkconfig.defaults` | PSRAM octal 80 MHz, XIP z PSRAM, CPU 240 MHz, cache danych 64 KB, tick FreeRTOS 1 kHz, Wi-Fi/LwIP w PSRAM z mniejszą liczbą buforów, Wi-Fi/LwIP na rdzeniu 0, WebSocket, długie nazwy plików FAT |
| `partitions.csv` | `nvs` 24 KB, `phy_init`, program `factory` 3 MB, `storage` LittleFS około 13 MB (gry przy `STORAGE_FLASH`) |
| `scripts/littlefs_image.py` | Skrypt PlatformIO: buduje obraz `uploadfs` z `data/` przez littlefs-python (długie nazwy plików) |
| `data/roms/md/` | Gry wgrywane do flash poleceniem `pio run -t uploadfs` |
| `components/esp_littlefs/` | LittleFS dla ESP-IDF (joltwallet/esp_littlefs 1.23.4, tylko pliki potrzebne do kompilacji) |
| `README.md` | Dokumentacja dla użytkownika |
| `SOURCE.md` | Ten plik |
| `docs/` | Zrzuty ekranu do README (menu wygenerowane z `menu.c`, strony WWW w przeglądarce wielkości telefonu) |

### `src/` – aplikacja
| Plik | Do czego służy |
|---|---|
| `board.h` | Konfiguracja sprzętu i kompilacji. Sekcje: LCD, SD (SPI/SDMMC), I2S, przyciski, Wi-Fi, **wartości domyślne** (`DEF_VOLUME`, `DEF_BRIGHTNESS`, `DEF_FRAMESKIP`, `DEF_WIFI`, `DEF_REGION`, `DEF_LCD_TEST`, `DEF_MUTE`, `DEF_LANG`), **logi** (`LOG_SYS`, `LOG_SETTINGS`, `LOG_SD`, `LOG_EMU`, `LOG_SOUND`, `LOG_LCD`, `LOG_INPUT`, `LOG_MENU`, `LOG_WIFI`, `LOG_WEBPAD`, `LOG_STAT`, `LOG_INTERVAL_MS`, `LOG_ERRORS`), rdzenie i priorytety |
| `main.c` | `app_main()`: kolejność startu, awaryjne włączenie Wi-Fi (MENU przy starcie), test LCD, wybór gry według `settings.boot_mode`: *ostatnia gra* (ostatnia → pierwsza z `/roms/md`) albo *wybór gry*; bez ROM-u `emu_init(NULL)`, a zadanie emulatora otwiera menu (lista gier albo ekran „Brak gier”), aż gra zostanie wybrana, `halt()` z komunikatem |
| `emu.c` | Symbole wymagane przez Gwenesis; zapis stanu do pliku (`saveGwenesisState*`); `emu_init()` (VRAM w SRAM, jeśli się da); zadanie YM2612 i sloty audio; klawisze głośności i opóźniony zapis do NVS; region (`apply_region`); `emu_load_game()`, `emu_reset()`, `emu_request_game()`; główna pętla `emu_task()` z pomijaniem klatek i logami `[stat]` |
| `emu.h` | API emulatora dla `main.c`, menu i serwera WWW |
| `display.c` | Sekwencja startowa ILI9341, obrót MADCTL, `display_acquire()` / `display_submit()` (potrójny bufor), `send_frame()` z 3 paskami DMA, `black_screen()` przy zmianie rozmiaru obrazu, `display_blit()` (blokujące, dla menu), PWM podświetlenia (LEDC), `display_test()` |
| `display.h` | `frame_t` (piksele 8-bit + paleta 256 kolorów), `FB_STRIDE`, `FRAME_COUNT`, API ekranu |
| `audio.c` | I2S w trybie standard (Philips, 16 bit, 4 bufory DMA × 1/60 s), `audio_submit()` miksujące YM + SN, resampler, wzmocnienia Q15, miękki ogranicznik, szczyty |
| `audio.h` | Częstotliwości (53267 Hz emulacja, 48000 Hz wyjście), długość bufora, API głośności i wyciszenia |
| `input.c` | Konfiguracja GPIO, `input_read()` = przyciski OR pad 1 z WWW, `input_read_p2()` = pad 2 z WWW |
| `input.h` | Bity przycisków `BTN_UP … BTN_START` (kolejność Gwenesis), `BTN_MENU`, `BTN_MUTE` |
| `storage.c` | Montowanie SD przez SPI3 albo SDMMC z diagnostyką albo montowanie LittleFS (formatuje pustą partycję), `storage_space()`, `storage_find_first_rom()`, `storage_load_rom()` (PSRAM, dopełnione do 64 KB) |
| `storage.h` | API pamięci masowej |
| `settings.c` | `settings_defaults()`, `settings_load()` (każdy klucz osobno na wartości domyślne), `settings_save()` |
| `settings.h` | `settings_t`: volume, brightness, frameskip, wifi, region, lcd_test, mute, lang, last_rom |
| `menu.c` | Rysowanie do bufora klatki czcionką 8×12 (UTF-8, polskie litery, ▲▼◀▶), `draw_list()`, `get_key()` z powtarzaniem, ekrany: menu główne, gry, ustawienia, informacje |
| `menu.h` | `menu_run()` – blokuje do powrotu do gry |
| `menu_font.h` | Wygenerowana czcionka bitmapowa 8×12 (DejaVu Sans Mono) z tablicą kodów znaków |
| `lang.h` | Tablica `LANG_STRINGS(X)`: `X(ID, "polski", "english")` → enum `lang_str_t`; `T()`, `lang_code()`, `lang_from_code()` |
| `lang.c` | Tablica napisów zbudowana z `lang.h`; język z `settings.lang` |
| `lang_pl.json`, `lang_en.json` | Napisy strony WWW (te same klucze w obu); wbudowane w program i podawane jako `/lang.js` |
| `wifi.c` | `wifi_start()` / `wifi_stop()`, tryb AP albo STA, zadanie powrotu do AP, `wifi_get_cfg()` / `wifi_save_cfg()` (klucze NVS `wmode wssid wpass apssid appass`), `wifi_info()` |
| `wifi.h` | `wifi_cfg_t` i API Wi-Fi |
| `webpad.c` | Serwer HTTP na rdzeniu 0 i wszystkie adresy (tabela niżej); osobny stan pada dla każdego telefonu, więc kilka telefonów na jednym padzie się sumuje |
| `webpad.h` | `webpad_start()`, `webpad_buttons_pad()` |
| `webpad.html` | Cała strona w jednym pliku: start, pady (krzyżak / gałka, leworęczny, pełny ekran), lista gier z wgrywaniem, formularz Wi-Fi |
| `log.h` | Makra logów (patrz `board.h`) |
| `CMakeLists.txt` | Źródła komponentu, wbudowane pliki (`EMBED_TXTFILES`), wymagane komponenty IDF |

### Adresy serwera WWW (`webpad.c`)
| Adres | Metoda | Działanie |
|---|---|---|
| `/`, `/pad1`, `/pad2`, `/roms`, `/wifi` | GET | ta sama strona `webpad.html`; widok wybiera się z adresu |
| `/lang.js` | GET | `L={...}` w bieżącym języku (`?set=pl|en` go zmienia) |
| `/ws` | WebSocket | 3 bajty `[pad 1/2, maska młodsza, maska starsza]` przy zmianie i co 0,5 s |
| `/api/roms` | GET | JSON: uruchomiona gra, lista `{n, s}`, rozmiar karty i wolne miejsce |
| `/api/run?name=` | POST | prosi zadanie emulatora o wczytanie gry (`emu_request_game`) |
| `/api/delete?name=` | POST | usuwa ROM (oprócz uruchomionego) |
| `/api/upload?name=` | POST | zapisuje treść żądania do `<nazwa>.part` w `/roms/md` i po końcu zmienia nazwę (maks. 4 MB, sprawdza wolne miejsce) |
| `/api/wifi` | GET / POST | odczyt / zapis konfiguracji Wi-Fi (pola formularza `mode ssid pass`) |
| `/api/restart` | POST | zapisuje ustawienia i restartuje urządzenie |

### `components/gwenesis/` – rdzeń emulatora (AGPL-3.0)
| Ścieżka | Do czego służy |
|---|---|
| `gwenesis.h` | Nagłówki rdzenia używane przez frontend |
| `CMakeLists.txt` | Buduje rdzeń z `RETRO_GO=1` (bufor ROM używany w miejscu, bez kopii 4 MB) i `-O2` |
| `src/bus/gwenesis_bus.c/.h` | Mapa pamięci 68000: ROM, RAM, I/O, VDP, magistrala Z80, `load_cartridge()`, bajt regionu |
| `src/cpus/M68K/` | Procesor 68000 (oparty na Musashi); tablice instrukcji i cykli |
| `src/cpus/Z80/` | Procesor Z80 (Marat Fayzullin); tablice rozkazów `Codes*.h` |
| `src/sound/ym2612.c/.h` | Synteza FM YM2612. **Zmienione w tym projekcie:** dziennik rejestrów i liczenie na rdzeniu 0 (`GW_YM_OFFLOAD`, `ym_offload_*`), kopia timerów, przycinanie do int16, duże tablice w PSRAM |
| `src/sound/gwenesis_sn76489.c/.h` | PSG SN76489 |
| `src/sound/z80inst.c/.h` | Klej Z80: RAM Z80, rejestr banku, dostęp do układów dźwięku i magistrali 68000 |
| `src/vdp/gwenesis_vdp_mem.c` | Porty VDP, VRAM/CRAM/VSRAM, DMA, przerwania |
| `src/vdp/gwenesis_vdp_gfx.c` | Rysowanie linii: plany A/B, okno, sprite'y, priorytety, do indeksów 8-bit |
| `src/vdp/gwenesis_vdp.h` | Rejestry VDP i makra używane przez pętlę klatki |
| `src/io/gwenesis_io.c/.h` | Porty kontrolerów (pady 3-przyciskowe) |
| `src/savestate/gwenesis_savestate.c/.h` | Format zapisu stanu z etykietami; funkcje plikowe dostarcza frontend |

---

## 4. Typowe zmiany
- **Inne piny:** tylko `src/board.h`.
- **Nowy napis w menu:** dopisz linię `X(L_NOWY, "polski", "english")` w `lang.h` i użyj `T(L_NOWY)`.
- **Nowy napis na stronie:** dodaj klucz do `lang_pl.json` i `lang_en.json`. W HTML użyj `data-t="klucz"`, w JavaScript `t('klucz')`.
- **Nowe ustawienie:** pole w `settings_t`, `DEF_*` w `board.h`, klucz w `settings_load/save`, pozycja w `settings_screen()` i napisy w `lang.h`.
- **Nowa grupa logów:** `#define LOG_X "x"` w `board.h` i blok `LOGF_X` w `log.h`.
