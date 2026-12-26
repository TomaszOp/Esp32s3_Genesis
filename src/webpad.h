/*
 * webpad.h - web server: phone gamepads over WebSocket, game list, Wi-Fi settings.
 */
#pragma once
#include <stdint.h>

/** Starts the HTTP server on core 0 (needs wifi_start() first). Safe to call twice. */
void webpad_start(void);

/** Pad 1 buttons from all phones, as a BTN_* bit mask like input_read(). */
uint32_t webpad_buttons(void);

/** Buttons of web pad 1 or 2 (OR of every phone that uses that pad). */
uint32_t webpad_buttons_pad(int pad);

/**
 * Directions (bits 0..3) of a web pad held only by the analog stick, not by the D-pad
 * or the keyboard. *tilt = how far the stick is tilted, 0..100.
 */
uint32_t webpad_stick(int pad, int *tilt);
