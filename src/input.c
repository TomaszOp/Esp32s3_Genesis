/*
 * input.c - physical buttons on GPIO, combined with the web pads (see input.h).
 */
#include "input.h"
#include "board.h"
#include "webpad.h"
#include "settings.h"
#include "log.h"
#include <stdbool.h>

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

// Physical buttons only, as a mask
static uint32_t gpio_read(void)
{
    // Read once per frame (60 Hz); this alone filters out contact bounce.
    uint32_t state = 0;
    for (int i = 0; i < NPINS; i++)
        if (gpio_get_level(pins[i]) == 0)
            state |= 1u << i;
    return state;
}

uint32_t input_read(void) { return gpio_read() | webpad_buttons(); }   // physical buttons + web pad 1

uint32_t input_read_p2(void) { return webpad_buttons_pad(2); }

// ------------------------------------------------------------------ analog stick -> pulses
#define PULSE_FRAMES  2    // length of a pulse; 1 would be missed by games that read the pad every other frame
#define STRENGTH_MIN  20   // [%] a slighter tilt still moves, one pulse in five

// Pulse generator of one axis (left/right or up/down)
typedef struct {
    uint32_t dir;   // direction in the previous frame, 0 = centre
    int acc;        // collected strength; 100 = time for a pulse
    int left;       // frames left in the current step
    bool on;        // the direction is pressed in the current step
} axis_t;

// Returns dir when it is pressed in this frame, otherwise 0. strength: 1..100 %.
static uint32_t axis_step(axis_t *a, uint32_t dir, int strength)
{
    if (dir != a->dir) {             // new direction: the first pulse starts at once
        a->dir = dir;
        a->acc = 100 - strength;
        a->left = 0;
    }
    if (!dir) return 0;
    if (strength >= 100) {           // full strength: held all the time
        a->left = 0;
        return dir;
    }
    if (a->left == 0) {
        a->left = PULSE_FRAMES;
        a->acc += strength;
        a->on = a->acc >= 100;
        if (a->on) a->acc -= 100;
    }
    a->left--;
    return a->on ? dir : 0;
}

// Strength of an axis [%] from the tilt (1..100) and the sensitivity of this axis
static int strength(int tilt, int sens, bool analog)
{
    int s = sens;
    if (analog)
        s = sens * (STRENGTH_MIN + (100 - STRENGTH_MIN) * tilt / 100) / 100;
    return s < STRENGTH_MIN ? STRENGTH_MIN : s;
}

uint32_t input_game(int player, uint32_t raw)
{
    static axis_t axes[2][2];   // [player][0 = left/right, 1 = up/down]
    const uint32_t LR = (1u << BTN_LEFT) | (1u << BTN_RIGHT), UD = (1u << BTN_UP) | (1u << BTN_DOWN);
    int tilt;
    uint32_t dirs = webpad_stick(player, &tilt) & raw;
    if (player == 1) dirs &= ~gpio_read();   // a physical button is always held
    const pad_cfg_t *cfg = &settings.pad[player - 1];
    axis_t *a = axes[player - 1];
    return (raw & ~dirs) | axis_step(&a[0], dirs & LR, strength(tilt, cfg->sens_x, cfg->analog))
                         | axis_step(&a[1], dirs & UD, strength(tilt, cfg->sens_y, cfg->analog));
}
