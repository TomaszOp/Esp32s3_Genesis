# Esp32s3_Genesis

[English](README.md) | **Polski**

**Emulator Sega Mega Drive / Genesis** na **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM).
Ma wyświetlacz ILI9341 na SPI (320×240), wzmacniacz MAX98357A na I2S, czytnik kart SD i przyciski.
Dwie osoby mogą też grać, używając **telefonów jako bezprzewodowych padów**. Służy do tego strona WWW wbudowana w urządzenie.

Rdzeń emulacji to [Gwenesis](https://github.com/bzhxx/gwenesis) autorstwa bzhxx, w wersji z
[retro-go](https://github.com/ducalex/retro-go). Ma licencję AGPL-3.0, patrz `components/gwenesis/LICENSE`.
Projekt budujemy w PlatformIO na ESP-IDF 6.1.

Opis programu dla programisty (moduły, pliki i jak współpracują) jest w **[SOURCE.pl.md](SOURCE.pl.md)**.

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
