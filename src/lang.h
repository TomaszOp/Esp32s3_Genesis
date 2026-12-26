/*
 * lang.h - user interface strings (LCD menu, information screen, web server errors)
 * in Polish, English, Spanish, French, German, Czech and Russian,
 * modelled on Esp32s3_c64Frodo.
 *
 * Each row is X(ID, "polski", "english", "español", "français", "deutsch", "čeština", "русский").
 * To add a string, add a row and use T(L_ID) in the code. The menu font (menu_font.h)
 * has the letters of all these languages, so they can be used freely. One menu line
 * holds 40 characters.
 * Web page strings are in lang_xx.json (one file per language, the same keys in each).
 *
 * Default language: DEF_LANG in board.h. The choice made in the menu (Settings ->
 * Language) or on the web page is stored in NVS and overrides the default.
 * Console logs stay in Polish.
 */
#pragma once

/** Language numbers, stored in settings.lang and in NVS: add new ones only at the end. */
enum { LANG_PL = 0, LANG_EN, LANG_ES, LANG_FR, LANG_DE, LANG_CS, LANG_RU, LANG_COUNT };

/* String table: X(id, pl, en, es, fr, de, cs, ru). Expanded into the lang_str_t enum below
 * and into the string table in lang.c. */

#define LANG_STRINGS(X) \
    /* ---- general ---- */ \
    X(L_ON,            "wł.",                          "on", \
      "sí", "oui", "ein", "zap.", "вкл.") \
    X(L_OFF,           "wył.",                         "off", \
      "no", "non", "aus", "vyp.", "выкл.") \
    X(L_BACK,          "Wróć",                         "Back", \
      "Volver", "Retour", "Zurück", "Zpět", "Назад") \
    /* ---- main menu ---- */ \
    X(L_M_RESUME,      "Wróć do gry",                  "Back to game", \
      "Volver al juego", "Retour au jeu", "Zurück zum Spiel", "Zpět do hry", "Вернуться в игру") \
    X(L_M_GAMES,       "Wybierz grę",                  "Choose game", \
      "Elegir juego", "Choisir un jeu", "Spiel wählen", "Vybrat hru", "Выбрать игру") \
    X(L_M_SAVE,        "Zapisz stan",                  "Save state", \
      "Guardar estado", "Sauver l'état", "Stand speichern", "Uložit stav", "Сохранить") \
    X(L_M_LOAD,        "Wczytaj stan",                 "Load state", \
      "Cargar estado", "Charger l'état", "Stand laden", "Načíst stav", "Загрузить") \
    X(L_M_RESET,       "Reset gry",                    "Reset game", \
      "Reiniciar juego", "Redémarrer le jeu", "Spiel neu starten", "Restartovat hru", "Перезапустить игру") \
    X(L_M_SETTINGS,    "Ustawienia",                   "Settings", \
      "Ajustes", "Paramètres", "Einstellungen", "Nastavení", "Настройки") \
    X(L_M_INFO,        "Informacje",                   "Information", \
      "Información", "Informations", "Informationen", "Informace", "Информация") \
    X(L_M_HELP0,       " ▲▼ wybór  A/START OK",          " ▲▼ select  A/START OK", \
      " ▲▼ elegir  A/START OK", " ▲▼ choix  A/START OK", " ▲▼ Auswahl  A/START OK", " ▲▼ výběr  A/START OK", " ▲▼ выбор  A/START OK") \
    X(L_M_HELP,        " ▲▼ wybór  ◀▶ slot  A/START OK  MENU gra", " ▲▼ select ◀▶ slot  A/START OK MENU game", \
      " ▲▼ menú ◀▶ ranura A/START OK MENU juego", " ▲▼ choix  ◀▶ slot  A/START OK  MENU jeu", " ▲▼ Wahl  ◀▶ Slot A/START OK MENU Spiel", " ▲▼ výběr  ◀▶ slot  A/START OK  MENU hra", " ▲▼ выбор  ◀▶ слот A/START OK MENU игра") \
    X(L_SLOT_SAVED,    "slot %d (zapis)",              "slot %d (saved)", \
      "ranura %d (usada)", "slot %d (occupé)", "Slot %d (belegt)", "slot %d (uložen)", "слот %d (занят)") \
    X(L_SLOT_EMPTY,    "slot %d (pusty)",              "slot %d (empty)", \
      "ranura %d (vacía)", "slot %d (vide)", "Slot %d (leer)", "slot %d (prázdný)", "слот %d (пуст)") \
    X(L_NO_GAME,       "Brak gry - wybierz grę z listy", "No game - choose one from the list", \
      "Sin juego: elige uno de la lista", "Aucun jeu : choisissez dans la liste", "Kein Spiel - bitte eins auswählen", "Žádná hra - vyberte ji ze seznamu", "Нет игры - выберите из списка") \
    X(L_SAVE_TITLE,    "Zapis stanu",                  "Save state", \
      "Guardar estado", "Sauvegarde", "Stand speichern", "Uložení stavu", "Сохранение") \
    X(L_SAVING,        "Zapisuję...",                  "Saving...", \
      "Guardando...", "Sauvegarde...", "Speichern...", "Ukládám...", "Сохраняю...") \
    X(L_SAVED_SLOT,    "Zapisano stan w slocie %d",    "State saved in slot %d", \
      "Estado guardado en la ranura %d", "État sauvegardé dans le slot %d", "Stand in Slot %d gespeichert", "Stav uložen do slotu %d", "Сохранено в слот %d") \
    X(L_SAVE_ERR,      "Błąd zapisu stanu",            "State save error", \
      "Error al guardar el estado", "Erreur de sauvegarde", "Fehler beim Speichern", "Chyba při ukládání stavu", "Ошибка сохранения") \
    X(L_SLOT_IS_EMPTY, "Slot %d jest pusty",           "Slot %d is empty", \
      "La ranura %d está vacía", "Le slot %d est vide", "Slot %d ist leer", "Slot %d je prázdný", "Слот %d пуст") \
    X(L_LOAD_TITLE,    "Odczyt stanu",                 "Load state", \
      "Cargar estado", "Chargement", "Stand laden", "Načtení stavu", "Загрузка") \
    X(L_LOADING,       "Wczytuję...",                  "Loading...", \
      "Cargando...", "Chargement...", "Laden...", "Načítám...", "Загружаю...") \
    X(L_LOAD_ERR,      "Błąd odczytu stanu",           "State load error", \
      "Error al cargar el estado", "Erreur de chargement", "Fehler beim Laden", "Chyba při načítání stavu", "Ошибка загрузки") \
    /* ---- game list ---- */ \
    X(L_NO_SD,         "Brak katalogu %s",             "No folder %s", \
      "No existe la carpeta %s", "Dossier %s introuvable", "Ordner %s fehlt", "Chybí složka %s", "Нет папки %s") \
    X(L_NO_GAMES,      "Brak gier w %s",               "No games in %s", \
      "No hay juegos en %s", "Aucun jeu dans %s", "Keine Spiele in %s", "Žádné hry v %s", "Нет игр в %s") \
    X(L_GAMES_TITLE,   "Gry na karcie SD (%d)",        "Games on SD card (%d)", \
      "Juegos en la tarjeta SD (%d)", "Jeux sur la carte SD (%d)", "Spiele auf der SD-Karte (%d)", "Hry na SD kartě (%d)", "Игры на SD-карте (%d)") \
    X(L_GAMES_FLASH,   "Gry we flash (%d)",            "Games in flash (%d)", \
      "Juegos en la flash (%d)", "Jeux en mémoire flash (%d)", "Spiele im Flash (%d)", "Hry ve flash (%d)", "Игры во flash (%d)") \
    X(L_GAMES_HELP,    " ▲▼ wybór ◀▶ strona A/START graj  B wróć", " ▲▼ select ◀▶ page  A/START play  B back", \
      " ▲▼ elegir ◀▶ pág. A/START jugar B atrás", " ▲▼ choix ◀▶ page A/START jouer B retour", " ▲▼ Wahl ◀▶ Seite A/START los B zurück", " ▲▼ výběr ◀▶ strana A/START hrát B zpět", " ▲▼ выбор ◀▶ стр. A/START игра B назад") \
    X(L_GAME_LOADING,  "Wczytywanie gry",              "Loading game", \
      "Cargando juego", "Chargement du jeu", "Spiel wird geladen", "Načítání hry", "Загрузка игры") \
    X(L_GAME_ERR,      "Nie udało się wczytać gry (za duża?)", "Could not load the game (too big?)", \
      "No se pudo cargar (¿muy grande?)", "Jeu non chargé (trop gros ?)", "Spiel nicht geladen (zu groß?)", "Hru nelze načíst (moc velká?)", "Игра не загружена (велика?)") \
    /* ---- settings ---- */ \
    X(L_S_TITLE,       "Ustawienia",                   "Settings", \
      "Ajustes", "Paramètres", "Einstellungen", "Nastavení", "Настройки") \
    X(L_S_HELP,        " ▲▼ wybór  ◀▶ zmiana  B wróć  MENU gra", " ▲▼ select  ◀▶ change  B back  MENU game", \
      " ▲▼ elegir ◀▶ cambiar B atrás MENU juego", " ▲▼ choix ◀▶ modifier B retour MENU jeu", " ▲▼ Wahl ◀▶ ändern B zurück MENU Spiel", " ▲▼ výběr  ◀▶ změna  B zpět  MENU hra", " ▲▼ выбор ◀▶ изменить B назад MENU игра") \
    X(L_S_VOLUME,      "Głośność",                     "Volume", \
      "Volumen", "Volume", "Lautstärke", "Hlasitost", "Громкость") \
    X(L_S_BRIGHT,      "Jasność ekranu",               "Screen brightness", \
      "Brillo de pantalla", "Luminosité de l'écran", "Bildschirmhelligkeit", "Jas displeje", "Яркость экрана") \
    X(L_S_SKIP,        "Pomijanie klatek",             "Frame skip", \
      "Salto de fotogramas", "Saut d'images", "Bilder überspringen", "Přeskakování snímků", "Пропуск кадров") \
    X(L_S_WIFI,        "Wi-Fi i pad WWW",              "Wi-Fi and web pad", \
      "Wi-Fi y mando web", "Wi-Fi et manette web", "Wi-Fi und Web-Pad", "Wi-Fi a webový ovladač", "Wi-Fi и веб-геймпад") \
    X(L_S_REGION,      "Region konsoli",               "Console region", \
      "Región de la consola", "Région de la console", "Konsolenregion", "Region konzole", "Регион консоли") \
    X(L_S_LCDTEST,     "Test LCD przy starcie",        "LCD test at boot", \
      "Prueba LCD al inicio", "Test LCD au démarrage", "LCD-Test beim Start", "Test LCD při startu", "Тест LCD при старте") \
    X(L_S_LANG,        "Język / Language",             "Language / Język", \
      "Idioma / Language", "Langue / Language", "Sprache / Language", "Jazyk / Language", "Язык / Language") \
    X(L_S_DEFAULTS,    "Przywróć domyślne",            "Restore defaults", \
      "Restaurar valores iniciales", "Rétablir les valeurs par défaut", "Standardwerte wiederherstellen", "Obnovit výchozí nastavení", "Сбросить настройки") \
    X(L_LANG_NAME,     "polski",                       "English", \
      "español", "français", "Deutsch", "čeština", "русский") \
    X(L_REG_AUTO,      "auto",                         "auto", \
      "auto", "auto", "auto", "auto", "авто") \
    X(L_REG_USA,       "USA",                          "USA", \
      "EE. UU.", "USA", "USA", "USA", "США") \
    X(L_REG_EUROPE,    "Europa",                       "Europe", \
      "Europa", "Europe", "Europa", "Evropa", "Европа") \
    X(L_REG_JAPAN,     "Japonia",                      "Japan", \
      "Japón", "Japon", "Japan", "Japonsko", "Япония") \
    X(L_DEFAULTS_DONE, "Przywrócono ustawienia domyślne", "Default settings restored", \
      "Valores iniciales restaurados", "Valeurs par défaut rétablies", "Standardwerte wiederhergestellt", "Výchozí nastavení obnoveno", "Настройки сброшены") \
    X(L_SKIP_HINT,     "0 = najpłynniej, 3 = najszybciej", "0 = smoothest, 3 = fastest", \
      "0 = más fluido, 3 = más rápido", "0 = plus fluide, 3 = plus rapide", "0 = am flüssigsten, 3 = am schnellsten", "0 = nejplynulejší, 3 = nejrychlejší", "0 = плавнее всего, 3 = быстрее всего") \
    X(L_WIFI_ON,       "Wi-Fi włączone",               "Wi-Fi on", \
      "Wi-Fi activado", "Wi-Fi activé", "Wi-Fi eingeschaltet", "Wi-Fi zapnuto", "Wi-Fi включён") \
    X(L_WIFI_OFF,      "Wi-Fi wył.: pad WWW nie działa", "Wi-Fi off: web pad disabled", \
      "Wi-Fi apagado: sin mando web", "Wi-Fi coupé : manette web inactive", "Wi-Fi aus: Web-Pad ohne Funktion", "Wi-Fi vypnuto: ovladač nefunguje", "Wi-Fi выключен: геймпад не работает") \
    X(L_REGION_HINT,   "Region zadziała po resecie gry", "Region applies after game reset", \
      "La región cambia al reiniciar el juego", "Actif après redémarrage du jeu", "Region gilt nach Neustart des Spiels", "Region se změní po restartu hry", "Регион сменится после перезапуска") \
    X(L_REGION_CHANGED,"Region zmieniony: użyj \"Reset gry\"", "Region changed: use \"Reset game\"", \
      "Región nueva: usa \"Reiniciar juego\"", "Région : faites \"Redémarrer le jeu\"", "Neue Region: \"Spiel neu starten\"", "Nový region: \"Restartovat hru\"", "Новый регион: \"Перезапустить игру\"") \
    /* ---- info ---- */ \
    X(L_NG_TITLE,      "Brak gier",                    "No games", \
      "No hay juegos", "Aucun jeu", "Keine Spiele", "Žádné hry", "Нет игр") \
    X(L_NG_WEB,        "Wgraj grę na stronie WWW (GRY):", "Upload a game on the web page (GAMES):", \
      "Sube un juego en la web (JUEGOS):", "Ajoutez un jeu sur la page web (JEUX):", "Spiel auf der Webseite laden (SPIELE):", "Nahrajte hru na webu (HRY):", "Загрузите игру на веб-странице (ИГРЫ):") \
    X(L_NG_SD,         "albo skopiuj ją na kartę SD.", "or copy it to the SD card.", \
      "o cópialo en la tarjeta SD.", "ou copiez-le sur la carte SD.", "oder auf die SD-Karte kopieren.", "nebo ji zkopírujte na SD kartu.", "или скопируйте её на SD-карту.") \
    X(L_NG_FLASH,      "albo: pio run -t uploadfs",    "or: pio run -t uploadfs", \
      "o bien: pio run -t uploadfs", "ou : pio run -t uploadfs", "oder: pio run -t uploadfs", "nebo: pio run -t uploadfs", "или: pio run -t uploadfs") \
    X(L_NG_WAIT,       "Lista otworzy się sama.",      "The list opens by itself.", \
      "La lista se abrirá sola.", "La liste s'ouvrira toute seule.", "Die Liste öffnet sich von selbst.", "Seznam se otevře sám.", "Список откроется сам.") \
    X(L_NG_HELP,       " B menu",                      " B menu", \
      " B menú", " B menu", " B Menü", " B menu", " B меню") \
    X(L_S_BOOT,        "Start konsoli",                "Power-on start", \
      "Al encender", "À l'allumage", "Beim Einschalten", "Po zapnutí", "При включении") \
    X(L_BOOT_LAST,     "ostatnia gra",                 "last game", \
      "último juego", "dernier jeu", "letztes Spiel", "poslední hra", "последняя игра") \
    X(L_BOOT_SELECT,   "wybór gry",                    "choose game", \
      "elegir juego", "choix du jeu", "Spielauswahl", "výběr hry", "выбор игры") \
    X(L_I_TITLE,       "Informacje",                   "Information", \
      "Información", "Informations", "Informationen", "Informace", "Информация") \
    X(L_I_HELP,        " B wróć  MENU gra",            " B back  MENU game", \
      " B atrás  MENU juego", " B retour  MENU jeu", " B zurück  MENU Spiel", " B zpět  MENU hra", " B назад  MENU игра") \
    X(L_I_GAME,        "Gra:   %s",                    "Game:  %s", \
      "Juego: %s", "Jeu :  %s", "Spiel: %s", "Hra:   %s", "Игра:  %s") \
    X(L_I_FLASH,       "(brak)",                       "(none)", \
      "(ninguno)", "(aucun)", "(keins)", "(žádná)", "(нет)") \
    X(L_I_EMU,         "Emulacja: %.1f kl/s",          "Emulation: %.1f fps", \
      "Emulación: %.1f fps", "Émulation : %.1f i/s", "Emulation: %.1f fps", "Emulace: %.1f sn./s", "Эмуляция: %.1f кадр/с") \
    X(L_I_SRAM,        "SRAM wolny: %u KB",            "SRAM free: %u KB", \
      "SRAM libre: %u KB", "SRAM libre : %u Ko", "SRAM frei: %u KB", "Volná SRAM: %u KB", "Свободно SRAM: %u КБ") \
    X(L_I_PSRAM,       "PSRAM wolny: %u KB",           "PSRAM free: %u KB", \
      "PSRAM libre: %u KB", "PSRAM libre : %u Ko", "PSRAM frei: %u KB", "Volná PSRAM: %u KB", "Свободно PSRAM: %u КБ") \
    X(L_I_CORE,        "Rdzeń: Gwenesis (retro-go), ESP32-S3", "Core: Gwenesis (retro-go), ESP32-S3", \
      "Núcleo: Gwenesis (retro-go), ESP32-S3", "Cœur : Gwenesis (retro-go), ESP32-S3", "Kern: Gwenesis (retro-go), ESP32-S3", "Jádro: Gwenesis (retro-go), ESP32-S3", "Ядро: Gwenesis (retro-go), ESP32-S3") \
    X(L_WIFI_DISABLED, "wyłączone",                    "off", \
      "desactivado", "désactivé", "aus", "vypnuto", "выключен") \
    X(L_WIFI_CONNECTING,"łączę...",                    "connecting...", \
      "conectando...", "connexion...", "verbinde...", "připojuji...", "подключение...") \
    /* ---- web server errors (webpad.c) ---- */ \
    X(L_E_SSID,          "Nazwa sieci musi mieć od 1 do 32 znaków", "Network name must be 1 to 32 characters", \
      "El nombre de la red debe tener de 1 a 32 caracteres", "Le nom du réseau doit comporter de 1 à 32 caractères", "Der Netzwerkname muss 1 bis 32 Zeichen lang sein", "Název sítě musí mít 1 až 32 znaků", "Имя сети должно содержать от 1 до 32 символов") \
    X(L_E_PASS,          "Hasło musi mieć 8-63 znaki albo być puste", "Password must be 8-63 characters or empty", \
      "La contraseña debe tener de 8 a 63 caracteres o estar vacía", "Le mot de passe doit comporter de 8 à 63 caractères ou être vide", "Das Passwort muss 8-63 Zeichen lang oder leer sein", "Heslo musí mít 8-63 znaků, nebo být prázdné", "Пароль должен содержать 8-63 символа или быть пустым") \
    X(L_E_SAVE,          "Błąd zapisu", "Save error", \
      "Error al guardar", "Erreur d'enregistrement", "Fehler beim Speichern", "Chyba při ukládání", "Ошибка сохранения") \
    X(L_E_NO_DIR,        "Brak katalogu z grami %s", "No games folder %s", \
      "No existe la carpeta de juegos %s", "Dossier des jeux %s introuvable", "Spieleordner %s fehlt", "Chybí složka s hrami %s", "Нет папки с играми %s") \
    X(L_E_NO_FILE,       "Nie ma takiego pliku", "No such file", \
      "No existe ese archivo", "Fichier introuvable", "Datei nicht gefunden", "Soubor neexistuje", "Файл не найден") \
    X(L_E_NAME,          "Zła nazwa pliku", "Bad file name", \
      "Nombre de archivo no válido", "Nom de fichier incorrect", "Ungültiger Dateiname", "Neplatný název souboru", "Неверное имя файла") \
    X(L_E_RUNNING,       "Tej gry nie można usunąć, bo jest uruchomiona", "This game is running and cannot be deleted", \
      "Este juego está en marcha y no se puede eliminar", "Ce jeu est en cours et ne peut pas être supprimé", "Dieses Spiel läuft gerade und kann nicht gelöscht werden", "Tato hra je spuštěná a nelze ji smazat", "Эта игра запущена, её нельзя удалить") \
    X(L_E_DELETE,        "Nie udało się usunąć pliku", "Could not delete the file", \
      "No se pudo eliminar el archivo", "Impossible de supprimer le fichier", "Die Datei konnte nicht gelöscht werden", "Soubor se nepodařilo smazat", "Не удалось удалить файл") \
    X(L_E_TYPE,          "Dozwolone pliki: .bin .md .gen .smd", "Allowed files: .bin .md .gen .smd", \
      "Archivos permitidos: .bin .md .gen .smd", "Fichiers autorisés : .bin .md .gen .smd", "Erlaubte Dateien: .bin .md .gen .smd", "Povolené soubory: .bin .md .gen .smd", "Разрешённые файлы: .bin .md .gen .smd") \
    X(L_E_SIZE,          "Plik jest pusty albo większy niż 4 MB", "File is empty or larger than 4 MB", \
      "El archivo está vacío o supera los 4 MB", "Le fichier est vide ou dépasse 4 Mo", "Die Datei ist leer oder größer als 4 MB", "Soubor je prázdný nebo větší než 4 MB", "Файл пуст или больше 4 МБ") \
    X(L_E_SPACE,         "Za mało wolnego miejsca", "Not enough free space", \
      "No hay suficiente espacio libre", "Espace libre insuffisant", "Nicht genug freier Speicher", "Nedostatek volného místa", "Недостаточно свободного места") \
    X(L_E_CREATE_FLASH,  "Nie mogę utworzyć pliku we flash", "Cannot create the file in flash", \
      "No se puede crear el archivo en la flash", "Impossible de créer le fichier en mémoire flash", "Die Datei kann nicht im Flash angelegt werden", "Soubor nelze vytvořit ve flash", "Не удалось создать файл во flash") \
    X(L_E_CREATE_SD,     "Nie mogę utworzyć pliku (karta SD?)", "Cannot create the file (SD card?)", \
      "No se puede crear el archivo (¿tarjeta SD?)", "Impossible de créer le fichier (carte SD ?)", "Die Datei kann nicht angelegt werden (SD-Karte?)", "Soubor nelze vytvořit (SD karta?)", "Не удалось создать файл (SD-карта?)") \
    X(L_E_UPLOAD,        "Błąd wgrywania", "Upload error", \
      "Error al subir el archivo", "Erreur d'envoi", "Fehler beim Hochladen", "Chyba při nahrávání", "Ошибка загрузки")

// String identifiers L_... (one per row of LANG_STRINGS) and L_COUNT
#define LANG_ENUM_(id, pl, en, es, fr, de, cs, ru) id,
typedef enum { LANG_STRINGS(LANG_ENUM_) L_COUNT } lang_str_t;
#undef LANG_ENUM_

/** Returns the string in the current language (settings.lang); "?" for an invalid id. */
const char *T(lang_str_t id);

/** Current language code: "pl", "en", "es", "fr", "de", "cs" or "ru" (used by the web page). */
const char *lang_code(void);

/** Converts a code such as "en" (case-insensitive) to LANG_xx; returns -1 for an unknown code. */
int lang_from_code(const char *code);
