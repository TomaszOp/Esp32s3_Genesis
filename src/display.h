/*
 * display.h - ILI9341 320x240 SPI LCD driver used by the emulator and the menu.
 *
 * The emulator draws 8-bit palette indices into a frame_t taken with display_acquire()
 * and hands it back with display_submit(). A task on core 0 converts the frame to RGB565
 * in small strips and streams them to the LCD over SPI DMA, so core 1 never waits for the LCD.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define FB_STRIDE   320          // bytes per frame buffer line (Gwenesis always uses a 320-byte stride)
#define FB_LINES    241          // lines allocated per frame buffer (240 + 1 spare)
#define FB_OFFSET   160          // spare bytes before the buffer: the VDP in H32 mode clears 32 px before a line

/** One frame buffer: what the VDP (or the menu) draws and the display task sends. */
typedef struct {
    uint8_t *pixels;             // 8-bit palette indices, FB_STRIDE bytes per line
    uint16_t palette[256];       // palette as RGB565 big-endian (ready to send to the LCD)
    int width, height;           // picture size: 320 or 256 x 224 or 240 (centred on the LCD)
} frame_t;

#define FRAME_COUNT 3             // triple buffering: one being sent, one pending, one being drawn

/** Initialises SPI, the ILI9341, frame buffers, DMA strips, backlight PWM and the display task. */
void display_init(void);

/** Sets the LCD backlight brightness, 0..100 %. */
void display_set_backlight(int percent);

/** Fills the whole LCD with black (blocking). */
void display_clear(void);

/** Shows a test picture ("LCD OK" and 8 colour bars) for `ms` milliseconds (blocking). */
void display_test(int ms);

/**
 * Returns a free frame buffer to draw into, or NULL when the LCD already has a frame
 * waiting or no buffer is free; in that case drawing the frame would be wasted work.
 */
frame_t *display_acquire(void);

/** Queues a drawn frame for sending (non-blocking). An older pending frame is dropped. */
void display_submit(frame_t *frame);

/** Sends a rectangle of RGB565 big-endian pixels (blocking); for the menu and messages. */
void display_blit(int x, int y, int w, int h, const uint16_t *pixels);

/** Average time to send one frame to the LCD [us] (for the [stat] log). */
uint32_t display_send_time_us(void);
