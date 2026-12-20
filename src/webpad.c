// webpad.c - HTTP server: virtual gamepad, Wi-Fi settings and ROM manager.
//   "/"      - home page with PAD 1 / PAD 2 / Wi-Fi / Games buttons
//   "/pad1"  - player 1 pad (also drives the emulator menu), "/pad2" - player 2 pad
//   "/lang.js" - page texts in the current language (L={...}); "/lang.js?set=en|pl" changes it
//   "/wifi", "/roms" - the same page (Wi-Fi settings, list of games on the SD card)
//   "/api/wifi" GET/POST, "/api/restart" POST, "/api/roms" GET,
//   "/api/run?name=", "/api/delete?name=", "/api/upload?name=" POST
//   "/ws"    - WebSocket: the phone sends 3 bytes [pad number 1|2, mask lo, mask hi]
//              (old 2-byte format = pad 1) on every change and every 0.5 s.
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
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "freertos/FreeRTOS.h"
#include <unistd.h>


// Files embedded by EMBED_TXTFILES (each ends with an extra \0)
extern const char page_start[] asm("_binary_webpad_html_start");
extern const char page_end[] asm("_binary_webpad_html_end");
extern const char lang_pl_start[] asm("_binary_lang_pl_json_start");
extern const char lang_pl_end[] asm("_binary_lang_pl_json_end");
extern const char lang_en_start[] asm("_binary_lang_en_json_start");
extern const char lang_en_end[] asm("_binary_lang_en_json_end");

// Every connection (phone) has its own state; a pad = OR of all phones with that number
#define MAX_CLIENTS 4
static struct {
    int fd;          // socket of the WebSocket connection
    uint8_t pad;     // 1 or 2, 0 = slot free / buttons released
    uint32_t mask;   // pressed buttons (input.h BTN_* bits)
} clients[MAX_CLIENTS];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;   // httpd task writes, emu task reads

// Stores the button mask of one phone (finds its slot or takes a free one).
static void client_set(int fd, int pad, uint32_t mask)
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
    }
    portEXIT_CRITICAL(&lock);
}

// Releases all buttons of a phone that disconnected.
static void client_remove(int fd)
{
    portENTER_CRITICAL(&lock);
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd == fd) { clients[i].pad = 0; clients[i].mask = 0; }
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

uint32_t webpad_buttons(void) { return webpad_buttons_pad(1); }

// GET /, /pad1, /pad2, /wifi, /roms - always the same embedded HTML page.
static esp_err_t page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, page_start, page_end - page_start - 1);   // without the trailing \0
}

// GET /lang.js - page texts: "L=" + lang_xx.json + ";" (same language as the emulator menu).
// "?set=en|pl" changes and saves the language first.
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
    const bool en = settings.lang == LANG_EN;
    const char *s = en ? lang_en_start : lang_pl_start;
    const char *e = en ? lang_en_end : lang_pl_end;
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

// Picks the message for the current language (error texts shown on the page).
static const char *tr(const char *pl, const char *en) { return settings.lang == LANG_EN ? en : pl; }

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
    httpd_resp_sendstr_chunk(req, ",\"pass\":");    json_str(req, c.pass);
    httpd_resp_sendstr_chunk(req, ",\"ap_ssid\":"); json_str(req, c.ap_ssid);
    httpd_resp_sendstr_chunk(req, ",\"ap_pass\":"); json_str(req, c.ap_pass);
    httpd_resp_sendstr_chunk(req, ",\"now\":");     json_str(req, now);
    httpd_resp_sendstr_chunk(req, "}");
    return httpd_resp_send_chunk(req, NULL, 0);
}

// POST /api/wifi - form mode=sta|ap, ssid, pass. Validates and saves to NVS;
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
        return send_err(req, "400 Bad Request", tr("Nazwa sieci musi mieć od 1 do 32 znaków", "Network name must be 1 to 32 characters"));
    if (pl > 63 || (pl > 0 && pl < 8))
        return send_err(req, "400 Bad Request", tr("Hasło musi mieć 8-63 znaki albo być puste", "Password must be 8-63 characters or empty"));
    wifi_cfg_t c;
    wifi_get_cfg(&c);
    c.sta = !strcmp(mode, "sta");
    if (c.sta) { strcpy(c.ssid, ssid); strcpy(c.pass, pass); }
    else       { strcpy(c.ap_ssid, ssid); strcpy(c.ap_pass, pass); }
    if (!wifi_save_cfg(&c)) return send_err(req, "500 Internal Server Error", tr("Błąd zapisu", "Save error"));
    return httpd_resp_sendstr(req, "OK");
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
    if (!d) return send_err(req, "500 Internal Server Error", tr("Brak katalogu z grami " ROM_DIR, "No games folder " ROM_DIR));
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
        return send_err(req, "404 Not Found", tr("Nie ma takiego pliku", "No such file"));
    emu_request_game(path);
    return httpd_resp_sendstr(req, "OK");
}

// POST /api/delete?name= - deletes a ROM (not the running one).
static esp_err_t delete_post(httpd_req_t *req)
{
    char name[200], path[300];
    if (!get_name(req, name, sizeof(name), path, sizeof(path)))
        return send_err(req, "400 Bad Request", tr("Zła nazwa pliku", "Bad file name"));
    if (!strcmp(path, emu_game_path()))
        return send_err(req, "409 Conflict", tr("Tej gry nie można usunąć, bo jest uruchomiona", "This game is running and cannot be deleted"));
    if (unlink(path) != 0)
        return send_err(req, "500 Internal Server Error", tr("Nie udało się usunąć pliku", "Could not delete the file"));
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
        return send_err(req, "400 Bad Request", tr("Dozwolone pliki: .bin .md .gen .smd", "Allowed files: .bin .md .gen .smd"));
    if (req->content_len == 0 || req->content_len > ROM_UPLOAD_MAX)
        return send_err(req, "400 Bad Request", tr("Plik jest pusty albo większy niż 4 MB", "File is empty or larger than 4 MB"));
    unsigned long long total, free_b;
    if (storage_space(&total, &free_b) && req->content_len + 16384 > free_b)
        return send_err(req, "507 Insufficient Storage", tr("Za mało wolnego miejsca", "Not enough free space"));
    mkdir(STORAGE_MOUNT "/roms", 0777);
    mkdir(ROM_DIR, 0777);
    char part[310];
    snprintf(part, sizeof(part), "%s.part", path);
    FILE *f = fopen(part, "wb");
    if (!f) return send_err(req, "500 Internal Server Error",
                            STORAGE == STORAGE_FLASH ? tr("Nie mogę utworzyć pliku we flash", "Cannot create the file in flash")
                                                     : tr("Nie mogę utworzyć pliku (karta SD?)", "Cannot create the file (SD card?)"));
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
        return send_err(req, "500 Internal Server Error", tr("Błąd wgrywania", "Upload error"));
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
    uint8_t data[4];
    httpd_ws_frame_t frame = { .payload = data };
    esp_err_t err = httpd_ws_recv_frame(req, &frame, sizeof(data));
    if (err != ESP_OK)
        return err;
    if (frame.type == HTTPD_WS_TYPE_BINARY && frame.len >= 3 && (data[0] == 1 || data[0] == 2)) {
        client_set(fd, data[0], data[1] | (data[2] << 8));
    } else if (frame.type == HTTPD_WS_TYPE_BINARY && frame.len == 2) {
        client_set(fd, 1, data[0] | (data[1] << 8));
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
    cfg.max_uri_handlers = 16;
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
    const httpd_uri_t *extra[] = { &pw, &pr, &aw, &awp, &ars, &ar, &arun, &adel, &aup };
    for (int i = 0; i < (int)(sizeof(extra) / sizeof(extra[0])); i++)
        httpd_register_uri_handler(server, extra[i]);
    httpd_register_uri_handler(server, &lang);
    httpd_register_uri_handler(server, &ws);
    running = true;
    LOGF_WEBPAD("Strona gotowa (pad 1, pad 2, Wi-Fi, gry)");
}
