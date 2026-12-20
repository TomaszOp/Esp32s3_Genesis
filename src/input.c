/*
 * input.c - physical buttons on GPIO, combined with the web pads (see input.h).
 */
#include "input.h"
#include "board.h"
#include "webpad.h"
#include "log.h"

// GPIO of each button, indexed by its BTN_* bit number
static const gpio_num_t pins[] = {
    [BTN_UP] = BTN_PIN_UP,       [BTN_DOWN] = BTN_PIN_DOWN,
    [BTN_LEFT] = BTN_PIN_LEFT,   [BTN_RIGHT] = BTN_PIN_RIGHT,
    [BTN_B] = BTN_PIN_B,         [BTN_C] = BTN_PIN_C,
    [BTN_A] = BTN_PIN_A,         [BTN_START] = BTN_PIN_START,
    [BTN_MENU] = BTN_PIN_MENU,
};
#define NPINS (sizeof(pins) / sizeof(pins[0]))   // number of physical buttons

void input_init(void)
{
    uint64_t mask = 0;
    for (int i = 0; i < NPINS; i++)
        mask |= 1ULL << pins[i];
    gpio_config_t cfg = {
        .pin_bit_mask = mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,       // buttons pull the pin to GND
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,         // polled once per frame
    };
    gpio_config(&cfg);
    LOGF_INPUT("Przyciski: GÓRA %d, DÓŁ %d, LEWO %d, PRAWO %d, A %d, B %d, C %d, START %d, MENU %d",
               BTN_PIN_UP, BTN_PIN_DOWN, BTN_PIN_LEFT, BTN_PIN_RIGHT,
               BTN_PIN_A, BTN_PIN_B, BTN_PIN_C, BTN_PIN_START, BTN_PIN_MENU);
}

uint32_t input_read(void)
{
    // Read once per frame (60 Hz); this alone filters out contact bounce.
    uint32_t state = 0;
    for (int i = 0; i < NPINS; i++)
        if (gpio_get_level(pins[i]) == 0)
            state |= 1u << i;
    return state | webpad_buttons();   // physical buttons + web pad 1
}

uint32_t input_read_p2(void) { return webpad_buttons_pad(2); }
