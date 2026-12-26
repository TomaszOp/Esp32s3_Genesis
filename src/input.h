/*
 * input.h - physical buttons (GPIO) combined with the web gamepads.
 */
#pragma once
#include <stdint.h>

/**
 * Button bits. Bits 0..7 match the Gwenesis pad button numbers
 * (gwenesis_io_pad_press_button, enum PAD_* in gwenesis_bus.h).
 */
enum {
    BTN_UP = 0, BTN_DOWN = 1, BTN_LEFT = 2, BTN_RIGHT = 3,
    BTN_B = 4, BTN_C = 5, BTN_A = 6, BTN_START = 7,
    BTN_MENU = 8,   // never sent to the game; opens the menu
    BTN_MUTE = 9,   // web pad only: toggles mute
};

/** Configures the button GPIOs as inputs with pull-ups (buttons connect to GND). */
void input_init(void);

/** Player 1: physical buttons OR web pad 1, as a bit mask (1 = pressed). */
uint32_t input_read(void);

/**
 * Buttons for the game: turns the tilt of the web pad stick into pulses, because the
 * Mega Drive pad is digital (a direction held for half of the time = about half the speed).
 * Call exactly once per emulated frame and player. The D-pad, the keyboard, the physical
 * buttons and a stick at full strength are passed unchanged.
 * player: 1 or 2, raw: mask from input_read() / input_read_p2().
 */
uint32_t input_game(int player, uint32_t raw);

/** Player 2: web pad 2 only (/pad2), as a bit mask. */
uint32_t input_read_p2(void);
