# Esp32s3_Genesis

**English** | [Polski](#polski)

A **Sega Mega Drive / Genesis emulator** for the **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM).
It has an ILI9341 SPI LCD (320×240), a MAX98357A I2S amplifier, an SD card reader and physical buttons.
Up to two players can also use **phones as wireless gamepads** through a built-in web page.

The emulation core is [Gwenesis](https://github.com/bzhxx/gwenesis) by bzhxx, in the version used in
[retro-go](https://github.com/ducalex/retro-go). It is licensed under AGPL-3.0, see `components/gwenesis/LICENSE`.
The project is built with PlatformIO on ESP-IDF 6.1.

The developer documentation (modules, files and how they work together) is in **[SOURCE.md](SOURCE.md)**.

---

## 1. Features

### Emulation
- The full Mega Drive hardware from Gwenesis: Motorola 68000, Zilog Z80, the VDP (H32/H40 modes, 224/240 lines, PAL and NTSC), and the YM2612 FM and SN76489 PSG sound chips.
- Runs at **60 frames/s** (50 in PAL games) with exact audio timing. The 68000, Z80 and video run on CPU core 1. YM2612 synthesis, the LCD and Wi-Fi run on core 0.
- **Automatic frame skipping.** The game always runs at full speed, and the screen gets as many frames as fit in the time budget, typically about 30 frames/s on the LCD. A minimum frame skip can be set in the menu.
- ROMs in `.bin`, `.md`, `.gen` and `.smd` format, up to **4 MB**. The ROM is loaded into PSRAM.
- **Console region:** auto (from the game header), USA, Europe (PAL) or Japan.
- **Save states:** 4 slots per game, stored in `/saves/md/<game>_<slot>.sav` on the SD card (or in flash, see *Games in flash* below).
- **Two players:** pad 1 is the physical buttons plus phone pad 1. Pad 2 is phone pad 2.
- **Sound:** 48 kHz stereo I2S with 16 volume levels (3.5 dB steps), a soft limiter and mute.
- **Settings are remembered** in NVS: volume, brightness, frame skip, Wi-Fi, region, LCD test, language, mute and the last game.
- **Power-on start** (`DEF_BOOT_MODE` in `board.h`, changeable in *Settings*):
  - *last game* (default): the last played game starts right away, otherwise the first ROM in `/roms/md`. If the console restarted after a crash, the game list opens instead, so a game that crashes cannot lock the console in a restart loop.
  - *choose game*: the game list opens with the cursor on the last played game, so A starts it. Nothing is emulated until a game is chosen (on the console or on the 🎮 GAMES web page). B or MENU leads to a short menu with only *Choose game*, *Settings* and *Information*.
  - With no games at all the screen says how to upload one and shows the console's Wi-Fi address; the list opens by itself once a game is uploaded.
- **Languages:** English, Polish, Spanish, French, German, Czech and Russian for the on-screen menu and the web page. Change it in *Settings*. The default is set in `board.h`.

### Controls (physical buttons)
| Button | In game | In the menu |
|---|---|---|
| D-pad | D-pad | move / change value |
| A, B, C, START | A, B, C, START | A / START / C = OK, B = back |
| MENU (short press) | opens the menu | back to the game |
| MENU + UP / DOWN | volume + / − | – |
| MENU held at power-on | turns Wi-Fi back on if it was disabled in the menu | – |

---

## 2. On-screen menu (navigation program)

Press **MENU** on the device or on the phone pad to pause the game and open the menu.
These images are rendered from the real menu code, at 2× the LCD resolution.

| Main menu | Saving a state |
|---|---|
| ![Main menu](docs/menu_main_en.png) | ![Save state](docs/menu_save_en.png) |

**Main menu**
- **Back to game.**
- **Choose game:** the list of ROMs on the SD card (next picture).
- **Save state / Load state:** ◀▶ chooses slot 1–4. The right column shows whether the slot holds a save.
- **Reset game.**
- **Settings.**
- **Information.**

| Game list | Settings |
|---|---|
| ![Games](docs/menu_games_en.png) | ![Settings](docs/menu_settings_en.png) |

**Choose game:** all ROMs from `/roms/md`, sorted by name. ▶ marks the game that is running. ◀▶ turns pages, and A / START starts the game.

**Settings** (◀▶ changes the value, saved when you leave the screen):
| Option | Values | Notes |
|---|---|---|
| Volume | 0–15 | 3.5 dB per step, also MENU + UP/DOWN in game |
| Screen brightness | 10–100 % | LCD backlight (PWM) |
| Frame skip | 0–3 | minimum number of skipped frames; 0 = smoothest |
| Wi-Fi and web pad | on / off | off saves power; hold MENU at boot to turn it back on |
| Console region | auto / USA / Europe / Japan | takes effect after "Reset game" |
| LCD test at boot | on / off | 5 s colour bars and "LCD OK" |
| Language / Język | polski / English / español / français / Deutsch / čeština / русский | menu and web page |
| Power-on start | last game / choose game | what happens when the console is switched on |
| Restore defaults | – | the values from `board.h` |

| Information |
|---|
| ![Information](docs/menu_info_en.png) |

**Information** shows the game file, ROM size, emulation speed, the Wi-Fi network with the page address, free SRAM and PSRAM, and the core version.

---

## 3. Web panel (phone gamepad)

The device runs a web server on port 80. Open its address in a phone browser:
- **Own network (default):** connect to the Wi-Fi network **`Genesis`** (open, no password, set in `board.h`) and open **http://192.168.4.1**.
- **Home network:** after you set a router on the WIFI page, the device gets an address from the router, for example **http://192.168.100.113**. The current address is shown in the menu under *Information* and in the serial log.

The page works best in landscape mode. **⛶ full screen** hides the browser bars. Each phone sends its buttons over a WebSocket on every change and every 0.5 s, so the delay is a few milliseconds.

| Home page | Game list | Wi-Fi settings |
|---|---|---|
| ![Home](docs/web_home_en.png) | ![Games](docs/web_roms_en.png) | ![Wi-Fi](docs/web_wifi_en.png) |

**Home page**
- **PAD 1 / PAD 2:** each player opens the page on their own phone and picks a pad.
- **🎮 GAMES:** the ROM list on the SD card (or in flash).
- **⚙ WIFI:** network settings.

**Games page** (`/roms`)
- **▶ play** starts the game on the console. An open menu on the LCD closes by itself.
- **✕** deletes the file after a confirmation. The running game cannot be deleted.
- **⇧ upload ROM** sends `.bin .md .gen .smd` files (up to 4 MB, several at once) to `/roms/md`, with a progress bar.
- The free space on the card is shown at the bottom.

**Wi-Fi page** (`/wifi`)
- **Own network:** the ESP32 is the access point. You can set its name and password. An empty password gives an open network, otherwise use 8–63 characters.
- **Connect to a router:** your home network name and password.
- **The password is never shown.** The device does not send saved passwords to the page, so the field is always empty and you type the password again with every change. Saving with an empty field means an open network (the page asks first).
- **Save** stores the settings in the device. They take effect after **Restart**.
- If the router does not answer within 15 s, the device creates its own network, so the page can always be reached.
- The ESP32 supports 2.4 GHz networks only.

| Pad 1 (D-pad) | Pad 2 (analog stick) | Left-handed layout |
|---|---|---|
| ![Pad 1](docs/web_pad1_en.png) | ![Pad 2](docs/web_pad2_stick_en.png) | ![Left-handed](docs/web_pad1_lefty_en.png) |

**Pad page** (`/pad1`, `/pad2`)
- D-pad, **A B C**, **START**, **MENU** (opens the on-screen menu) and **MUTE**.
- **◉ stick / ✚ D-pad** switches between the D-pad and an 8-direction analog stick. With **Graduated analog** on (see Settings), a slight tilt moves slower.
- **⚙ settings** opens the settings of this pad.
- **PAD 1 / PAD 2** tabs at the top switch the pad without leaving full screen.
- Pad 1 is red, pad 2 is blue. The phone browser remembers the stick or D-pad choice.
- Keyboard on a computer (pad 1): arrows, Z X C = A B C, Enter = START, Esc = MENU, M = MUTE.

**Settings page** (`/settings`)

![Settings](docs/web_settings_en.png)

- The **PAD 1** and **PAD 2** tabs hold separate settings. They are saved in the device after every change and work at once, on any phone.
- **Left/right** and **up/down sensitivity** (30–100%): how fast a full tilt of the stick works in each axis.
- **Graduated analog:** on = a slight tilt moves slower, off (default) = every tilt works the same.
- **Left-handed** swaps the sides of the pad.
- **Reset** restores the defaults of the open tab. They are set in `src/board.h` (`DEF_PAD_SENS_X`, `DEF_PAD_SENS_Y`, `DEF_PAD_ANALOG`, `DEF_PAD_LEFTY`), the same for both pads.
- The D-pad, the keyboard and the physical buttons are not affected by the sliders or graduated analog.

**Graduated analog**

With this option on, a slight tilt of the stick moves the character slowly and a full tilt moves it fastest. The Mega Drive pad only knows a pressed or a released direction, so the emulator makes slower movement out of short presses: the slighter the tilt, the shorter the time the direction is pressed.

It is useful only in some games, so it is off by default:

| Game | Graduated analog |
|---|---|
| Constant walking or flying speed (shooters, beat 'em ups) | worth trying, the movement may be slightly jerky |
| Acceleration, e.g. **Sonic** | better off: with a slight tilt the character hardly moves |
| Run after a double tap, special moves, crouching | better off: short presses can trigger or break a move |
| Moving by whole squares, menus inside games | better off: the cursor may jump several times |

A sensitivity below 100% also makes short presses, even with a full tilt. For games where graduated analog is better off, set both sliders to 100% too.

---

## 4. Hardware and wiring

All pins are defined in [`src/board.h`](src/board.h).

### ILI9341 LCD 320×240 (SPI2, 40 MHz)
| LCD pin | ESP32-S3 |
|---|---|
| VCC | 3.3 V |
| GND | GND |
| CS | GPIO 10 |
| RESET | GPIO 14 |
| DC / RS | GPIO 9 |
| SDI / MOSI | GPIO 11 |
| SCK | GPIO 12 |
| LED (backlight) | GPIO 21 (PWM) |
| SDO / MISO | not connected |

The clock is set by `LCD_SPI_HZ`. 40 MHz is safe, and some displays also work at 80 MHz. `LCD_ROTATE_180` turns the picture upside down.

### SD card reader (SPI3, separate from the LCD, 20 MHz)
| SD module pin | ESP32-S3 |
|---|---|
| VCC | 3.3 V (or 5 V if the module has a regulator) |
| GND | GND |
| CS | GPIO 3 |
| SCK | GPIO 7 |
| MOSI | GPIO 38 |
| MISO | GPIO 13 |

- Format the card as **FAT32**. Put games in **`/roms/md/`**. Save states go to `/saves/md/` and the folder is created automatically.
- If the card reports errors, lower `SD_FREQ_KHZ` to 10000 or 4000.
- A bare microSD socket on the SDMMC controller is also supported. Set `SD_USE_SPI 0`; the pins are in `board.h`.
- **The card reader is optional.** To keep games and save states in the ESP32's flash instead, set in `src/board.h`:
  ```c
  #define STORAGE         STORAGE_FLASH   // default: STORAGE_SD
  ```
  The card is then not used at all and the reader does not need to be connected. Games are uploaded from the web page (🎮 GAMES) or with `pio run -t uploadfs` from `data/roms/md/` (about 13 MB in total). The first upload of the program after this change must be `pio run -t upload`, because it writes the new partition table. Details: *Games in flash* in section 5.

### MAX98357A I2S amplifier (DAC)
| MAX98357A pin | ESP32-S3 |
|---|---|
| VIN | 3.3 V (or 5 V for more power) |
| GND | GND |
| BCLK | GPIO 5 |
| LRC (WS) | GPIO 6 |
| DIN | GPIO 4 |
| GAIN | not connected (9 dB) |
| SD | not connected (most modules have a pull-up: on, left + right mix) |
| speaker + / − | 4–8 Ω speaker |

### Buttons (to GND, internal pull-ups)
| Button | GPIO | Button | GPIO |
|---|---|---|---|
| UP | 1 | A | 40 |
| DOWN | 2 | B | 39 |
| LEFT | 42 | C | 47 |
| RIGHT | 41 | START | 18 |
| MENU | 8 | | |

---

## 5. Building and flashing

You need [PlatformIO](https://platformio.org/) (VS Code extension or CLI). The first build downloads ESP-IDF 6.1 and the toolchain, which takes a few minutes.

```bash
git clone <this repository> Esp32s3_Genesis
cd Esp32s3_Genesis
pio run                    # build
pio run -t upload          # flash over USB (921600 baud)
pio device monitor         # serial log, 115200 baud
```

- After changing `sdkconfig.defaults`, delete `sdkconfig.esp32s3_genesis` so that it is generated again.
- **Defaults** (volume, brightness, frame skip, Wi-Fi, region, LCD test, mute, language, power-on start) are in the *defaults* section of `src/board.h` (`DEF_*`). They are used when the device has no saved value yet and after *Restore defaults*.
- **Console log groups** are in the *logs* section of `board.h`. Comment out a line such as `//#define LOG_SOUND "sound"` to remove that group from the program. Errors (`LOG_ERRORS`) are always shown.
- **Games in flash (without an SD card):** set `#define STORAGE STORAGE_FLASH` in `src/board.h` (default `STORAGE_SD`). Everything works as with the card (game list, save states, web upload and delete), but `/roms/md` and `/saves/md` are in the LittleFS partition `storage` (about 13 MB) and the SD card is not used at all. Games can be uploaded from the web page, or put into `data/roms/md/` and written with:
  ```bash
  pio run -t uploadfs
  ```
  `uploadfs` replaces the whole partition, so save states and games uploaded from the web page are erased. The image is built by `scripts/littlefs_image.py` (installs `littlefs-python` on first use) and allows long file names.

Flash layout (`partitions.csv`): `nvs` 24 KB, `factory` app 3 MB, `storage` (LittleFS) about 13 MB. The old `romtest` partition is gone: after updating, flash the program once with `pio run -t upload` (it writes the new partition table).

---

## 6. Credits and licence
- Emulator core: [Gwenesis](https://github.com/bzhxx/gwenesis) © bzhxx, AGPL-3.0. Version from [retro-go](https://github.com/ducalex/retro-go).
- 68000 CPU: based on Musashi (via Genesis Plus GX). Z80: Marat Fayzullin's portable Z80. YM2612: MAME fm.c (Jarek Burczynski, Tatsuyuki Satoh) with Genesis Plus GX fixes (Eke-Eke).
- Menu font: generated from DejaVu Sans Mono (Bitstream Vera licence).
- The core is AGPL-3.0, so the program built with it should also be shared under AGPL-3.0.

<br>

---
---

<a id="polski"></a>

# Esp32s3_Genesis (po polsku)

[English](#esp32s3_genesis) | **Polski**

**Emulator Sega Mega Drive / Genesis** na **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM).
Ma wyświetlacz ILI9341 na SPI (320×240), wzmacniacz MAX98357A na I2S, czytnik kart SD i przyciski.
Dwie osoby mogą też grać, używając **telefonów jako bezprzewodowych padów**. Służy do tego strona WWW wbudowana w urządzenie.

Rdzeń emulacji to [Gwenesis](https://github.com/bzhxx/gwenesis) autorstwa bzhxx, w wersji z
[retro-go](https://github.com/ducalex/retro-go). Ma licencję AGPL-3.0, patrz `components/gwenesis/LICENSE`.
Projekt budujemy w PlatformIO na ESP-IDF 6.1.

Opis programu dla programisty (moduły, pliki i jak współpracują) jest w **[SOURCE.md](SOURCE.md)**.

---

## 1. Możliwości

### Emulacja
- Pełny sprzęt Mega Drive z Gwenesis: Motorola 68000, Zilog Z80, VDP (tryby H32/H40, 224/240 linii, PAL i NTSC) oraz układy dźwięku YM2612 (FM) i SN76489 (PSG).
- Działa w **60 klatkach/s** (50 w grach PAL) z dokładnym taktowaniem dźwięku. 68000, Z80 i obraz liczy rdzeń 1 procesora. YM2612, LCD i Wi-Fi działają na rdzeniu 0.
- **Samoczynne pomijanie klatek.** Gra zawsze idzie w pełnym tempie, a na ekran trafia tyle klatek, ile mieści się w czasie, zwykle około 30 kl/s na LCD. Minimalne pomijanie ustawia się w menu.
- ROM-y `.bin`, `.md`, `.gen`, `.smd`, do **4 MB**. ROM jest wczytywany do PSRAM.
- **Region konsoli:** auto (z nagłówka gry), USA, Europa (PAL) albo Japonia.
- **Zapis stanu gry:** 4 sloty na grę, w `/saves/md/<gra>_<slot>.sav` na karcie SD (albo we flash, patrz *Gry we flash* niżej).
- **Dwóch graczy:** pad 1 to przyciski urządzenia plus telefon z padem 1. Pad 2 to telefon z padem 2.
- **Dźwięk:** I2S 48 kHz stereo, 16 poziomów głośności (co 3,5 dB), miękki ogranicznik i wyciszenie.
- **Ustawienia są zapamiętywane** w NVS: głośność, jasność, pomijanie klatek, Wi-Fi, region, test LCD, język, wyciszenie i ostatnia gra.
- **Start konsoli** (`DEF_BOOT_MODE` w `board.h`, zmiana w *Ustawieniach*):
  - *ostatnia gra* (domyślnie): od razu startuje ostatnio uruchomiona gra, a gdy jej nie ma, pierwsza z `/roms/md`. Gdy konsola uruchomiła się ponownie po awarii, otwiera się lista gier, więc gra, która powoduje awarię, nie zablokuje konsoli w pętli restartów.
  - *wybór gry*: otwiera się lista gier z kursorem na ostatniej grze, więc A ją uruchamia. Nic nie jest emulowane, dopóki nie wybierzesz gry (na konsoli albo na stronie 🎮 GRY). B lub MENU prowadzi do krótkiego menu z samymi pozycjami *Wybierz grę*, *Ustawienia* i *Informacje*.
  - Gdy nie ma żadnej gry, ekran podpowiada, jak ją wgrać, i pokazuje adres Wi-Fi konsoli; po wgraniu gry lista otwiera się sama.
- **Języki:** polski, angielski, hiszpański, francuski, niemiecki, czeski i rosyjski, w menu na ekranie i na stronie WWW. Zmienia się go w *Ustawieniach*. Domyślny ustawia się w `board.h`.

### Sterowanie (przyciski urządzenia)
| Przycisk | W grze | W menu |
|---|---|---|
| krzyżak | krzyżak | wybór / zmiana wartości |
| A, B, C, START | A, B, C, START | A / START / C = OK, B = wstecz |
| MENU (krótko) | otwiera menu | powrót do gry |
| MENU + GÓRA / DÓŁ | głośność + / − | – |
| MENU trzymany przy włączaniu | włącza Wi-Fi, jeśli wyłączono je w menu | – |

---

## 2. Menu na ekranie (program nawigacyjny)

**MENU** na urządzeniu albo na padzie w telefonie wstrzymuje grę i otwiera menu.
Obrazki są wygenerowane z prawdziwego kodu menu, w powiększeniu 2× względem LCD.

| Menu główne | Zapis stanu |
|---|---|
| ![Menu główne](docs/menu_main_pl.png) | ![Zapis stanu](docs/menu_save_pl.png) |

**Menu główne**
- **Wróć do gry.**
- **Wybierz grę:** lista ROM-ów z karty SD (następny obrazek).
- **Zapisz stan / Wczytaj stan:** ◀▶ wybiera slot 1–4. Po prawej widać, czy slot ma zapis.
- **Reset gry.**
- **Ustawienia.**
- **Informacje.**

| Lista gier | Ustawienia |
|---|---|
| ![Gry](docs/menu_games_pl.png) | ![Ustawienia](docs/menu_settings_pl.png) |

**Wybierz grę:** wszystkie ROM-y z `/roms/md`, posortowane po nazwie. ▶ oznacza grę, która jest uruchomiona. ◀▶ przewija strony, a A / START uruchamia grę.

**Ustawienia** (◀▶ zmienia wartość, zapis przy wyjściu z ekranu):
| Opcja | Wartości | Uwagi |
|---|---|---|
| Głośność | 0–15 | 3,5 dB na krok; w grze także MENU + GÓRA/DÓŁ |
| Jasność ekranu | 10–100 % | podświetlenie LCD (PWM) |
| Pomijanie klatek | 0–3 | minimalna liczba pomijanych klatek; 0 = najpłynniej |
| Wi-Fi i pad WWW | wł. / wył. | wyłączone oszczędza prąd; MENU przy starcie włącza je z powrotem |
| Region konsoli | auto / USA / Europa / Japonia | działa po „Reset gry” |
| Test LCD przy starcie | wł. / wył. | 5 s pasów kolorów i napis „LCD OK” |
| Język / Language | polski / English / español / français / Deutsch / čeština / русский | menu i strona WWW |
| Start konsoli | ostatnia gra / wybór gry | co się dzieje po włączeniu konsoli |
| Przywróć domyślne | – | wartości z `board.h` |

| Informacje |
|---|
| ![Informacje](docs/menu_info_pl.png) |

**Informacje** pokazują plik gry, rozmiar ROM, prędkość emulacji, sieć Wi-Fi z adresem strony, wolną pamięć SRAM i PSRAM oraz wersję rdzenia.

---

## 3. Panel WWW (pad w telefonie)

Urządzenie ma serwer WWW na porcie 80. Otwórz jego adres w przeglądarce telefonu:
- **Własna sieć (domyślnie):** połącz telefon z siecią Wi-Fi **`Genesis`** (otwarta, bez hasła, ustawiona w `board.h`) i otwórz **http://192.168.4.1**.
- **Sieć domowa:** gdy na stronie WIFI ustawisz router, urządzenie dostaje adres od routera, np. **http://192.168.100.113**. Aktualny adres widać w menu w *Informacjach* i w logu na porcie szeregowym.

Stronę najlepiej trzymać poziomo. **⛶ pełny ekran** chowa paski przeglądarki. Każdy telefon wysyła stan przycisków przez WebSocket przy każdej zmianie i co 0,5 s, więc opóźnienie to kilka milisekund.

| Strona główna | Lista gier | Ustawienia Wi-Fi |
|---|---|---|
| ![Strona główna](docs/web_home_pl.png) | ![Gry](docs/web_roms_pl.png) | ![Wi-Fi](docs/web_wifi_pl.png) |

**Strona główna**
- **PAD 1 / PAD 2:** każdy gracz otwiera stronę na swoim telefonie i wybiera pad.
- **🎮 GRY:** lista ROM-ów na karcie SD (albo we flash).
- **⚙ WIFI:** ustawienia sieci.

**Strona gier** (`/roms`)
- **▶ graj** uruchamia grę na konsoli. Otwarte menu na LCD samo się zamyka.
- **✕** usuwa plik po potwierdzeniu. Uruchomionej gry nie da się usunąć.
- **⇧ wgraj ROM** wysyła pliki `.bin .md .gen .smd` (do 4 MB, kilka naraz) do `/roms/md`, z paskiem postępu.
- Na dole widać wolne miejsce na karcie.

**Strona Wi-Fi** (`/wifi`)
- **Własna sieć:** ESP32 jest punktem dostępowym. Można ustawić nazwę i hasło. Puste hasło daje sieć otwartą, inaczej 8–63 znaki.
- **Połącz z routerem:** nazwa i hasło sieci domowej.
- **Hasło nie jest pokazywane.** Urządzenie nie odsyła zapisanych haseł na stronę, więc pole jest zawsze puste i przy każdej zmianie wpisuje się hasło od początku. Zapis z pustym polem oznacza sieć otwartą (strona najpierw o to pyta).
- **Zapisz** zapamiętuje ustawienia w urządzeniu. Działają po **Restarcie**.
- Jeśli router nie odpowie w ciągu 15 s, urządzenie tworzy własną sieć, więc na stronę zawsze da się wejść.
- ESP32 obsługuje tylko sieci 2,4 GHz.

| Pad 1 (krzyżak) | Pad 2 (gałka analogowa) | Układ dla leworęcznych |
|---|---|---|
| ![Pad 1](docs/web_pad1_pl.png) | ![Pad 2](docs/web_pad2_stick_pl.png) | ![Leworęczny](docs/web_pad1_lefty_pl.png) |

**Strona pada** (`/pad1`, `/pad2`)
- Krzyżak, **A B C**, **START**, **MENU** (otwiera menu na ekranie) i **MUTE**.
- **◉ gałka / ✚ krzyżak** przełącza krzyżak na gałkę analogową z 8 kierunkami. Z włączonym **stopniowanym analogiem** (Ustawienia) małe wychylenie to wolniejszy ruch.
- **⚙ ustawienia** otwiera ustawienia tego pada.
- Zakładki **PAD 1 / PAD 2** u góry zmieniają pad bez wychodzenia z pełnego ekranu.
- Pad 1 jest czerwony, pad 2 niebieski. Wybór gałki albo krzyżaka zapamiętuje przeglądarka telefonu.
- Klawiatura komputera (pad 1): strzałki, Z X C = A B C, Enter = START, Esc = MENU, M = MUTE.

**Strona ustawień** (`/settings`)

![Ustawienia](docs/web_settings_pl.png)

- Zakładki **PAD 1** i **PAD 2** mają osobne ustawienia. Zapisują się w urządzeniu po każdej zmianie i działają od razu, na każdym telefonie.
- **Czułość lewo/prawo** i **góra/dół** (30–100%): jak szybko działa pełne wychylenie gałki w każdej osi.
- **Stopniowany analog:** włączony = małe wychylenie to wolniejszy ruch, wyłączony (domyślnie) = każde wychylenie działa tak samo.
- **Leworęczny** zamienia strony pada.
- **Reset** przywraca wartości domyślne otwartej zakładki. Są w `src/board.h` (`DEF_PAD_SENS_X`, `DEF_PAD_SENS_Y`, `DEF_PAD_ANALOG`, `DEF_PAD_LEFTY`), wspólne dla obu padów.
- Suwaki i stopniowanie nie zmieniają krzyżaka, klawiatury ani fizycznych przycisków.

**Stopniowany analog**

Po włączeniu tej opcji małe wychylenie gałki porusza postać powoli, a pełne najszybciej. Pad Mega Drive zna tylko kierunek wciśnięty albo puszczony, więc emulator składa wolniejszy ruch z krótkich wciśnięć: im mniejsze wychylenie, tym krócej kierunek jest wciśnięty.

Przydaje się tylko w niektórych grach, dlatego domyślnie jest wyłączony:

| Gra | Stopniowany analog |
|---|---|
| Stała prędkość postaci lub statku (strzelanki, chodzone bijatyki) | warto spróbować, ruch może lekko szarpać |
| Rozpędzanie, np. **Sonic** | lepiej wyłączyć: przy małym wychyleniu postać prawie stoi |
| Bieg po dwukrotnym wciśnięciu, ciosy specjalne, kucanie | lepiej wyłączyć: krótkie wciśnięcia mogą wywołać albo zepsuć ruch |
| Ruch o całe pole, menu w grach | lepiej wyłączyć: kursor może przeskoczyć kilka razy |

Czułość poniżej 100% też daje krótkie wciśnięcia, nawet przy pełnym wychyleniu. W grach, w których lepiej wyłączyć stopniowanie, ustaw też oba suwaki na 100%.

---

## 4. Sprzęt i podłączenie

Wszystkie piny są zdefiniowane w [`src/board.h`](src/board.h).

### Wyświetlacz ILI9341 320×240 (SPI2, 40 MHz)
| Pin LCD | ESP32-S3 |
|---|---|
| VCC | 3,3 V |
| GND | GND |
| CS | GPIO 10 |
| RESET | GPIO 14 |
| DC / RS | GPIO 9 |
| SDI / MOSI | GPIO 11 |
| SCK | GPIO 12 |
| LED (podświetlenie) | GPIO 21 (PWM) |
| SDO / MISO | niepodłączony |

Zegar ustawia `LCD_SPI_HZ`. 40 MHz jest bezpieczne, niektóre wyświetlacze działają też na 80 MHz. `LCD_ROTATE_180` obraca obraz.

### Czytnik kart SD (SPI3, osobno od LCD, 20 MHz)
| Pin modułu SD | ESP32-S3 |
|---|---|
| VCC | 3,3 V (albo 5 V, jeśli moduł ma stabilizator) |
| GND | GND |
| CS | GPIO 3 |
| SCK | GPIO 7 |
| MOSI | GPIO 38 |
| MISO | GPIO 13 |

- Sformatuj kartę jako **FAT32**. Gry wgraj do **`/roms/md/`**. Zapisy stanu trafiają do `/saves/md/`, a katalog tworzy się sam.
- Przy błędach karty zmniejsz `SD_FREQ_KHZ` do 10000 albo 4000.
- Działa też gołe gniazdo microSD na kontrolerze SDMMC. Ustaw `SD_USE_SPI 0`; piny są w `board.h`.
- **Czytnik kart nie jest konieczny.** Żeby trzymać gry i zapisy stanu we flash ESP32, ustaw w `src/board.h`:
  ```c
  #define STORAGE         STORAGE_FLASH   // domyślnie: STORAGE_SD
  ```
  Karta nie jest wtedy w ogóle używana i czytnika nie trzeba podłączać. Gry wgrywa się ze strony WWW (🎮 GRY) albo poleceniem `pio run -t uploadfs` z katalogu `data/roms/md/` (razem około 13 MB). Pierwsze wgranie programu po tej zmianie musi być przez `pio run -t upload`, bo zapisuje nową tablicę partycji. Szczegóły: *Gry we flash* w punkcie 5.

### Wzmacniacz I2S MAX98357A (DAC)
| Pin MAX98357A | ESP32-S3 |
|---|---|
| VIN | 3,3 V (albo 5 V dla większej mocy) |
| GND | GND |
| BCLK | GPIO 5 |
| LRC (WS) | GPIO 6 |
| DIN | GPIO 4 |
| GAIN | niepodłączony (9 dB) |
| SD | niepodłączony (większość modułów ma rezystor: włączony, miks lewy + prawy) |
| głośnik + / − | głośnik 4–8 Ω |

### Przyciski (do GND, wewnętrzne podciąganie)
| Przycisk | GPIO | Przycisk | GPIO |
|---|---|---|---|
| GÓRA | 1 | A | 40 |
| DÓŁ | 2 | B | 39 |
| LEWO | 42 | C | 47 |
| PRAWO | 41 | START | 18 |
| MENU | 8 | | |

---

## 5. Kompilacja i wgrywanie

Potrzebny jest [PlatformIO](https://platformio.org/) (rozszerzenie VS Code albo wiersz poleceń). Pierwsza kompilacja pobiera ESP-IDF 6.1 i toolchain, co trwa kilka minut.

```bash
git clone <to repozytorium> Esp32s3_Genesis
cd Esp32s3_Genesis
pio run                    # kompilacja
pio run -t upload          # wgranie przez USB (921600 bodów)
pio device monitor         # logi, 115200 bodów
```

- Po zmianie `sdkconfig.defaults` usuń `sdkconfig.esp32s3_genesis`, żeby wygenerował się od nowa.
- **Wartości domyślne** (głośność, jasność, pomijanie klatek, Wi-Fi, region, test LCD, wyciszenie, język, start konsoli) są w sekcji *ustawień domyślnych* w `src/board.h` (`DEF_*`). Działają, gdy urządzenie nie ma jeszcze zapisanej wartości, i po *Przywróć domyślne*.
- **Grupy logów** są w sekcji *logów* w `board.h`. Zakomentuj linię, np. `//#define LOG_SOUND "sound"`, a ta grupa zniknie z programu. Błędy (`LOG_ERRORS`) są widoczne zawsze.
- **Gry we flash (bez karty SD):** ustaw `#define STORAGE STORAGE_FLASH` w `src/board.h` (domyślnie `STORAGE_SD`). Wszystko działa tak samo jak z kartą (lista gier, zapisy stanu, wgrywanie i usuwanie ze strony WWW), tylko `/roms/md` i `/saves/md` są na partycji LittleFS `storage` (około 13 MB), a karta SD nie jest w ogóle używana. Gry wgrywa się ze strony WWW albo wrzuca do `data/roms/md/` i wgrywa poleceniem:
  ```bash
  pio run -t uploadfs
  ```
  `uploadfs` zastępuje całą partycję, więc kasuje zapisy stanu i gry wgrane ze strony. Obraz buduje `scripts/littlefs_image.py` (przy pierwszym użyciu instaluje `littlefs-python`) i obsługuje długie nazwy plików.

Podział flash (`partitions.csv`): `nvs` 24 KB, program `factory` 3 MB, `storage` (LittleFS) około 13 MB. Starej partycji `romtest` już nie ma: po aktualizacji wgraj raz program przez `pio run -t upload` (zapisuje nową tablicę partycji).

---

## 6. Autorzy i licencja
- Rdzeń emulatora: [Gwenesis](https://github.com/bzhxx/gwenesis) © bzhxx, AGPL-3.0, w wersji z [retro-go](https://github.com/ducalex/retro-go).
- Procesor 68000: oparty na Musashi (przez Genesis Plus GX). Z80: przenośny Z80 Marata Fayzullina. YM2612: MAME fm.c (Jarek Burczynski, Tatsuyuki Satoh) z poprawkami Genesis Plus GX (Eke-Eke).
- Czcionka menu: wygenerowana z DejaVu Sans Mono (licencja Bitstream Vera).
- Rdzeń ma licencję AGPL-3.0, więc program zbudowany z nim też należy udostępniać na AGPL-3.0.
