#pragma GCC diagnostic ignored "-Wformat-truncation"
// menu.c - emulator menu drawn on the LCD with the 8x12 font (40 columns x 20 rows).
// Controls: up/down - select, left/right - change a value / list page,
// A or START - OK, B - back, MENU - return to the game.
// Screens: main menu, game list (ROM_DIR on the SD card or in flash), settings, info.
// The menu draws into a normal emulator frame buffer (8-bit colour indices,
// palette built from colors[]) and sends it through display_submit().
#include "menu.h"
#include "menu_font.h"
#include "board.h"
#include "display.h"
#include "input.h"
#include "audio.h"
#include "emu.h"
#include "settings.h"
#include "wifi.h"
#include "webpad.h"
#include "esp_heap_caps.h"
#include "log.h"
#include "lang.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>


#define COLS 40               // text columns (320 / 8)
#define ROWS 20               // text rows (240 / 12)
#define LINE_BYTES (2 * COLS + 16)   // buffer for one line of UTF-8 text (2 bytes per letter)
#define VALUE_BYTES 48         // buffer for a value on the right of a list
#define LIST_TOP 2            // first row of a list
#define LIST_ROWS 15          // rows 2..16
#define STATUS_ROW 18         // row of the temporary status message
#define HELP_ROW 19           // bottom bar with the key help

// colour indices used in the frame buffer (palette entries)
enum { C_BG, C_TEXT, C_SEL_BG, C_SEL, C_BAR, C_TITLE, C_DIM, C_OK, C_ERR, C_VAL };
#define RGB565(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
static const uint16_t colors[] = {
    [C_BG] = RGB565(10, 14, 40),    [C_TEXT] = RGB565(220, 220, 220),
    [C_SEL_BG] = RGB565(40, 90, 200), [C_SEL] = RGB565(255, 255, 255),
    [C_BAR] = RGB565(30, 40, 90),   [C_TITLE] = RGB565(255, 210, 80),
    [C_DIM] = RGB565(120, 130, 160), [C_OK] = RGB565(110, 230, 110),
    [C_ERR] = RGB565(255, 100, 100), [C_VAL] = RGB565(255, 210, 80),
};

// ------------------------------------------------------------------ drawing
static frame_t *fb;                  // frame being drawn (between begin() and end())
static char status_text[LINE_BYTES]; // status message shown in STATUS_ROW
static int status_color;             // its colour index
static int64_t status_until;         // esp_timer time when the message disappears

// Starts a new menu screen: takes a free frame buffer, sets the palette, clears it.
static void begin(void)
{
    while (!(fb = display_acquire()))
        vTaskDelay(1);
    for (int i = 0; i < 256; i++) {
        uint16_t c = i < (int)(sizeof(colors) / sizeof(colors[0])) ? colors[i] : 0;
        fb->palette[i] = (c << 8) | (c >> 8);   // big-endian for the ILI9341
    }
    fb->width = 320;
    fb->height = 240;
    for (int y = 0; y < 240; y++)
        memset(fb->pixels + y * FB_STRIDE, C_BG, 320);
}

// Sends the finished screen to the LCD.
static void end(void) { display_submit(fb); fb = NULL; }

// Fills nrows text rows with a colour.
static void fill_rows(int row, int nrows, int color)
{
    for (int y = row * MFONT_H; y < (row + nrows) * MFONT_H && y < 240; y++)
        memset(fb->pixels + y * FB_STRIDE, color, 320);
}

// Decodes one UTF-8 character (1-3 bytes) and advances *s.
static int utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    int c = *p++;
    if (c >= 0xE0 && p[0] && p[1]) { c = ((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F); p += 2; }
    else if (c >= 0xC0 && p[0])    { c = ((c & 0x1F) << 6) | (p[0] & 0x3F); p += 1; }
    *s = (const char *)p;
    return c;
}

// Font glyph for a code point: ASCII first, then the extra glyphs (accented and
// Cyrillic letters, arrows); unknown characters show as '?'.
static int glyph_index(int cp)
{
    if (cp >= 32 && cp < 127) return cp - 32;
    for (int i = 95; i < MFONT_N; i++)
        if (mfont_cp[i] == cp) return i;
    return '?' - 32;
}

// Draws text from column col in row row, at most maxc characters; returns the number drawn
static int text(int col, int row, const char *s, int color, int maxc)
{
    int n = 0;
    while (*s && n < maxc && col + n < COLS) {
        const uint8_t *g = mfont[glyph_index(utf8_next(&s))];
        uint8_t *base = fb->pixels + row * MFONT_H * FB_STRIDE + (col + n) * MFONT_W;
        for (int y = 0; y < MFONT_H; y++)
            for (int x = 0; x < MFONT_W; x++)
                if (g[y] & (0x80 >> x)) base[y * FB_STRIDE + x] = color;
        n++;
    }
    return n;
}

// Length of a UTF-8 string in characters.
static int utf8_len(const char *s)
{
    int n = 0;
    while (*s) { utf8_next(&s); n++; }
    return n;
}

// Draws text right-aligned (ending one column before the edge).
static void text_right(int row, const char *s, int color)
{
    text(COLS - 1 - utf8_len(s), row, s, color, COLS);
}

// Sets a status message (printf format) shown for 3 seconds.
static void set_status(int color, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(status_text, sizeof(status_text), fmt, ap);
    va_end(ap);
    status_color = color;
    status_until = esp_timer_get_time() + 3000000;
}

// Draws the title bar, the help bar and the status message if it is still active.
static void frame_chrome(const char *title, const char *help)
{
    fill_rows(0, 1, C_BAR);
    text(1, 0, title, C_TITLE, COLS - 2);
    fill_rows(HELP_ROW, 1, C_BAR);
    text(0, HELP_ROW, help, C_DIM, COLS);
    if (status_text[0] && esp_timer_get_time() < status_until)
        text(1, STATUS_ROW, status_text, status_color, COLS - 2);
}

// List screen: labels + optional values on the right, sel = selected item,
// top = first visible item (scroll position)
static void draw_list(const char *title, const char *help, const char *const *labels,
                      const char *const *values, int n, int sel, int top)
{
    begin();
    frame_chrome(title, help);
    for (int i = 0; i < LIST_ROWS && top + i < n; i++) {
        const int k = top + i, row = LIST_TOP + i;
        const bool s = k == sel;
        if (s) fill_rows(row, 1, C_SEL_BG);
        text(1, row, labels[k], s ? C_SEL : C_TEXT, values && values[k] ? 26 : COLS - 2);
        if (values && values[k]) {
            char v[64];
            snprintf(v, sizeof(v), s ? "◀ %s ▶" : "%s", values[k]);
            text_right(row, v, s ? C_SEL : C_VAL);
        }
    }
    if (top > 0) text(COLS - 2, LIST_TOP, "▲", C_DIM, 1);
    if (top + LIST_ROWS < n) text(COLS - 2, LIST_TOP + LIST_ROWS - 1, "▼", C_DIM, 1);
    end();
}

// Screen with a single message in the middle (e.g. "Loading...").
static void message_screen(const char *title, const char *msg)
{
    begin();
    frame_chrome(title, "");
    text(2, 9, msg, C_TITLE, COLS - 4);
    end();
}

// ------------------------------------------------------------------ input
// menu keys (button presses mapped by get_key)
enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_OK, K_BACK, K_MENU };
static uint32_t in_prev;   // buttons held at the previous poll (edge detection)

// Waits for a key at most timeout_ms (directions repeat when held).
// Reads the hardware buttons, both web pads and the second pad.
static int get_key(int timeout_ms)
{
    static int64_t hold_since, last_rep;
    const int64_t until = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    for (;;) {
        const uint32_t now_in = input_read() | input_read_p2();
        const uint32_t pressed = now_in & ~in_prev;
        const int64_t t = esp_timer_get_time();
        const uint32_t dirs = (1u << BTN_UP) | (1u << BTN_DOWN) | (1u << BTN_LEFT) | (1u << BTN_RIGHT);
        uint32_t ev = pressed;
        if (pressed & dirs) { hold_since = t; last_rep = t; }
        else if ((now_in & dirs) && t - hold_since > 400000 && t - last_rep > 90000) {
            ev = now_in & dirs;   // auto-repeat
            last_rep = t;
        }
        in_prev = now_in;
        if (emu_game_pending()) return K_MENU;   // game chosen on the web page: close the menu
        if (ev & (1u << BTN_MENU)) return K_MENU;
        if (ev & ((1u << BTN_A) | (1u << BTN_START) | (1u << BTN_C))) return K_OK;
        if (ev & (1u << BTN_B)) return K_BACK;
        if (ev & (1u << BTN_UP)) return K_UP;
        if (ev & (1u << BTN_DOWN)) return K_DOWN;
        if (ev & (1u << BTN_LEFT)) return K_LEFT;
        if (ev & (1u << BTN_RIGHT)) return K_RIGHT;
        if (ev & (1u << BTN_MUTE)) { settings.mute = !settings.mute; audio_set_mute(settings.mute); }
        if (t >= until) return K_NONE;
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}

// Moves the selection by d (wraps around) and scrolls the list to keep it visible.
static void move_sel(int *sel, int *top, int n, int d)
{
    *sel = (*sel + d + n) % n;
    if (*sel < *top) *top = *sel;
    if (*sel >= *top + LIST_ROWS) *top = *sel - LIST_ROWS + 1;
}

// ------------------------------------------------------------------ helpers
// File name part of a path.
static const char *base_name(const char *path)
{
    const char *b = strrchr(path, '/');
    return b ? b + 1 : path;
}

// Name of the current game without extension ("romtest" if there is no path);
// used for the save-state file names.
static void game_id(char *out, size_t len)
{
    snprintf(out, len, "%s", base_name(emu_game_path()));
    char *dot = strrchr(out, '.');
    if (dot) *dot = 0;
    if (!out[0]) snprintf(out, len, "romtest");
}

// Path of the save-state file of the current game: SAVE_DIR/<game>_<slot>.sav
static void state_path(int slot, char *out, size_t len)
{
    char id[128];
    game_id(id, sizeof(id));
    snprintf(out, len, "%s/%s_%d.sav", SAVE_DIR, id, slot);
}

// true if the file exists
static bool file_exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

// Creates SAVE_DIR with all its parent folders.
static void make_save_dir(void)
{
    char p[64];
    snprintf(p, sizeof(p), "%s", SAVE_DIR);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0777); *s = '/'; }
    mkdir(p, 0777);
}

// Copies src to dst, cut to maxc characters with ".." at the end.
static void shorten(char *dst, const char *src, int maxc)
{
    // UTF-8 is unusual in game file names; cut by bytes
    int n = strlen(src);
    if (n <= maxc) { strcpy(dst, src); return; }
    memcpy(dst, src, maxc - 2);
    strcpy(dst + maxc - 2, "..");
}

// ------------------------------------------------------------------ game list
#define MAX_GAMES 400         // games read from the folder (the rest is ignored)
#define NAME_LEN 128          // max file name length kept

// qsort comparator: case-insensitive name order
static int cmp_names(const void *a, const void *b) { return strcasecmp(a, b); }

// true if the name has a Mega Drive ROM extension
static bool is_rom(const char *n)
{
    const char *e = strrchr(n, '.');
    return e && (!strcasecmp(e, ".bin") || !strcasecmp(e, ".md") || !strcasecmp(e, ".gen") || !strcasecmp(e, ".smd"));
}

// Game list from ROM_DIR, sorted, in pages. OK loads the game.
// true = a new game was loaded
static bool games_screen(void)
{
    DIR *d = opendir(ROM_DIR);
    if (!d) {
        set_status(C_ERR, T(L_NO_SD), ROM_DIR + strlen(STORAGE_MOUNT));
        return false;
    }
    char (*names)[NAME_LEN] = heap_caps_malloc(MAX_GAMES * NAME_LEN, MALLOC_CAP_SPIRAM);
    if (!names) { closedir(d); return false; }
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < MAX_GAMES)
        if (e->d_name[0] != '.' && is_rom(e->d_name))
            snprintf(names[n++], NAME_LEN, "%s", e->d_name);
    closedir(d);
    if (!n) {
        free(names);
        set_status(C_ERR, T(L_NO_GAMES), ROM_DIR + strlen(STORAGE_MOUNT));
        return false;
    }
    qsort(names, n, NAME_LEN, cmp_names);

    const char **labels = malloc(n * sizeof(char *));
    char (*shown)[COLS] = heap_caps_malloc(n * COLS, MALLOC_CAP_SPIRAM);
    int sel = 0, top = 0;
    // ▶ marks the running game; the cursor starts on it, or with no game running
    // on the last played one (boot in "choose game" mode)
    const char *cur = emu_has_game() ? emu_game_path() : "";
    const char *last = emu_has_game() ? emu_game_path() : settings.last_rom;
    for (int i = 0; i < n; i++) {
        char tmp[COLS], path[300];
        snprintf(path, sizeof(path), "%s/%s", ROM_DIR, names[i]);
        shorten(tmp, names[i], COLS - 6);
        snprintf(shown[i], COLS, "%s %s", strcmp(path, cur) ? " " : "▶", tmp);
        labels[i] = shown[i];
        if (!strcmp(path, last)) sel = i;
    }
    move_sel(&sel, &top, n, 0);

    bool loaded = false;
    char title[LINE_BYTES];
    snprintf(title, sizeof(title), T(STORAGE == STORAGE_FLASH ? L_GAMES_FLASH : L_GAMES_TITLE), n);
    for (;;) {
        draw_list(title, T(L_GAMES_HELP), labels, NULL, n, sel, top);
        const int k = get_key(1000);
        if (k == K_UP) move_sel(&sel, &top, n, -1);
        else if (k == K_DOWN) move_sel(&sel, &top, n, +1);
        else if (k == K_LEFT) { sel = sel - LIST_ROWS < 0 ? 0 : sel - LIST_ROWS; move_sel(&sel, &top, n, 0); }
        else if (k == K_RIGHT) { sel = sel + LIST_ROWS >= n ? n - 1 : sel + LIST_ROWS; move_sel(&sel, &top, n, 0); }
        else if (k == K_BACK || k == K_MENU) break;
        else if (k == K_OK) {
            char path[300];
            snprintf(path, sizeof(path), "%s/%s", ROM_DIR, names[sel]);
            message_screen(T(L_GAME_LOADING), names[sel]);
            if (emu_load_game(path)) { loaded = true; break; }
            set_status(C_ERR, "%s", T(L_GAME_ERR));
        }
    }
    free(labels);
    free(shown);
    free(names);
    return loaded;
}

// ------------------------------------------------------------------ settings
static const lang_str_t region_names[REGION_COUNT] = {L_REG_AUTO, L_REG_USA, L_REG_EUROPE, L_REG_JAPAN};

// Settings: volume, brightness, frameskip, Wi-Fi, region, LCD test, language,
// power-on start (last game / choose game), defaults. Values change with left/right and are saved to NVS on exit.
static void settings_screen(void)
{
    enum { S_VOL, S_BRIGHT, S_SKIP, S_WIFI, S_REGION, S_LCDTEST, S_LANG, S_BOOT, S_DEFAULTS, S_BACK, S_N };
    static const lang_str_t label_ids[S_N] = {
        L_S_VOLUME, L_S_BRIGHT, L_S_SKIP, L_S_WIFI,
        L_S_REGION, L_S_LCDTEST, L_S_LANG, L_S_BOOT, L_S_DEFAULTS, L_BACK,
    };
    const char *labels[S_N];
    char v[S_N][VALUE_BYTES];
    const char *values[S_N];
    int sel = 0, top = 0;
    const int old_region = settings.region;
    for (;;) {
        snprintf(v[S_VOL], VALUE_BYTES, "%d/%d%s", settings.volume, AUDIO_VOL_MAX, audio_get_mute() ? " (mute)" : "");
        snprintf(v[S_BRIGHT], VALUE_BYTES, "%d%%", settings.brightness);
        snprintf(v[S_SKIP], VALUE_BYTES, "%d", settings.frameskip);
        snprintf(v[S_WIFI], VALUE_BYTES, "%s", T(settings.wifi ? L_ON : L_OFF));
        snprintf(v[S_REGION], VALUE_BYTES, "%s", T(region_names[settings.region]));
        snprintf(v[S_LCDTEST], VALUE_BYTES, "%s", T(settings.lcd_test ? L_ON : L_OFF));
        snprintf(v[S_LANG], VALUE_BYTES, "%s", T(L_LANG_NAME));
        snprintf(v[S_BOOT], VALUE_BYTES, "%s", T(settings.boot_mode == BOOT_SELECT ? L_BOOT_SELECT : L_BOOT_LAST));
        for (int i = 0; i < S_N; i++) labels[i] = T(label_ids[i]);
        for (int i = 0; i < S_N; i++) values[i] = (i == S_BACK || i == S_DEFAULTS) ? NULL : v[i];
        draw_list(T(L_S_TITLE), T(L_S_HELP), labels, values, S_N, sel, top);

        const int k = get_key(1000);
        int d = k == K_LEFT ? -1 : (k == K_RIGHT || k == K_OK) ? 1 : 0;
        if (k == K_UP) move_sel(&sel, &top, S_N, -1);
        else if (k == K_DOWN) move_sel(&sel, &top, S_N, +1);
        else if (k == K_BACK || k == K_MENU || (k == K_OK && sel == S_BACK)) break;
        else if (k == K_OK && sel == S_DEFAULTS) {
            const bool wifi_was = settings.wifi;
            settings_defaults();
            audio_set_volume(settings.volume);
            audio_set_mute(settings.mute);
            display_set_backlight(settings.brightness);
            if (settings.wifi != wifi_was) {
                if (settings.wifi) { if (wifi_start()) webpad_start(); }
                else wifi_stop();
            }
            set_status(C_OK, "%s", T(L_DEFAULTS_DONE));
        }
        else if (d && sel != S_DEFAULTS) switch (sel) {
            case S_VOL:
                settings.volume += d;
                settings.volume = settings.volume < 0 ? 0 : settings.volume > AUDIO_VOL_MAX ? AUDIO_VOL_MAX : settings.volume;
                audio_set_volume(settings.volume);
                settings.mute = false;
                audio_set_mute(false);
                break;
            case S_BRIGHT:
                settings.brightness += 10 * d;
                settings.brightness = settings.brightness < 10 ? 10 : settings.brightness > 100 ? 100 : settings.brightness;
                display_set_backlight(settings.brightness);
                break;
            case S_SKIP:
                settings.frameskip = (settings.frameskip + d + 4) % 4;
                set_status(C_DIM, "%s", T(L_SKIP_HINT));
                break;
            case S_WIFI:
                settings.wifi = !settings.wifi;
                if (settings.wifi) {
                    if (wifi_start()) webpad_start();
                    set_status(C_OK, "%s", T(L_WIFI_ON));
                } else {
                    wifi_stop();
                    set_status(C_ERR, "%s", T(L_WIFI_OFF));
                }
                break;
            case S_REGION:
                settings.region = (settings.region + d + REGION_COUNT) % REGION_COUNT;
                set_status(C_DIM, "%s", T(L_REGION_HINT));
                break;
            case S_LCDTEST:
                settings.lcd_test = !settings.lcd_test;
                break;
            case S_LANG:
                settings.lang = (settings.lang + d + LANG_COUNT) % LANG_COUNT;
                LOGF_MENU("Język: %s", lang_code());
                break;
            case S_BOOT:
                settings.boot_mode = settings.boot_mode == BOOT_SELECT ? BOOT_LAST_GAME : BOOT_SELECT;
                break;
        }
    }
    settings_save();
    if (settings.region != old_region)
        set_status(C_DIM, "%s", T(L_REGION_CHANGED));
}

// ------------------------------------------------------------------ info
// Info screen: game, ROM size, emulation speed, Wi-Fi, free SRAM / PSRAM (refreshed every second).
static void info_screen(void)
{
    for (;;) {
        char l[10][LINE_BYTES], tmp[64];
        int n = 0;
        shorten(tmp, base_name(emu_game_path()), COLS - 7);
        snprintf(l[n++], sizeof(l[0]), T(L_I_GAME), tmp[0] ? tmp : T(L_I_FLASH));
        snprintf(l[n++], sizeof(l[0]), "ROM:   %u KB", (unsigned)(emu_game_size() / 1024));
        snprintf(l[n++], sizeof(l[0]), T(L_I_EMU), emu_fps());
        wifi_info(tmp, sizeof(tmp));
        snprintf(l[n++], sizeof(l[0]), "Wi-Fi: %s", tmp);
        snprintf(l[n++], sizeof(l[0]), T(L_I_SRAM),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        snprintf(l[n++], sizeof(l[0]), T(L_I_PSRAM),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
        snprintf(l[n++], sizeof(l[0]), "%s", T(L_I_CORE));
        // 41 characters do not fit one 40-column line: the address goes on the next line
        snprintf(l[n++], sizeof(l[0]), "Port:");
        snprintf(l[n++], sizeof(l[0]), "  github.com/TomaszOp/Esp32s3_Genesis");

        begin();
        frame_chrome(T(L_I_TITLE), T(L_I_HELP));
        for (int i = 0; i < n; i++) text(1, LIST_TOP + i, l[i], C_TEXT, COLS - 2);
        end();
        const int k = get_key(1000);
        if (k == K_BACK || k == K_MENU || k == K_OK) return;
    }
}

// ------------------------------------------------------------------ no games
// Number of games in ROM_DIR (stops counting at 1 - only "any?" matters)
static int count_games(void)
{
    DIR *d = opendir(ROM_DIR);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while (!n && (e = readdir(d)))
        if (e->d_name[0] != '.' && is_rom(e->d_name)) n++;
    closedir(d);
    return n;
}

// Screen shown with no game running and no games in ROM_DIR: how to upload one and
// the console address. Refreshed every second.
// true = a game has appeared (open the list), false = B / MENU or a game started from the web page
static bool no_games_screen(void)
{
    for (;;) {
        if (count_games()) return true;
        char l[LINE_BYTES], w[64];
        begin();
        frame_chrome(T(L_NG_TITLE), T(L_NG_HELP));
        snprintf(l, sizeof(l), T(L_NO_GAMES), ROM_DIR + strlen(STORAGE_MOUNT));
        text(1, 3, l, C_TITLE, COLS - 2);
        text(1, 5, T(L_NG_WEB), C_TEXT, COLS - 2);
        wifi_info(w, sizeof(w));
        snprintf(l, sizeof(l), "Wi-Fi: %s", w);
        text(1, 7, l, C_VAL, COLS - 2);
        text(1, 9, T(STORAGE == STORAGE_FLASH ? L_NG_FLASH : L_NG_SD), C_TEXT, COLS - 2);
        text(1, 11, T(L_NG_WAIT), C_DIM, COLS - 2);
        end();
        const int k = get_key(1000);
        if (k == K_BACK || k == K_MENU || emu_game_pending()) return false;
    }
}

// ------------------------------------------------------------------ main menu
// Main menu: resume, games, save / load state (slot 1..N), reset, settings, info.
// With no game running (boot in "choose game" mode, or no game found) it starts
// with the game list (or the "no games" screen) and offers only games, settings
// and info. Blocks the emulator task until a game runs.
void menu_run(void)
{
    enum { M_RESUME, M_GAMES, M_SAVE, M_LOAD, M_RESET, M_SETTINGS, M_INFO, M_N };
    static const lang_str_t label_ids[M_N] = {
        L_M_RESUME, L_M_GAMES, L_M_SAVE, L_M_LOAD, L_M_RESET, L_M_SETTINGS, L_M_INFO,
    };
    static int slot = 1;
    int sel = 0, top = 0;
    in_prev = input_read() | input_read_p2();
    status_text[0] = 0;
    LOGF_MENU("Menu otwarte");

    // no game running: go straight to choosing one
    if (!emu_has_game() && !emu_game_pending()) {
        if ((count_games() || no_games_screen()) && games_screen()) goto out;
    }

    for (;;) {
        // items shown: all of them with a game running, otherwise games / settings / info
        int items[M_N], n = 0;
        const bool game = emu_has_game();
        for (int i = 0; i < M_N; i++)
            if (game || i == M_GAMES || i == M_SETTINGS || i == M_INFO) items[n++] = i;
        if (sel >= n) sel = n - 1;
        const int it = items[sel];

        char sv[2][VALUE_BYTES], path[300];
        const char *labels[M_N], *values[M_N] = {0};
        for (int i = 0; i < 2; i++) {
            state_path(slot, path, sizeof(path));
            snprintf(sv[i], VALUE_BYTES, T(file_exists(path) ? L_SLOT_SAVED : L_SLOT_EMPTY), slot);
        }
        for (int i = 0; i < n; i++) {
            labels[i] = T(label_ids[items[i]]);
            if (items[i] == M_SAVE) values[i] = sv[0];
            if (items[i] == M_LOAD) values[i] = sv[1];
        }
        char title[COLS + 1], id[64];
        game_id(id, sizeof(id));
        if (game) snprintf(title, sizeof(title), "MENU - %.30s", id);
        else snprintf(title, sizeof(title), "MENU");
        draw_list(title, T(game ? L_M_HELP : L_M_HELP0), labels, values, n, sel, top);

        const int k = get_key(1000);
        if (k == K_UP) move_sel(&sel, &top, n, -1);
        else if (k == K_DOWN) move_sel(&sel, &top, n, +1);
        else if ((k == K_LEFT || k == K_RIGHT) && (it == M_SAVE || it == M_LOAD))
            slot = (slot - 1 + (k == K_RIGHT ? 1 : 3)) % 4 + 1;
        else if (k == K_MENU || k == K_BACK || (k == K_OK && it == M_RESUME)) {
            if (emu_has_game() || emu_game_pending()) break;
            set_status(C_ERR, "%s", T(L_NO_GAME));
        } else if (k == K_OK) {
            switch (it) {
            case M_GAMES:
                if (!game && !count_games()) { if (!no_games_screen()) break; }
                if (games_screen()) goto out;
                break;
            case M_SAVE:
                make_save_dir();
                state_path(slot, path, sizeof(path));
                message_screen(T(L_SAVE_TITLE), T(L_SAVING));
                if (emu_save_state(path)) set_status(C_OK, T(L_SAVED_SLOT), slot);
                else set_status(C_ERR, "%s", T(L_SAVE_ERR));
                break;
            case M_LOAD:
                state_path(slot, path, sizeof(path));
                if (!file_exists(path)) { set_status(C_ERR, T(L_SLOT_IS_EMPTY), slot); break; }
                message_screen(T(L_LOAD_TITLE), T(L_LOADING));
                if (emu_load_state(path)) goto out;
                set_status(C_ERR, "%s", T(L_LOAD_ERR));
                break;
            case M_RESET:
                emu_reset();
                goto out;
            case M_SETTINGS:
                settings_screen();
                break;
            case M_INFO:
                info_screen();
                break;
            }
        }
    }
out:
    settings_save();
    LOGF_MENU("Powrót do gry");
}
