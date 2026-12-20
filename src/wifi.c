/*
 * wifi.c - Wi-Fi in access point or router mode, configuration in NVS (see wifi.h).
 */
#include "wifi.h"
#include "board.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "log.h"
#include "lang.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

static bool started;       // Wi-Fi driver running
static bool connected;     // router: got an IP address; AP: a phone has joined
static bool sta_mode;      // true = router (station) mode, false = own access point
static char ip_str[16] = "", ssid_str[33] = "";   // page address and network name for wifi_info()

// Wi-Fi / IP event handler: reconnects in router mode and records the IP address.
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        connected = false;
        if (started && sta_mode) esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        LOGF_WIFI("Połączono, pad: http://" IPSTR, IP2STR(&e->ip_info.ip));
        snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&e->ip_info.ip));
        connected = true;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        connected = true;
        LOGF_WIFI("Telefon połączony z %s", ssid_str);
    }
}

// Legacy configuration: wifi.txt in STORAGE_MOUNT (/sd or /flash) with the SSID on line 1 and the password on line 2.
// Returns true when a network name was read.
static bool read_txt(wifi_cfg_t *c)
{
    FILE *f = fopen(STORAGE_MOUNT "/wifi.txt", "r");
    if (!f) return false;
    bool ok = fgets(c->ssid, sizeof(c->ssid), f) != NULL;
    if (!fgets(c->pass, sizeof(c->pass), f)) c->pass[0] = 0;
    fclose(f);
    c->ssid[strcspn(c->ssid, "\r\n")] = 0;
    c->pass[strcspn(c->pass, "\r\n")] = 0;
    return ok && c->ssid[0];
}

void wifi_get_cfg(wifi_cfg_t *c)
{
    // defaults: own network from board.h; then NVS ("wmode" present = saved on the web page),
    // otherwise the legacy wifi.txt (STORAGE_MOUNT)
    memset(c, 0, sizeof(*c));
    snprintf(c->ap_ssid, sizeof(c->ap_ssid), "%s", WIFI_AP_SSID);
    snprintf(c->ap_pass, sizeof(c->ap_pass), "%s", WIFI_AP_PASS);
    nvs_handle_t h;
    bool have = false;
    if (nvs_open("genesis", NVS_READONLY, &h) == ESP_OK) {
        uint8_t m;
        if (nvs_get_u8(h, "wmode", &m) == ESP_OK) {
            have = true;
            c->sta = m == 1;
            size_t n;
            n = sizeof(c->ssid);    if (nvs_get_str(h, "wssid", c->ssid, &n) != ESP_OK) c->ssid[0] = 0;
            n = sizeof(c->pass);    if (nvs_get_str(h, "wpass", c->pass, &n) != ESP_OK) c->pass[0] = 0;
            n = sizeof(c->ap_ssid); if (nvs_get_str(h, "apssid", c->ap_ssid, &n) != ESP_OK || !c->ap_ssid[0])
                snprintf(c->ap_ssid, sizeof(c->ap_ssid), "%s", WIFI_AP_SSID);
            n = sizeof(c->ap_pass); if (nvs_get_str(h, "appass", c->ap_pass, &n) != ESP_OK)
                snprintf(c->ap_pass, sizeof(c->ap_pass), "%s", WIFI_AP_PASS);
        }
        nvs_close(h);
    }
    if (!have) c->sta = read_txt(c);
    if (c->sta && !c->ssid[0]) c->sta = false;
}

bool wifi_save_cfg(const wifi_cfg_t *c)
{
    nvs_handle_t h;
    if (nvs_open("genesis", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_u8(h, "wmode", c->sta ? 1 : 0) == ESP_OK &&
              nvs_set_str(h, "wssid", c->ssid) == ESP_OK &&
              nvs_set_str(h, "wpass", c->pass) == ESP_OK &&
              nvs_set_str(h, "apssid", c->ap_ssid) == ESP_OK &&
              nvs_set_str(h, "appass", c->ap_pass) == ESP_OK &&
              nvs_commit(h) == ESP_OK;
    nvs_close(h);
    LOGF_WIFI("Zapisano ustawienia: tryb %s, sieć %s", c->sta ? "router" : "własna sieć", c->sta ? c->ssid : c->ap_ssid);
    return ok;
}

// Configures (but does not start) the access point with the saved name and password.
static void start_ap(const wifi_cfg_t *c)
{
    wifi_config_t wc = {0};
    const size_t sl = strlen(c->ap_ssid), pl = strlen(c->ap_pass);
    memcpy(wc.ap.ssid, c->ap_ssid, sl);
    wc.ap.ssid_len = sl;
    memcpy(wc.ap.password, c->ap_pass, pl);
    wc.ap.channel = WIFI_AP_CHANNEL;
    wc.ap.authmode = pl >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc.ap.max_connection = 3;
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &wc);
    sta_mode = false;
    snprintf(ssid_str, sizeof(ssid_str), "%s", c->ap_ssid);
    snprintf(ip_str, sizeof(ip_str), "192.168.4.1");
    LOGF_WIFI("Sieć %s, hasło %s, pad: http://192.168.4.1", c->ap_ssid, pl >= 8 ? c->ap_pass : "(brak)");
}

// Started in router mode: if there is still no connection after WIFI_STA_TIMEOUT_MS,
// switch to the own access point so that the web page stays reachable.
static void fallback_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(WIFI_STA_TIMEOUT_MS));
    if (started && sta_mode && !connected) {
        LOGW("wifi", "Brak połączenia z %s - tworzę własną sieć", ssid_str);
        wifi_cfg_t c;
        wifi_get_cfg(&c);
        sta_mode = false;          // the disconnect event must not reconnect any more
        esp_wifi_stop();
        start_ap(&c);
        esp_wifi_start();
        esp_wifi_set_ps(WIFI_PS_NONE);
    }
    vTaskDelete(NULL);
}

bool wifi_start(void)
{
    if (started) return true;

    // one-time setup of NVS, the network interfaces and the event handlers
    static bool once;
    if (!once) {
        esp_err_t err = nvs_flash_init();
        if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            nvs_flash_erase();
            nvs_flash_init();
        }
        esp_netif_init();
        esp_event_loop_create_default();
        esp_netif_create_default_wifi_sta();
        esp_netif_create_default_wifi_ap();
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
        once = true;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&cfg) != ESP_OK) return false;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);   // the driver must not write to flash during the game

    wifi_cfg_t c;
    wifi_get_cfg(&c);
    connected = false;
    if (c.sta) {
        // router mode: connect with the saved SSID and password
        wifi_config_t wc = {0};
        memcpy(wc.sta.ssid, c.ssid, strlen(c.ssid));
        memcpy(wc.sta.password, c.pass, strlen(c.pass));
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_set_config(WIFI_IF_STA, &wc);
        sta_mode = true;
        LOGF_WIFI("Łączenie z %s", c.ssid);
        snprintf(ssid_str, sizeof(ssid_str), "%s", c.ssid);
        ip_str[0] = 0;
    } else {
        start_ap(&c);
    }
    started = true;
    esp_wifi_start();
    esp_wifi_set_ps(WIFI_PS_NONE);   // no power saving: lowest pad latency
    // router mode: watchdog that falls back to the own network
    if (c.sta) xTaskCreatePinnedToCore(fallback_task, "wifi_fb", 3072, NULL, 2, NULL, CORE_IO);
    return true;
}

void wifi_stop(void)
{
    if (!started) return;
    started = false;
    connected = false;
    esp_wifi_stop();
    esp_wifi_deinit();
}

bool wifi_connected(void) { return connected; }
bool wifi_started(void) { return started; }

void wifi_info(char *buf, int len)
{
    if (!started)
        snprintf(buf, len, "%s", T(L_WIFI_DISABLED));
    else if (sta_mode)
        snprintf(buf, len, "%s, %s", ssid_str, ip_str[0] ? ip_str : T(L_WIFI_CONNECTING));
    else
        snprintf(buf, len, "AP %s, %s", ssid_str, ip_str);
}
