/*
 * wifi.h - Wi-Fi for the web pad. It also runs during the game, on core 0 only.
 *
 * The network is configured on the web page (WIFI button) and stored in NVS:
 *   mode "ap"  - the ESP32 creates its own network; pad page at http://192.168.4.1
 *   mode "sta" - connects to a router; if that fails within WIFI_STA_TIMEOUT_MS it
 *                creates its own network, so the page can always be reached
 * Without an NVS entry: wifi.txt in /sd or /flash (line 1: SSID, line 2: password) means "sta";
 * without the file, "ap" with WIFI_AP_SSID / WIFI_AP_PASS from board.h.
 */
#pragma once
#include <stdbool.h>

/** Saved Wi-Fi configuration. */
typedef struct {
    bool sta;                        // true = connect to a router, false = own access point
    char ssid[33], pass[65];         // router network (sta mode)
    char ap_ssid[33], ap_pass[65];   // own network (ap mode); empty password = open network
} wifi_cfg_t;

/** Starts Wi-Fi with the saved configuration. Returns false if the driver could not start. */
bool wifi_start(void);

/** Stops Wi-Fi and frees the driver. */
void wifi_stop(void);

/** True when connected to the router (sta) or when a phone has joined the access point (ap). */
bool wifi_connected(void);

/** True while Wi-Fi is running. */
bool wifi_started(void);

/** Writes a short status, e.g. "Dom, 192.168.1.20", "AP Genesis, 192.168.4.1" or "off". */
void wifi_info(char *buf, int len);

/** Reads the saved configuration (it takes effect after a restart). */
void wifi_get_cfg(wifi_cfg_t *c);

/** Saves the configuration to NVS. Returns false on an NVS error. */
bool wifi_save_cfg(const wifi_cfg_t *c);
