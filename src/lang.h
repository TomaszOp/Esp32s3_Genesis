/*
 * lang.h - user interface strings (LCD menu, information screen) in Polish and English,
 * modelled on Esp32s3_c64Frodo.
 *
 * Each row is X(ID, "polski", "english"). To add a string, add a row and use T(L_ID)
 * in the code. The menu font has Polish letters, so they can be used freely.
 * Web page strings are in lang_pl.json and lang_en.json.
 *
 * Default language: DEF_LANG in board.h. The choice made in the menu (Settings ->
 * Language) or on the web page is stored in NVS and overrides the default.
 * Console logs stay in Polish.
 */
#pragma once

/** Language numbers, stored in settings.lang. */
enum { LANG_PL = 0, LANG_EN = 1, LANG_COUNT };

/* String table: X(id, Polish, English). Expanded into the lang_str_t enum below
 * and into the string table in lang.c. */

#define LANG_STRINGS(X) \
    /* ---- general ---- */ \
    X(L_ON,            "wł.",                          "on") \
    X(L_OFF,           "wył.",                         "off") \
    X(L_BACK,          "Wróć",                         "Back") \
    /* ---- main menu ---- */ \
    X(L_M_RESUME,      "Wróć do gry",                  "Back to game") \
    X(L_M_GAMES,       "Wybierz grę",                  "Choose game") \
    X(L_M_SAVE,        "Zapisz stan",                  "Save state") \
    X(L_M_LOAD,        "Wczytaj stan",                 "Load state") \
    X(L_M_RESET,       "Reset gry",                    "Reset game") \
    X(L_M_SETTINGS,    "Ustawienia",                   "Settings") \
    X(L_M_INFO,        "Informacje",                   "Information") \
    X(L_M_HELP0,       " ▲▼ wybór  A/START OK",          " ▲▼ select  A/START OK") \
    X(L_M_HELP,        " ▲▼ wybór  ◀▶ slot  A/START OK  MENU gra", " ▲▼ select ◀▶ slot  A/START OK MENU game") \
    X(L_SLOT_SAVED,    "slot %d (zapis)",              "slot %d (saved)") \
    X(L_SLOT_EMPTY,    "slot %d (pusty)",              "slot %d (empty)") \
    X(L_NO_GAME,       "Brak gry - wybierz grę z listy", "No game - choose one from the list") \
    X(L_SAVE_TITLE,    "Zapis stanu",                  "Save state") \
    X(L_SAVING,        "Zapisuję...",                  "Saving...") \
    X(L_SAVED_SLOT,    "Zapisano stan w slocie %d",    "State saved in slot %d") \
    X(L_SAVE_ERR,      "Błąd zapisu stanu",            "State save error") \
    X(L_SLOT_IS_EMPTY, "Slot %d jest pusty",           "Slot %d is empty") \
    X(L_LOAD_TITLE,    "Odczyt stanu",                 "Load state") \
    X(L_LOADING,       "Wczytuję...",                  "Loading...") \
    X(L_LOAD_ERR,      "Błąd odczytu stanu",           "State load error") \
    /* ---- game list ---- */ \
    X(L_NO_SD,         "Brak katalogu %s",             "No folder %s") \
    X(L_NO_GAMES,      "Brak gier w %s",               "No games in %s") \
    X(L_GAMES_TITLE,   "Gry na karcie SD (%d)",        "Games on SD card (%d)") \
    X(L_GAMES_FLASH,   "Gry we flash (%d)",            "Games in flash (%d)") \
    X(L_GAMES_HELP,    " ▲▼ wybór ◀▶ strona A/START graj  B wróć", " ▲▼ select ◀▶ page  A/START play  B back") \
    X(L_GAME_LOADING,  "Wczytywanie gry",              "Loading game") \
    X(L_GAME_ERR,      "Nie udało się wczytać gry (za duża?)", "Could not load the game (too big?)") \
    /* ---- settings ---- */ \
    X(L_S_TITLE,       "Ustawienia",                   "Settings") \
    X(L_S_HELP,        " ▲▼ wybór  ◀▶ zmiana  B wróć  MENU gra", " ▲▼ select  ◀▶ change  B back  MENU game") \
    X(L_S_VOLUME,      "Głośność",                     "Volume") \
    X(L_S_BRIGHT,      "Jasność ekranu",               "Screen brightness") \
    X(L_S_SKIP,        "Pomijanie klatek",             "Frame skip") \
    X(L_S_WIFI,        "Wi-Fi i pad WWW",              "Wi-Fi and web pad") \
    X(L_S_REGION,      "Region konsoli",               "Console region") \
    X(L_S_LCDTEST,     "Test LCD przy starcie",        "LCD test at boot") \
    X(L_S_LANG,        "Język / Language",             "Language / Język") \
    X(L_S_DEFAULTS,    "Przywróć domyślne",            "Restore defaults") \
    X(L_LANG_NAME,     "polski",                       "English") \
    X(L_REG_AUTO,      "auto",                         "auto") \
    X(L_REG_USA,       "USA",                          "USA") \
    X(L_REG_EUROPE,    "Europa",                       "Europe") \
    X(L_REG_JAPAN,     "Japonia",                      "Japan") \
    X(L_DEFAULTS_DONE, "Przywrócono ustawienia domyślne", "Default settings restored") \
    X(L_SKIP_HINT,     "0 = najpłynniej, 3 = najszybciej", "0 = smoothest, 3 = fastest") \
    X(L_WIFI_ON,       "Wi-Fi włączone",               "Wi-Fi on") \
    X(L_WIFI_OFF,      "Wi-Fi wył.: pad WWW nie działa", "Wi-Fi off: web pad disabled") \
    X(L_REGION_HINT,   "Region zadziała po resecie gry", "Region applies after game reset") \
    X(L_REGION_CHANGED,"Region zmieniony: użyj \"Reset gry\"", "Region changed: use \"Reset game\"") \
    /* ---- info ---- */ \
    X(L_NG_TITLE,      "Brak gier",                    "No games") \
    X(L_NG_WEB,        "Wgraj grę na stronie WWW (GRY):", "Upload a game on the web page (GAMES):") \
    X(L_NG_SD,         "albo skopiuj ją na kartę SD.", "or copy it to the SD card.") \
    X(L_NG_FLASH,      "albo: pio run -t uploadfs",    "or: pio run -t uploadfs") \
    X(L_NG_WAIT,       "Lista otworzy się sama.",      "The list opens by itself.") \
    X(L_NG_HELP,       " B menu",                      " B menu") \
    X(L_S_BOOT,        "Start konsoli",                "Power-on start") \
    X(L_BOOT_LAST,     "ostatnia gra",                 "last game") \
    X(L_BOOT_SELECT,   "wybór gry",                    "choose game") \
    X(L_I_TITLE,       "Informacje",                   "Information") \
    X(L_I_HELP,        " B wróć  MENU gra",            " B back  MENU game") \
    X(L_I_GAME,        "Gra:   %s",                    "Game:  %s") \
    X(L_I_FLASH,       "(brak)",                       "(none)") \
    X(L_I_EMU,         "Emulacja: %.1f kl/s",          "Emulation: %.1f fps") \
    X(L_I_SRAM,        "SRAM wolny: %u KB",            "SRAM free: %u KB") \
    X(L_I_PSRAM,       "PSRAM wolny: %u KB",           "PSRAM free: %u KB") \
    X(L_I_CORE,        "Rdzeń: Gwenesis (retro-go), ESP32-S3", "Core: Gwenesis (retro-go), ESP32-S3") \
    X(L_WIFI_DISABLED, "wyłączone",                    "off") \
    X(L_WIFI_CONNECTING,"łączę...",                    "connecting...")

// String identifiers L_... (one per row of LANG_STRINGS) and L_COUNT
#define LANG_ENUM_(id, pl, en) id,
typedef enum { LANG_STRINGS(LANG_ENUM_) L_COUNT } lang_str_t;
#undef LANG_ENUM_

/** Returns the string in the current language (settings.lang); "?" for an invalid id. */
const char *T(lang_str_t id);

/** Current language code: "pl" or "en" (used by the web page). */
const char *lang_code(void);

/** Converts "pl" / "en" (case-insensitive) to LANG_PL / LANG_EN; returns -1 for an unknown code. */
int lang_from_code(const char *code);
