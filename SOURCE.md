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
| Languages | `lang.h`, `lang.c`, `lang_xx.json` | `T(L_ID)` strings for the menu and web server errors (table of 7 languages: PL, EN, ES, FR, DE, CS, RU) and JSON dictionaries for the web page |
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
| `board.h` | Hardware and build-time configuration. Sections: LCD, SD (SPI/SDMMC), I2S, buttons, Wi-Fi, **defaults** (`DEF_VOLUME`, `DEF_BRIGHTNESS`, `DEF_FRAMESKIP`, `DEF_WIFI`, `DEF_REGION`, `DEF_LCD_TEST`, `DEF_MUTE`, `DEF_LANG`, `DEF_PAD_*`), **logs** (`LOG_SYS`, `LOG_SETTINGS`, `LOG_SD`, `LOG_EMU`, `LOG_SOUND`, `LOG_LCD`, `LOG_INPUT`, `LOG_MENU`, `LOG_WIFI`, `LOG_WEBPAD`, `LOG_STAT`, `LOG_INTERVAL_MS`, `LOG_ERRORS`), cores and priorities |
| `main.c` | `app_main()`: start-up order, emergency Wi-Fi on (MENU held), LCD test, choosing the game by `settings.boot_mode`: *last game* (last → first in `/roms/md`) or *choose game*; after a panic or watchdog reset (`esp_reset_reason()`) the last game is not started, which prevents a restart loop; without a ROM `emu_init(NULL)` and the emulator task opens the menu (game list or the "no games" screen) until a game is chosen, `halt()` with a message |
| `emu.c` | Frontend symbols required by Gwenesis; save state I/O (`saveGwenesisState*`); `emu_init()` (VRAM in SRAM if possible); YM2612 task and audio slots; volume keys and delayed NVS save; region (`apply_region`); `emu_load_game()`, `emu_reset()`, `emu_request_game()`; main loop `emu_task()` with frame skipping and `[stat]` logs |
| `emu.h` | Emulator API for `main.c`, the menu and the web server |
| `display.c` | ILI9341 init sequence, MADCTL rotation, `display_acquire()` / `display_submit()` (triple buffer), `send_frame()` with 3 DMA strips, `black_screen()` when the picture size changes, `display_blit()` (blocking, for the menu), backlight LEDC PWM, `display_test()` |
| `display.h` | `frame_t` (8-bit pixels + 256-colour palette), `FB_STRIDE`, `FRAME_COUNT`, display API |
| `audio.c` | I2S standard mode (Philips, 16-bit, 4 DMA buffers × 1/60 s), `audio_submit()` mixing YM + SN, resampler, Q15 volume gains, soft limiter, peaks |
| `audio.h` | Sample rates (53267 Hz emulated, 48000 Hz output), buffer length, volume/mute API |
| `input.c` | GPIO configuration, `input_read()` = buttons OR web pad 1, `input_read_p2()` = web pad 2, `input_game()` = stick tilt turned into 2-frame presses (called once per frame and player) |
| `input.h` | Button bits `BTN_UP … BTN_START` (Gwenesis order), `BTN_MENU`, `BTN_MUTE` |
| `storage.c` | SD mount over SPI3 or SDMMC with diagnostics, or LittleFS mount (formats an empty partition), `storage_space()`, `storage_find_first_rom()`, `storage_load_rom()` (PSRAM, padded to 64 KB) |
| `storage.h` | Storage API |
| `settings.c` | `settings_defaults()`, `settings_load()` (per-key on top of defaults), `settings_save()` |
| `settings.h` | `settings_t`: volume, brightness, frameskip, wifi, region, lcd_test, mute, lang, last_rom, `pad[2]` (`pad_cfg_t`: sens_x, sens_y, analog, lefty) |
| `menu.c` | Drawing into a frame buffer with an 8×12 font (UTF-8, accented and Cyrillic letters, ▲▼◀▶), `draw_list()`, `get_key()` with auto-repeat, screens: main menu, games, settings, information |
| `menu.h` | `menu_run()` – blocks until the player returns to the game |
| `menu_font.h` | Generated 8×12 bitmap font (DejaVu Sans Mono) with a code point table |
| `lang.h` | `LANG_STRINGS(X)` table: `X(ID, "pl", "en", "es", "fr", "de", "cs", "ru")` → `lang_str_t` enum; `T()`, `lang_code()`, `lang_from_code()` |
| `lang.c` | String table built from `lang.h`; language from `settings.lang` |
| `lang_xx.json` (`pl en es fr de cs ru`) | Web page strings (same keys in every file); embedded in the firmware and served as `/lang.js` |
| `wifi.c` | `wifi_start()` / `wifi_stop()`, AP or STA mode, fallback task, `wifi_get_cfg()` / `wifi_save_cfg()` (NVS keys `wmode wssid wpass apssid appass`), `wifi_info()` |
| `wifi.h` | `wifi_cfg_t` and Wi-Fi API |
| `webpad.c` | HTTP server on core 0 and all routes (table below); per-phone pad state, so several phones are ORed per pad |
| `webpad.h` | `webpad_start()`, `webpad_buttons_pad()` |
| `webpad.html` | The single-page web app: home, pads (D-pad / analog stick, left-handed, full screen), pad settings, game list with upload, Wi-Fi form |
| `log.h` | Log macros (see `board.h`) |
| `CMakeLists.txt` | Component sources, embedded files (`EMBED_TXTFILES`), required IDF components |

### Web server routes (`webpad.c`)
| Route | Method | Function |
|---|---|---|
| `/`, `/pad1`, `/pad2`, `/roms`, `/wifi`, `/settings` | GET | the same page `webpad.html`; the view is chosen from the address |
| `/lang.js` | GET | `L={...}` in the current language (`?set=en` changes it: `pl en es fr de cs ru`) |
| `/ws` | WebSocket | 5 bytes `[pad 1/2, mask low, mask high, directions held only by the stick, tilt 0–100]` on change and every 0.5 s |
| `/api/roms` | GET | JSON: running game, list `{n, s}`, card size and free space |
| `/api/run?name=` | POST | asks the emulator task to load the game (`emu_request_game`) |
| `/api/delete?name=` | POST | deletes a ROM (not the running one) |
| `/api/upload?name=` | POST | streams the request body to `<name>.part` in `/roms/md` and renames it when complete (max 4 MB, checks free space) |
| `/api/wifi` | GET / POST | reads / saves the Wi-Fi configuration (form fields `mode ssid pass`); GET never returns the passwords |
| `/api/pad?pad=1\|2` | GET / POST | reads / saves the settings of one pad (form fields `x y analog lefty`, or `reset=1` for the defaults); NVS keys `p1x p1y p1an p1left`, `p2…` |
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
- **New menu string:** add a line `X(L_NEW, "pl", "en", "es", "fr", "de", "cs", "ru")` to `lang.h` and use `T(L_NEW)`.
- **New web string:** add the key to every `lang_xx.json`. Use `data-t="key"` in HTML or `t('key')` in JavaScript.
- **New language:** a number at the end of the `LANG_xx` enum and a new column in `lang.h`, the code in `lang.c`, a `lang_xx.json` listed in `src/CMakeLists.txt`, `platformio.ini` and `lang_files` in `webpad.c`, and any missing letters in `menu_font.h`.
- **New setting:** a field in `settings_t`, a `DEF_*` in `board.h`, a key in `settings_load/save`, an item in `settings_screen()` and its strings in `lang.h`.
- **New log group:** `#define LOG_X "x"` in `board.h` and a `LOGF_X` block in `log.h`.

## 5. Changes in the Gwenesis library
`components/gwenesis/` is the Gwenesis emulator core by bzhxx ([github.com/bzhxx/gwenesis](https://github.com/bzhxx/gwenesis), commit `168e466`). It was taken from the copy in [ducalex/retro-go](https://github.com/ducalex/retro-go) (`gwenesis/components/gwenesis`). The table compares the three versions of the library. Files not listed are identical to the original. The stray `src/cpus/Z80/Z80.o` from the original was not copied.

| File and place | Change | Origin |
|---|---|---|
| `src/bus/gwenesis_bus.c`: `ROM_DATA` | A pointer instead of a fixed `ROM_DATA[MAX_ROM_SIZE]` array. | retro-go |
| `src/bus/gwenesis_bus.c`: `load_cartridge()` | With `RETRO_GO` defined, the ROM buffer given by the frontend is used in place and not copied, which saves up to 4 MB of PSRAM. Without it the buffer is copied into a `realloc` area aligned to 64 KB. The old `memset` of the ROM area is gone. | retro-go |
| `src/bus/gwenesis_bus.c`: `load_cartridge()` | De-interleaving of `.smd` files with a 512-byte header. | retro-go |
| `src/cpus/M68K/m68k.h` | `extern unsigned char *ROM_DATA;` matches the pointer above. | retro-go |
| `src/vdp/gwenesis_vdp_mem.c`: `VRAM` | A pointer instead of a fixed 64 KB array, so the frontend allocates VRAM (`emu_init()` puts it in SRAM, or in PSRAM as a fallback). | retro-go |
| `src/vdp/gwenesis_vdp_gfx.c` | `<stdint.h>` instead of its own `typedef`s, and `extern unsigned char *VRAM`. | retro-go |
| `src/vdp/gwenesis_vdp_gfx.c`: `gwenesis_vdp_render_line()` | Writes 8-bit colour indices (CRAM number) into the frame buffer instead of RGB565. The palette is converted once per frame (`emu.c`, `CRAM565`). The code for the Game & Watch targets (`GNW_TARGET_*`) and the H32→H40 upscaling (`blit_4to5_line`, commented out) were removed. A 256-pixel game is drawn 256 wide and centred by `display.c`. In highlight/shadow mode the index of the plane is written without the lighter or darker shade, so that effect is not shown. | retro-go |
| `src/sound/ym2612.c`: start of the file | `GW_EXT_RAM`, `GW_PROF_*` and `GW_YM_OFFLOAD` macros, active with `ESP_PLATFORM`. | this project |
| `src/sound/ym2612.c`: `tl_tab`, `lfo_pm_table` | Marked `GW_EXT_RAM` (`EXT_RAM_BSS_ATTR`), so they live in PSRAM and SRAM stays free for Wi-Fi. `tl_tab` alone is 26 KB. | this project |
| `src/sound/ym2612.c`: `YM2612Update()` | The sum of the channels is clamped to int16 instead of wrapping around, so loud passages no longer crackle. | this project |
| `src/sound/ym2612.c`: `ym_reg_write()` | The register write without time sync, split out of `YM2612Write()` and shared by both modes. Only comments were dropped. | this project |
| `src/sound/ym2612.c`: `#if GW_YM_OFFLOAD` block | New: `ym_offload_set_log()`, `ym_offload_log_count()`, `ym_offload_sync_timers()`, `ym_offload_render()` and offload versions of `ym2612_run()`, `YM2612Write()` and `YM2612Read()`. Core 1 logs register writes with their sample number and keeps its own copy of timers A/B and the status. Core 0 replays the log on the full chip. `ym_log_overflow` reports a full log. The original functions stay in the `#else` branch (PC build). | this project |
| `src/sound/ym2612.h` | Declarations of the `ym_offload_*` functions and `ym_log_overflow`. | this project |
| `src/sound/ym2612.c`, `ym2612.h` | Line endings changed from CRLF to LF. | this project |
| `CMakeLists.txt` (component) | Rewritten for plain ESP-IDF (`idf_component_register`, no `retro-go` component). Defines `RETRO_GO=1` and sets `-O2 -w -std=gnu17`. | this project |
| `src/cpus/M68K/m68kcpu.c`: `TABLES_FULL` | Defined at the top of the file, which selects the full 68000 tables `m68ki_instruction_jump_table_full.h` and `m68ki_cycles_full.h` (65536 entries) instead of the short ones, which end at opcode 0xEFBF. With the short tables an opcode from 0xEFC0 to 0xFFFF (line F) read a function pointer past the end of the table and the CPU jumped to a random address (Guru Meditation, `PC 0x54545454`). Now such an opcode raises the line-F exception, as on a real 68000. The files were already in the original, only this define is new. It sits in the source file and not in `CMakeLists.txt`, because a changed compiler flag is not picked up by an existing build. Costs about 20 KB of flash. | this project |
| `src/cpus/M68K/m68kcpu.c`: `m68k_log_trap()`, `m68kops.h`: `m68k_op_1010()`, `m68k_op_1111()`, `m68k_op_illegal()` | The first 8 illegal, line-A and line-F opcodes are printed on the console (`[m68k] line F: opcode F123 at 01A2B4`). A game that runs into one usually stops in its exception handler with a black screen, and this log shows why. | this project |
| `src/sound/z80inst.c`: `z80_write_ctrl()` | The Z80 starts from address 0 only when a reset really ends. Before, every write of 1 to `0xA11200` restarted it. The sound drivers of SGDK games write that value in every turn of the loop that waits for the Z80, so the game waited forever with a black screen, or had no sound. | this project |
| `src/cpus/Z80/Z80.c`: `OpZ80()` | `Z80_RAM` is declared as one pointer to 8 KB, not as a table of pages. RAM and its mirror (below 0x4000) are read directly, all other addresses through `RdZ80()`. Before, code, arguments and stack data at 0x2000 and above (RAM mirror, ROM bank) were read from a random address. Needed together with the change above. | this project |
| `src/cpus/M68K/m68k.h`: `FETCH8ROM()`, `FETCH16ROM()`, `FETCH32ROM()` | Inline functions instead of macros. They mask the address to 24 bits, like the 68000 bus, and return `0xFF` bytes past the end of the game. Before, a program counter with higher bits set (`0x600007FC` in ASCII War) or a read past the ROM (for example a check for save RAM at 0x200001) went outside the ROM buffer. | this project |
| `src/cpus/M68K/m68k.h`: `m68k_read_pcrelative_*` | Data relative to the program counter is read from RAM when the code runs in RAM. Before, it was always read from ROM. | this project |
| `src/bus/gwenesis_bus.c`: `ROM_SIZE` | New variable with the size of the game, set in `load_cartridge()` and used by `FETCHxxROM()`. | this project |
| `src/bus/gwenesis_bus.c`: `M68K_RAM`, `<stdlib.h>` | The array is 4 bytes longer, because a 32-bit access at the last address reaches past its end. Added the missing header for `malloc()`. | this project |
| `src/sound/ym2612.c`: `gwenesis_ym2612_load_state()` | After loading, the pointers inside the chip structure (`DT`, `connect1`–`connect4`, `mem_connect`) are set again from the saved registers. Before, a state saved by another firmware version brought back old addresses. | this project |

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
| Języki | `lang.h`, `lang.c`, `lang_xx.json` | Napisy `T(L_ID)` dla menu i błędów serwera WWW (tablica 7 języków: PL, EN, ES, FR, DE, CS, RU) i słowniki JSON dla strony WWW |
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
| `board.h` | Konfiguracja sprzętu i kompilacji. Sekcje: LCD, SD (SPI/SDMMC), I2S, przyciski, Wi-Fi, **wartości domyślne** (`DEF_VOLUME`, `DEF_BRIGHTNESS`, `DEF_FRAMESKIP`, `DEF_WIFI`, `DEF_REGION`, `DEF_LCD_TEST`, `DEF_MUTE`, `DEF_LANG`, `DEF_PAD_*`), **logi** (`LOG_SYS`, `LOG_SETTINGS`, `LOG_SD`, `LOG_EMU`, `LOG_SOUND`, `LOG_LCD`, `LOG_INPUT`, `LOG_MENU`, `LOG_WIFI`, `LOG_WEBPAD`, `LOG_STAT`, `LOG_INTERVAL_MS`, `LOG_ERRORS`), rdzenie i priorytety |
| `main.c` | `app_main()`: kolejność startu, awaryjne włączenie Wi-Fi (MENU przy starcie), test LCD, wybór gry według `settings.boot_mode`: *ostatnia gra* (ostatnia → pierwsza z `/roms/md`) albo *wybór gry*; po resecie z powodu awarii lub watchdoga (`esp_reset_reason()`) ostatnia gra nie startuje, co zapobiega pętli restartów; bez ROM-u `emu_init(NULL)`, a zadanie emulatora otwiera menu (lista gier albo ekran „Brak gier”), aż gra zostanie wybrana, `halt()` z komunikatem |
| `emu.c` | Symbole wymagane przez Gwenesis; zapis stanu do pliku (`saveGwenesisState*`); `emu_init()` (VRAM w SRAM, jeśli się da); zadanie YM2612 i sloty audio; klawisze głośności i opóźniony zapis do NVS; region (`apply_region`); `emu_load_game()`, `emu_reset()`, `emu_request_game()`; główna pętla `emu_task()` z pomijaniem klatek i logami `[stat]` |
| `emu.h` | API emulatora dla `main.c`, menu i serwera WWW |
| `display.c` | Sekwencja startowa ILI9341, obrót MADCTL, `display_acquire()` / `display_submit()` (potrójny bufor), `send_frame()` z 3 paskami DMA, `black_screen()` przy zmianie rozmiaru obrazu, `display_blit()` (blokujące, dla menu), PWM podświetlenia (LEDC), `display_test()` |
| `display.h` | `frame_t` (piksele 8-bit + paleta 256 kolorów), `FB_STRIDE`, `FRAME_COUNT`, API ekranu |
| `audio.c` | I2S w trybie standard (Philips, 16 bit, 4 bufory DMA × 1/60 s), `audio_submit()` miksujące YM + SN, resampler, wzmocnienia Q15, miękki ogranicznik, szczyty |
| `audio.h` | Częstotliwości (53267 Hz emulacja, 48000 Hz wyjście), długość bufora, API głośności i wyciszenia |
| `input.c` | Konfiguracja GPIO, `input_read()` = przyciski OR pad 1 z WWW, `input_read_p2()` = pad 2 z WWW, `input_game()` = wychylenie gałki zamienione na wciśnięcia po 2 klatki (raz na klatkę i gracza) |
| `input.h` | Bity przycisków `BTN_UP … BTN_START` (kolejność Gwenesis), `BTN_MENU`, `BTN_MUTE` |
| `storage.c` | Montowanie SD przez SPI3 albo SDMMC z diagnostyką albo montowanie LittleFS (formatuje pustą partycję), `storage_space()`, `storage_find_first_rom()`, `storage_load_rom()` (PSRAM, dopełnione do 64 KB) |
| `storage.h` | API pamięci masowej |
| `settings.c` | `settings_defaults()`, `settings_load()` (każdy klucz osobno na wartości domyślne), `settings_save()` |
| `settings.h` | `settings_t`: volume, brightness, frameskip, wifi, region, lcd_test, mute, lang, last_rom, `pad[2]` (`pad_cfg_t`: sens_x, sens_y, analog, lefty) |
| `menu.c` | Rysowanie do bufora klatki czcionką 8×12 (UTF-8, litery ze znakami i cyrylica, ▲▼◀▶), `draw_list()`, `get_key()` z powtarzaniem, ekrany: menu główne, gry, ustawienia, informacje |
| `menu.h` | `menu_run()` – blokuje do powrotu do gry |
| `menu_font.h` | Wygenerowana czcionka bitmapowa 8×12 (DejaVu Sans Mono) z tablicą kodów znaków |
| `lang.h` | Tablica `LANG_STRINGS(X)`: `X(ID, "pl", "en", "es", "fr", "de", "cs", "ru")` → enum `lang_str_t`; `T()`, `lang_code()`, `lang_from_code()` |
| `lang.c` | Tablica napisów zbudowana z `lang.h`; język z `settings.lang` |
| `lang_xx.json` (`pl en es fr de cs ru`) | Napisy strony WWW (te same klucze w każdym pliku); wbudowane w program i podawane jako `/lang.js` |
| `wifi.c` | `wifi_start()` / `wifi_stop()`, tryb AP albo STA, zadanie powrotu do AP, `wifi_get_cfg()` / `wifi_save_cfg()` (klucze NVS `wmode wssid wpass apssid appass`), `wifi_info()` |
| `wifi.h` | `wifi_cfg_t` i API Wi-Fi |
| `webpad.c` | Serwer HTTP na rdzeniu 0 i wszystkie adresy (tabela niżej); osobny stan pada dla każdego telefonu, więc kilka telefonów na jednym padzie się sumuje |
| `webpad.h` | `webpad_start()`, `webpad_buttons_pad()` |
| `webpad.html` | Cała strona w jednym pliku: start, pady (krzyżak / gałka, leworęczny, pełny ekran), ustawienia padów, lista gier z wgrywaniem, formularz Wi-Fi |
| `log.h` | Makra logów (patrz `board.h`) |
| `CMakeLists.txt` | Źródła komponentu, wbudowane pliki (`EMBED_TXTFILES`), wymagane komponenty IDF |

### Adresy serwera WWW (`webpad.c`)
| Adres | Metoda | Działanie |
|---|---|---|
| `/`, `/pad1`, `/pad2`, `/roms`, `/wifi`, `/settings` | GET | ta sama strona `webpad.html`; widok wybiera się z adresu |
| `/lang.js` | GET | `L={...}` w bieżącym języku (`?set=en` go zmienia: `pl en es fr de cs ru`) |
| `/ws` | WebSocket | 5 bajtów `[pad 1/2, maska młodsza, maska starsza, kierunki tylko z gałki, wychylenie 0–100]` przy zmianie i co 0,5 s |
| `/api/roms` | GET | JSON: uruchomiona gra, lista `{n, s}`, rozmiar karty i wolne miejsce |
| `/api/run?name=` | POST | prosi zadanie emulatora o wczytanie gry (`emu_request_game`) |
| `/api/delete?name=` | POST | usuwa ROM (oprócz uruchomionego) |
| `/api/upload?name=` | POST | zapisuje treść żądania do `<nazwa>.part` w `/roms/md` i po końcu zmienia nazwę (maks. 4 MB, sprawdza wolne miejsce) |
| `/api/wifi` | GET / POST | odczyt / zapis konfiguracji Wi-Fi (pola formularza `mode ssid pass`); GET nigdy nie zwraca haseł |
| `/api/pad?pad=1\|2` | GET / POST | odczyt / zapis ustawień jednego pada (pola `x y analog lefty` albo `reset=1` dla domyślnych); klucze NVS `p1x p1y p1an p1left`, `p2…` |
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
- **Nowy napis w menu:** dopisz linię `X(L_NOWY, "pl", "en", "es", "fr", "de", "cs", "ru")` w `lang.h` i użyj `T(L_NOWY)`.
- **Nowy napis na stronie:** dodaj klucz do każdego `lang_xx.json`. W HTML użyj `data-t="klucz"`, w JavaScript `t('klucz')`.
- **Nowy język:** numer na końcu enum `LANG_xx` i nowa kolumna w `lang.h`, kod w `lang.c`, plik `lang_xx.json` dopisany w `src/CMakeLists.txt`, `platformio.ini` i `lang_files` w `webpad.c` oraz brakujące litery w `menu_font.h`.
- **Nowe ustawienie:** pole w `settings_t`, `DEF_*` w `board.h`, klucz w `settings_load/save`, pozycja w `settings_screen()` i napisy w `lang.h`.
- **Nowa grupa logów:** `#define LOG_X "x"` w `board.h` i blok `LOGF_X` w `log.h`.

## 5. Zmiany w bibliotece Gwenesis
`components/gwenesis/` to rdzeń emulatora Gwenesis autorstwa bzhxx ([github.com/bzhxx/gwenesis](https://github.com/bzhxx/gwenesis), commit `168e466`). Wzięto go z kopii w [ducalex/retro-go](https://github.com/ducalex/retro-go) (`gwenesis/components/gwenesis`). Tabela porównuje te trzy wersje biblioteki. Pliki, których tu nie ma, są takie same jak w oryginale. Zbędnego pliku `src/cpus/Z80/Z80.o` z oryginału nie skopiowano.

| Plik i miejsce | Zmiana | Pochodzenie |
|---|---|---|
| `src/bus/gwenesis_bus.c`: `ROM_DATA` | Wskaźnik zamiast stałej tablicy `ROM_DATA[MAX_ROM_SIZE]`. | retro-go |
| `src/bus/gwenesis_bus.c`: `load_cartridge()` | Przy zdefiniowanym `RETRO_GO` bufor ROM od frontendu jest używany na miejscu, bez kopiowania, co oszczędza do 4 MB PSRAM. Bez niego bufor jest kopiowany do obszaru z `realloc`, wyrównanego do 64 KB. Usunięto dawne `memset` obszaru ROM. | retro-go |
| `src/bus/gwenesis_bus.c`: `load_cartridge()` | Rozplatanie (de-interleave) plików `.smd` z 512-bajtowym nagłówkiem. | retro-go |
| `src/cpus/M68K/m68k.h` | `extern unsigned char *ROM_DATA;`, zgodnie ze wskaźnikiem powyżej. | retro-go |
| `src/vdp/gwenesis_vdp_mem.c`: `VRAM` | Wskaźnik zamiast stałej tablicy 64 KB, więc VRAM przydziela frontend (`emu_init()` daje ją do SRAM, a awaryjnie do PSRAM). | retro-go |
| `src/vdp/gwenesis_vdp_gfx.c` | `<stdint.h>` zamiast własnych `typedef` oraz `extern unsigned char *VRAM`. | retro-go |
| `src/vdp/gwenesis_vdp_gfx.c`: `gwenesis_vdp_render_line()` | Zapisuje do bufora klatki 8-bitowe indeksy kolorów (numer w CRAM) zamiast RGB565. Paleta jest przeliczana raz na klatkę (`emu.c`, `CRAM565`). Usunięto kod dla konsol Game & Watch (`GNW_TARGET_*`) i skalowanie H32→H40 (`blit_4to5_line` jest zakomentowane). Gra 256-pikselowa jest rysowana na 256 pikseli szerokości i wyśrodkowana przez `display.c`. W trybie highlight/shadow zapisywany jest indeks warstwy bez rozjaśnienia ani przyciemnienia, więc tego efektu nie widać. | retro-go |
| `src/sound/ym2612.c`: początek pliku | Makra `GW_EXT_RAM`, `GW_PROF_*` i `GW_YM_OFFLOAD`, aktywne przy `ESP_PLATFORM`. | zmiana własna |
| `src/sound/ym2612.c`: `tl_tab`, `lfo_pm_table` | Oznaczone `GW_EXT_RAM` (`EXT_RAM_BSS_ATTR`), więc leżą w PSRAM, a SRAM zostaje dla Wi-Fi. Sama `tl_tab` to 26 KB. | zmiana własna |
| `src/sound/ym2612.c`: `YM2612Update()` | Suma kanałów jest obcinana do zakresu int16 zamiast się zawijać, więc głośne fragmenty już nie trzeszczą. | zmiana własna |
| `src/sound/ym2612.c`: `ym_reg_write()` | Zapis do rejestru bez synchronizacji czasu, wydzielony z `YM2612Write()` i wspólny dla obu trybów. Zniknęły tylko komentarze. | zmiana własna |
| `src/sound/ym2612.c`: blok `#if GW_YM_OFFLOAD` | Nowe: `ym_offload_set_log()`, `ym_offload_log_count()`, `ym_offload_sync_timers()`, `ym_offload_render()` oraz wersje offload funkcji `ym2612_run()`, `YM2612Write()` i `YM2612Read()`. Rdzeń 1 zapisuje dziennik zapisów do rejestrów z numerem próbki i prowadzi własną kopię timerów A/B i statusu. Rdzeń 0 odtwarza dziennik na pełnym układzie. `ym_log_overflow` zgłasza przepełnienie dziennika. Oryginalne funkcje zostały w gałęzi `#else` (kompilacja na PC). | zmiana własna |
| `src/sound/ym2612.h` | Deklaracje funkcji `ym_offload_*` i `ym_log_overflow`. | zmiana własna |
| `src/sound/ym2612.c`, `ym2612.h` | Końce linii zmienione z CRLF na LF. | zmiana własna |
| `CMakeLists.txt` (komponentu) | Przepisany pod czyste ESP-IDF (`idf_component_register`, bez komponentu `retro-go`). Definiuje `RETRO_GO=1` i ustawia `-O2 -w -std=gnu17`. | zmiana własna |
| `src/cpus/M68K/m68kcpu.c`: `TABLES_FULL` | Zdefiniowane na początku pliku, co wybiera pełne tablice 68000 `m68ki_instruction_jump_table_full.h` i `m68ki_cycles_full.h` (65536 pozycji) zamiast krótkich, które kończą się na opkodzie 0xEFBF. Z krótkimi tablicami opkod od 0xEFC0 do 0xFFFF (line F) czytał wskaźnik funkcji spoza końca tablicy i procesor skakał pod przypadkowy adres (Guru Meditation, `PC 0x54545454`). Teraz taki opkod wywołuje wyjątek line F, tak jak w prawdziwym 68000. Pliki były już w oryginale, nowa jest tylko ta definicja. Jest w pliku źródłowym, a nie w `CMakeLists.txt`, bo istniejąca kompilacja nie zauważa zmienionej flagi kompilatora. Kosztuje około 20 KB flash. | zmiana własna |
| `src/cpus/M68K/m68kcpu.c`: `m68k_log_trap()`, `m68kops.h`: `m68k_op_1010()`, `m68k_op_1111()`, `m68k_op_illegal()` | Pierwsze 8 nieprawidłowych opkodów oraz opkodów line A i line F jest wypisywanych na konsoli (`[m68k] line F: opcode F123 at 01A2B4`). Gra, która na taki trafi, zwykle staje w obsłudze wyjątku z czarnym ekranem, a ten log pokazuje dlaczego. | zmiana własna |
| `src/sound/z80inst.c`: `z80_write_ctrl()` | Z80 startuje od adresu 0 tylko przy rzeczywistym końcu resetu. Wcześniej uruchamiał go od nowa każdy zapis wartości 1 pod `0xA11200`. Sterowniki dźwięku gier z SGDK zapisują ją w każdym obiegu pętli czekającej na Z80, więc gra czekała bez końca z czarnym ekranem albo nie miała dźwięku. | zmiana własna |
| `src/cpus/Z80/Z80.c`: `OpZ80()` | `Z80_RAM` jest zadeklarowane jako jeden wskaźnik do 8 KB, a nie tablica stron. RAM i jej powtórzenie (poniżej 0x4000) są czytane wprost, pozostałe adresy przez `RdZ80()`. Wcześniej rozkazy, argumenty i dane ze stosu od adresu 0x2000 (powtórzenie RAM, bank ROM) były czytane spod przypadkowego adresu. Potrzebne razem ze zmianą powyżej. | zmiana własna |
| `src/cpus/M68K/m68k.h`: `FETCH8ROM()`, `FETCH16ROM()`, `FETCH32ROM()` | Funkcje inline zamiast makr. Maskują adres do 24 bitów, tak jak magistrala 68000, a za końcem gry zwracają bajty `0xFF`. Wcześniej licznik rozkazów z ustawionymi wyższymi bitami (`0x600007FC` w ASCII War) albo odczyt za końcem ROM (np. szukanie pamięci zapisu pod 0x200001) wychodził poza bufor ROM. | zmiana własna |
| `src/cpus/M68K/m68k.h`: `m68k_read_pcrelative_*` | Dane adresowane względem licznika rozkazów są czytane z RAM, gdy kod działa w RAM. Wcześniej zawsze były czytane z ROM. | zmiana własna |
| `src/bus/gwenesis_bus.c`: `ROM_SIZE` | Nowa zmienna z rozmiarem gry, ustawiana w `load_cartridge()` i używana przez `FETCHxxROM()`. | zmiana własna |
| `src/bus/gwenesis_bus.c`: `M68K_RAM`, `<stdlib.h>` | Tablica jest dłuższa o 4 bajty, bo dostęp 32-bitowy pod ostatnim adresem wychodzi za jej koniec. Dopisany brakujący nagłówek dla `malloc()`. | zmiana własna |
| `src/sound/ym2612.c`: `gwenesis_ym2612_load_state()` | Po wczytaniu stanu wskaźniki w strukturze układu (`DT`, `connect1`–`connect4`, `mem_connect`) są ustawiane od nowa z zapisanych rejestrów. Wcześniej stan zapisany przez inną wersję programu przywracał stare adresy. | zmiana własna |
