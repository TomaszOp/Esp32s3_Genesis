// webpad.c - HTTP server: virtual gamepad, Wi-Fi settings and ROM manager.
//   "/"      - home page with PAD 1 / PAD 2 / Wi-Fi / Games buttons
//   "/pad1"  - player 1 pad (also drives the emulator menu), "/pad2" - player 2 pad
//   "/lang.js" - page texts in the current language (L={...}); "/lang.js?set=en" (pl, es, fr, de, cs, ru) changes it
//   "/wifi", "/roms", "/settings" - the same page (Wi-Fi, list of games, pad settings)
//   "/api/wifi" GET/POST, "/api/restart" POST, "/api/roms" GET,
//   "/api/pad?pad=1|2" GET/POST (settings of one pad),
//   "/api/run?name=", "/api/delete?name=", "/api/upload?name=" POST
//   "/ws"    - WebSocket: the phone sends 5 bytes [pad number 1|2, mask lo, mask hi,
//              directions held only by the stick, stick tilt 0..100]
//              (3 bytes = no stick, old 2-byte format = pad 1) on every change and every 0.5 s.
// All pages are one file, webpad.html (embedded in the firmware via EMBED_TXTFILES);
// the JavaScript picks the view from the URL path.
#include "webpad.h"
#include "board.h"
#include "esp_http_server.h"
#include "log.h"
#include "lang.h"
#include "settings.h"
#include "wifi.h"
#include "emu.h"
#include "storage.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_vfs_fat.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "freertos/FreeRTOS.h"
#include <unistd.h>


// Files embedded by EMBED_TXTFILES (each ends with an extra \0)
extern const char page_start[] asm("_binary_webpad_html_start");
extern const char page_end[] asm("_binary_webpad_html_end");
#define LANG_FILE(xx) \
    extern const char lang_##xx##_start[] asm("_binary_lang_" #xx "_json_start"); \
    extern const char lang_##xx##_end[] asm("_binary_lang_" #xx "_json_end");
LANG_FILE(pl)
LANG_FILE(en)
LANG_FILE(es)
LANG_FILE(fr)
LANG_FILE(de)
LANG_FILE(cs)
LANG_FILE(ru)

// page texts of every language, by LANG_xx
static const struct { const char *start, *end; } lang_files[LANG_COUNT] = {
    [LANG_PL] = { lang_pl_start, lang_pl_end },
    [LANG_EN] = { lang_en_start, lang_en_end },
    [LANG_ES] = { lang_es_start, lang_es_end },
    [LANG_FR] = { lang_fr_start, lang_fr_end },
    [LANG_DE] = { lang_de_start, lang_de_end },
    [LANG_CS] = { lang_cs_start, lang_cs_end },
    [LANG_RU] = { lang_ru_start, lang_ru_end },
};

// Every connection (phone) has its own state; a pad = OR of all phones with that number
#define MAX_CLIENTS 4
static struct {
    int fd;          // socket of the WebSocket connection
    uint8_t pad;     // 1 or 2, 0 = slot free / buttons released
    uint32_t mask;   // pressed buttons (input.h BTN_* bits), stick directions included
    uint8_t stick;   // directions (bits 0..3 of mask) held only by the stick
    uint8_t tilt;    // stick tilt 0..100
} clients[MAX_CLIENTS];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;   // httpd task writes, emu task reads

// Stores the button mask of one phone (finds its slot or takes a free one).
static void client_set(int fd, int pad, uint32_t mask, uint8_t stick, uint8_t tilt)
{
    portENTER_CRITICAL(&lock);
    int slot = -1;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == fd && clients[i].pad) { slot = i; break; }
        if (slot < 0 && !clients[i].pad) slot = i;
    }
    if (slot >= 0) {
        clients[slot].fd = fd;
        clients[slot].pad = pad;
        clients[slot].mask = mask;
        clients[slot].stick = stick & mask & 0x0F;
        clients[slot].tilt = tilt > 100 ? 100 : tilt;
    }
    portEXIT_CRITICAL(&lock);
}

// Releases all buttons of a phone that disconnected.
static void client_remove(int fd)
{
    portENTER_CRITICAL(&lock);
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd == fd) { clients[i].pad = 0; clients[i].mask = 0; clients[i].stick = 0; }
    portEXIT_CRITICAL(&lock);
}

uint32_t webpad_buttons_pad(int pad)
{
    uint32_t m = 0;
    portENTER_CRITICAL(&lock);
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].pad == pad) m |= clients[i].mask;
    portEXIT_CRITICAL(&lock);
    return m;
}

uint32_t webpad_stick(int pad, int *tilt)
{
    uint32_t stick = 0, held = 0;
    int t = 0;
    portENTER_CRITICAL(&lock);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].pad != pad) continue;
        held |= clients[i].mask & ~(uint32_t)clients[i].stick;   // D-pad or keyboard, maybe on another phone
        stick |= clients[i].stick;
        if (clients[i].stick && clients[i].tilt > t) t = clients[i].tilt;
    }
    portEXIT_CRITICAL(&lock);
    *tilt = t;
    return stick & ~held;
}

uint32_t webpad_buttons(void) { return webpad_buttons_pad(1); }

// GET /, /pad1, /pad2, /wifi, /roms, /settings - always the same embedded HTML page.
static esp_err_t page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, page_start, page_end - page_start - 1);   // without the trailing \0
}

// GET /lang.js - page texts: "L=" + lang_xx.json + ";" (same language as the emulator menu).
// "?set=en" (or another code from lang.c) changes and saves the language first.
static esp_err_t lang_get(httpd_req_t *req)
{
    char q[16], v[4];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK &&
        httpd_query_key_value(q, "set", v, sizeof(v)) == ESP_OK) {
        const int l = lang_from_code(v);
        if (l >= 0 && l != settings.lang) {
            settings.lang = l;
            settings_save();
            LOGF_WEBPAD("Język zmieniony ze strony: %s", lang_code());
        }
    }
    const int l = lang_from_code(lang_code());
    const char *s = lang_files[l].start, *e = lang_files[l].end;
    httpd_resp_set_type(req, "application/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_send_chunk(req, "L=", 2);
    httpd_resp_send_chunk(req, s, e - s - 1);   // without the trailing \0
    httpd_resp_send_chunk(req, ";", 1);
    return httpd_resp_send_chunk(req, NULL, 0);
}

// ------------------------------------------------------------------ API of the Wi-Fi and games pages
// In-place decoding of %XX and '+' (form bodies and URL parameters)
static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && s[1] && s[2]) {
            char h[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(h, NULL, 16);
            s += 2;
        } else *o++ = *s;
    }
    *o = 0;
}

// Sends an HTTP error with a plain-text message (shown by the page).
static esp_err_t send_err(httpd_req_t *req, const char *status, const char *msg)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, msg);
}

// Sends v as a JSON string (in quotes, with " \ and control characters escaped)
static void json_str(httpd_req_t *req, const char *v)
{
    char b[160];
    int n = 0;
    b[n++] = '"';
    for (; *v; v++) {
        if (n > (int)sizeof(b) - 8) { httpd_resp_send_chunk(req, b, n); n = 0; }
        const unsigned char c = *v;
        if (c == '"' || c == '\\') { b[n++] = '\\'; b[n++] = c; }
        else if (c < 0x20) n += snprintf(b + n, 8, "\\u%04x", c);
        else b[n++] = c;
    }
    b[n++] = '"';
    httpd_resp_send_chunk(req, b, n);
}

// GET /api/wifi - saved configuration and the current state ("now") as JSON.
// The passwords are never sent: anyone in the network could read them.
static esp_err_t wifi_get(httpd_req_t *req)
{
    wifi_cfg_t c;
    wifi_get_cfg(&c);
    char now[64];
    wifi_info(now, sizeof(now));
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_sendstr_chunk(req, c.sta ? "{\"mode\":\"sta\",\"ssid\":" : "{\"mode\":\"ap\",\"ssid\":");
    json_str(req, c.ssid);
    httpd_resp_sendstr_chunk(req, ",\"ap_ssid\":"); json_str(req, c.ap_ssid);
    httpd_resp_sendstr_chunk(req, ",\"now\":");     json_str(req, now);
    httpd_resp_sendstr_chunk(req, "}");
    return httpd_resp_send_chunk(req, NULL, 0);
}

// POST /api/wifi - form mode=sta|ap, ssid, pass. Validates and saves to NVS
// (an empty pass = open network, it does not keep the saved password);
// the new settings are used after a restart.
static esp_err_t wifi_post(httpd_req_t *req)
{
    char body[400], mode[8] = "", ssid[100] = "", pass[200] = "";
    if (req->content_len >= sizeof(body)) return send_err(req, "400 Bad Request", "?");
    int got = 0;
    while (got < (int)req->content_len) {
        int r = httpd_req_recv(req, body + got, req->content_len - got);
        if (r <= 0) return ESP_FAIL;
        got += r;
    }
    body[got] = 0;
    httpd_query_key_value(body, "mode", mode, sizeof(mode));
    httpd_query_key_value(body, "ssid", ssid, sizeof(ssid));
    httpd_query_key_value(body, "pass", pass, sizeof(pass));
    url_decode(ssid);
    url_decode(pass);
    const size_t sl = strlen(ssid), pl = strlen(pass);
    if (sl < 1 || sl > 32)
        return send_err(req, "400 Bad Request", T(L_E_SSID));
    if (pl > 63 || (pl > 0 && pl < 8))
        return send_err(req, "400 Bad Request", T(L_E_PASS));
    wifi_cfg_t c;
    wifi_get_cfg(&c);
    c.sta = !strcmp(mode, "sta");
    if (c.sta) { strcpy(c.ssid, ssid); strcpy(c.pass, pass); }
    else       { strcpy(c.ap_ssid, ssid); strcpy(c.ap_pass, pass); }
    if (!wifi_save_cfg(&c)) return send_err(req, "500 Internal Server Error", T(L_E_SAVE));
    return httpd_resp_sendstr(req, "OK");
}

// Reads a number lo..hi from a query string or a form body into *out.
// A missing or bad value changes nothing.
static void form_int(const char *body, const char *key, int lo, int hi, int *out)
{
    char v[8], *end;
    if (httpd_query_key_value(body, key, v, sizeof(v)) != ESP_OK) return;
    const long n = strtol(v, &end, 10);
    if (end != v && !*end && n >= lo && n <= hi) *out = n;
}

// Pad number from the ?pad= parameter, 0 = missing or bad.
static int pad_param(httpd_req_t *req)
{
    char q[32];
    int pad = 0;
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) form_int(q, "pad", 1, 2, &pad);
    return pad;
}

// GET /api/pad?pad=1|2 - settings of one pad as JSON.
static esp_err_t pad_get(httpd_req_t *req)
{
    const int pad = pad_param(req);
    if (!pad) return send_err(req, "400 Bad Request", "pad?");
    const pad_cfg_t *p = &settings.pad[pad - 1];
    char b[80];
    snprintf(b, sizeof(b), "{\"x\":%d,\"y\":%d,\"analog\":%d,\"lefty\":%d,\"min\":%d}",
             p->sens_x, p->sens_y, p->analog, p->lefty, PAD_SENS_MIN);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_sendstr(req, b);
}

// POST /api/pad?pad=1|2 - form x, y (sensitivity), analog, lefty, or reset=1 for the board.h
// defaults of this pad. Used at once and saved to NVS. Answers with the settings, like GET.
static esp_err_t pad_post(httpd_req_t *req)
{
    const int pad = pad_param(req);
    char body[100];
    if (!pad || req->content_len >= sizeof(body)) return send_err(req, "400 Bad Request", "pad?");
    int got = 0;
    while (got < (int)req->content_len) {
        int r = httpd_req_recv(req, body + got, req->content_len - got);
        if (r <= 0) return ESP_FAIL;
        got += r;
    }
    body[got] = 0;
    pad_cfg_t *p = &settings.pad[pad - 1];
    int reset = 0, analog = p->analog, lefty = p->lefty;
    form_int(body, "reset", 0, 1, &reset);
    if (reset) {
        settings_pad_defaults(pad);
    } else {
        form_int(body, "x", PAD_SENS_MIN, 100, &p->sens_x);
        form_int(body, "y", PAD_SENS_MIN, 100, &p->sens_y);
        form_int(body, "analog", 0, 1, &analog);
        form_int(body, "lefty", 0, 1, &lefty);
        p->analog = analog;
        p->lefty = lefty;
    }
    settings_save();
    LOGF_WEBPAD("Pad %d: czułość %d/%d%%, stopniowanie %s, leworęczny %s", pad, p->sens_x, p->sens_y,
                p->analog ? "wł." : "wył.", p->lefty ? "tak" : "nie");
    return pad_get(req);
}

// Restarts the chip shortly after the HTTP answer has been sent.
static void restart_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(500));   // lets the answer reach the phone
    esp_restart();
}

// POST /api/restart
static esp_err_t restart_post(httpd_req_t *req)
{
    LOGF_WEBPAD("Restart ze strony WWW");
    settings_save();
    httpd_resp_sendstr(req, "OK");
    xTaskCreatePinnedToCore(restart_task, "restart", 2048, NULL, 5, NULL, CORE_IO);
    return ESP_OK;
}

// true if the name has a Mega Drive ROM extension (.bin .md .gen .smd)
static bool is_rom_name(const char *n)
{
    const char *e = strrchr(n, '.');
    return e && (!strcasecmp(e, ".bin") || !strcasecmp(e, ".md") || !strcasecmp(e, ".gen") || !strcasecmp(e, ".smd"));
}

// File name from the ?name= parameter (no folders allowed) and its full path
// in ROM_DIR. false = bad name.
static bool get_name(httpd_req_t *req, char *name, size_t len, char *path, size_t plen)
{
    char q[400];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return false;
    if (httpd_query_key_value(q, "name", name, len) != ESP_OK) return false;
    url_decode(name);
    if (!name[0] || name[0] == '.' || strchr(name, '/') || strchr(name, '\\') || strstr(name, "..")) return false;
    snprintf(path, plen, "%s/%s", ROM_DIR, name);
    return true;
}

// GET /api/roms - {"cur":running game, "entries":[{"n":name,"s":size}...], "total", "free" (bytes),
//                  "st":"sd"|"flash", "dir":"/roms/md"}
static esp_err_t roms_get(httpd_req_t *req)
{
    DIR *d = opendir(ROM_DIR);
    if (!d) {
        char msg[128];
        snprintf(msg, sizeof(msg), T(L_E_NO_DIR), ROM_DIR);
        return send_err(req, "500 Internal Server Error", msg);
    }
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    const char *cur = strrchr(emu_game_path(), '/');
    httpd_resp_sendstr_chunk(req, "{\"cur\":");
    json_str(req, cur ? cur + 1 : "");
    httpd_resp_sendstr_chunk(req, ",\"entries\":[");
    struct dirent *e;
    bool first = true;
    char path[300], num[96];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !is_rom_name(e->d_name)) continue;
        snprintf(path, sizeof(path), "%s/%s", ROM_DIR, e->d_name);
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        httpd_resp_sendstr_chunk(req, first ? "{\"n\":" : ",{\"n\":");
        first = false;
        json_str(req, e->d_name);
        snprintf(num, sizeof(num), ",\"s\":%ld}", (long)st.st_size);
        httpd_resp_sendstr_chunk(req, num);
    }
    closedir(d);
    // free space on the card / in flash, and where the games are ("sd" or "flash")
    unsigned long long total = 0, free_b = 0;
    storage_space(&total, &free_b);
    snprintf(num, sizeof(num), "],\"total\":%llu,\"free\":%llu,\"st\":", total, free_b);
    httpd_resp_sendstr_chunk(req, num);
    snprintf(num, sizeof(num), "\"%s\",\"dir\":\"%s\"}", STORAGE == STORAGE_FLASH ? "flash" : "sd",
             ROM_DIR + strlen(STORAGE_MOUNT));
    httpd_resp_sendstr_chunk(req, num);
    return httpd_resp_send_chunk(req, NULL, 0);
}

// POST /api/run?name= - asks the emulator task to load the game.
static esp_err_t run_post(httpd_req_t *req)
{
    char name[200], path[300];
    struct stat st;
    if (!get_name(req, name, sizeof(name), path, sizeof(path)) || stat(path, &st) != 0)
        return send_err(req, "404 Not Found", T(L_E_NO_FILE));
    emu_request_game(path);
    return httpd_resp_sendstr(req, "OK");
}

// POST /api/delete?name= - deletes a ROM (not the running one).
static esp_err_t delete_post(httpd_req_t *req)
{
    char name[200], path[300];
    if (!get_name(req, name, sizeof(name), path, sizeof(path)))
        return send_err(req, "400 Bad Request", T(L_E_NAME));
    if (!strcmp(path, emu_game_path()))
        return send_err(req, "409 Conflict", T(L_E_RUNNING));
    if (unlink(path) != 0)
        return send_err(req, "500 Internal Server Error", T(L_E_DELETE));
    LOGF_WEBPAD("Usunięto %s", path);
    return httpd_resp_sendstr(req, "OK");
}

// POST /api/upload?name= - raw file body written to ROM_DIR (max ROM_UPLOAD_MAX).
// The data goes to "<name>.part" first and is renamed when complete, so a partial
// file never shows up as a game; it is deleted on error.
static esp_err_t upload_post(httpd_req_t *req)
{
    char name[200], path[300];
    if (!get_name(req, name, sizeof(name), path, sizeof(path)) || !is_rom_name(name))
        return send_err(req, "400 Bad Request", T(L_E_TYPE));
    if (req->content_len == 0 || req->content_len > ROM_UPLOAD_MAX)
        return send_err(req, "400 Bad Request", T(L_E_SIZE));
    unsigned long long total, free_b;
    if (storage_space(&total, &free_b) && req->content_len + 16384 > free_b)
        return send_err(req, "507 Insufficient Storage", T(L_E_SPACE));
    mkdir(STORAGE_MOUNT "/roms", 0777);
    mkdir(ROM_DIR, 0777);
    char part[310];
    snprintf(part, sizeof(part), "%s.part", path);
    FILE *f = fopen(part, "wb");
    if (!f) return send_err(req, "500 Internal Server Error",
                            STORAGE == STORAGE_FLASH ? T(L_E_CREATE_FLASH)
                                                     : T(L_E_CREATE_SD));
    const size_t BUF = 8192;
    char *buf = heap_caps_malloc(BUF, MALLOC_CAP_SPIRAM);
    if (!buf) { fclose(f); unlink(part); return send_err(req, "500 Internal Server Error", "No memory"); }
    size_t left = req->content_len;
    bool ok = true;
    int timeouts = 0;
    while (left > 0) {
        int r = httpd_req_recv(req, buf, left < BUF ? left : BUF);
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 4) continue;   // up to ~20 s of silence
        if (r <= 0 || fwrite(buf, 1, r, f) != (size_t)r) { ok = false; break; }
        left -= r;
    }
    free(buf);
    if (fclose(f) != 0) ok = false;
    if (ok) {
        unlink(path);                          // replacing a file with the same name
        if (rename(part, path) != 0) ok = false;
    }
    if (!ok) {
        unlink(part);
        return send_err(req, "500 Internal Server Error", T(L_E_UPLOAD));
    }
    LOGF_WEBPAD("Wgrano %s (%u KB)", path, (unsigned)(req->content_len / 1024));
    return httpd_resp_sendstr(req, "OK");
}

// /ws - WebSocket with the pad state of one phone.
static esp_err_t ws_handler(httpd_req_t *req)
{
    const int fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET) {
        LOGF_WEBPAD("Telefon połączony (WebSocket, gniazdo %d)", fd);
        return ESP_OK;   // handshake
    }
    uint8_t data[8];
    httpd_ws_frame_t frame = { .payload = data };
    esp_err_t err = httpd_ws_recv_frame(req, &frame, sizeof(data));
    if (err != ESP_OK)
        return err;
    if (frame.type == HTTPD_WS_TYPE_BINARY && frame.len >= 3 && (data[0] == 1 || data[0] == 2)) {
        const bool stick = frame.len >= 5;
        client_set(fd, data[0], data[1] | (data[2] << 8), stick ? data[3] : 0, stick ? data[4] : 0);
    } else if (frame.type == HTTPD_WS_TYPE_BINARY && frame.len == 2) {
        client_set(fd, 1, data[0] | (data[1] << 8), 0, 0);
    } else if (frame.type == HTTPD_WS_TYPE_CLOSE) {
        client_remove(fd);
    }
    return ESP_OK;
}

// httpd socket close hook.
static void on_close(httpd_handle_t hd, int sockfd)
{
    client_remove(sockfd);   // phone is gone: release its buttons
    close(sockfd);
}

void webpad_start(void)
{
    static bool running;
    if (running) return;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.core_id = CORE_IO;
    cfg.stack_size = 6144;
    cfg.max_uri_handlers = 20;
    cfg.max_open_sockets = 5;     // 2 phones with WebSocket + page loading
    cfg.lru_purge_enable = true;
    cfg.close_fn = on_close;
    httpd_handle_t server;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        LOGE("webpad", "Nie udało się uruchomić serwera HTTP");
        return;
    }
    static const httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t p1 = { .uri = "/pad1", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t p2 = { .uri = "/pad2", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t pw = { .uri = "/wifi", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t pr = { .uri = "/roms", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t ps = { .uri = "/settings", .method = HTTP_GET, .handler = page_get };
    static const httpd_uri_t ap = { .uri = "/api/pad", .method = HTTP_GET, .handler = pad_get };
    static const httpd_uri_t app = { .uri = "/api/pad", .method = HTTP_POST, .handler = pad_post };
    static const httpd_uri_t aw = { .uri = "/api/wifi", .method = HTTP_GET, .handler = wifi_get };
    static const httpd_uri_t awp = { .uri = "/api/wifi", .method = HTTP_POST, .handler = wifi_post };
    static const httpd_uri_t ars = { .uri = "/api/restart", .method = HTTP_POST, .handler = restart_post };
    static const httpd_uri_t ar = { .uri = "/api/roms", .method = HTTP_GET, .handler = roms_get };
    static const httpd_uri_t arun = { .uri = "/api/run", .method = HTTP_POST, .handler = run_post };
    static const httpd_uri_t adel = { .uri = "/api/delete", .method = HTTP_POST, .handler = delete_post };
    static const httpd_uri_t aup = { .uri = "/api/upload", .method = HTTP_POST, .handler = upload_post };
    static const httpd_uri_t lang = { .uri = "/lang.js", .method = HTTP_GET, .handler = lang_get };
    static const httpd_uri_t ws = { .uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true };
    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &p1);
    httpd_register_uri_handler(server, &p2);
    const httpd_uri_t *extra[] = { &pw, &pr, &ps, &ap, &app, &aw, &awp, &ars, &ar, &arun, &adel, &aup };
    for (int i = 0; i < (int)(sizeof(extra) / sizeof(extra[0])); i++)
        httpd_register_uri_handler(server, extra[i]);
    httpd_register_uri_handler(server, &lang);
    httpd_register_uri_handler(server, &ws);
    running = true;
    LOGF_WEBPAD("Strona gotowa (pad 1, pad 2, ustawienia, Wi-Fi, gry)");
}
