// emu.c - glue between the Gwenesis core and the hardware.
// Frame loop modelled on retro-go/gwenesis/main/main.c.
//   - symbols and save-state callbacks Gwenesis expects from the frontend
//   - YM2612 offload: core 1 logs register writes, core 0 renders sound (ym_task)
//   - game loading, region, reset, save / load state (used by the menu)
//   - emu_task: buttons, menu, adaptive frameskip, 68000/Z80/VDP per scan line,
//     handing the frame to the display and the sound to core 0, statistics
#include "emu.h"
#include "board.h"
#include "display.h"
#include "audio.h"
#include "input.h"
#include "settings.h"
#include "menu.h"
#include "storage.h"
#include <sys/stat.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

// Gwenesis last: it defines its own BIT(v, idx) macro, which clashes with ESP-IDF
#undef BIT
#include "gwenesis.h"
#include "ym2612.h"


// --- Symbols Gwenesis expects from the frontend ---
extern unsigned char *VRAM;
extern int zclk;
int system_clock;        // 68000 master clock within the current frame
int scan_line;           // current VDP line
int frame_counter;       // frames emulated since start
int64_t gw_prof_ym_us;   // YM2612 synthesis time (measured in ym2612.c)

// per-frame sample buffers and their write positions / clocks
int16_t gwenesis_sn76489_buffer[AUDIO_BUFFER_LENGTH];
int sn76489_index;
int sn76489_clock;
int16_t gwenesis_ym2612_buffer[AUDIO_BUFFER_LENGTH];
int ym2612_index;
int ym2612_clock;

extern unsigned char gwenesis_vdp_regs[0x20];
extern unsigned short gwenesis_vdp_status;
extern unsigned short CRAM565[256];
extern int screen_width, screen_height;
extern int hint_pending;

// sound chips and Z80 switches (disabled = clock pushed far ahead, chip does nothing)
static bool yfm_enabled = true;
static bool sn76489_enabled = true;
static bool z80_enabled = true;

// --- Save state: simple key/length/data format, as in retro-go ---
typedef struct {
    char key[28];        // tag name from Gwenesis (e.g. "VRAM"), zero padded
    uint32_t length;     // number of data bytes that follow
} svar_t;
static FILE *state_fp;   // file open during gwenesis_save_state / gwenesis_load_state
static int state_errors; // tags missing when loading

// Gwenesis "opens" the state through these; the real file is state_fp.

SaveState *saveGwenesisStateOpenForRead(const char *fileName) { return (void *)1; }
SaveState *saveGwenesisStateOpenForWrite(const char *fileName) { return (void *)1; }

// Reads a tag from the state file. Searches from the current position and wraps
// around once, so tags may come in any order.
void saveGwenesisStateGetBuffer(SaveState *state, const char *tagName, void *buffer, int length)
{
    long start = ftell(state_fp);
    bool wrapped = false;
    svar_t var;
    while (!wrapped || ftell(state_fp) < start) {
        if (!fread(&var, sizeof(var), 1, state_fp)) {
            if (wrapped) break;
            fseek(state_fp, 0, SEEK_SET);
            wrapped = true;
            continue;
        }
        if (strncmp(var.key, tagName, sizeof(var.key)) == 0) {
            fread(buffer, var.length < length ? var.length : length, 1, state_fp);
            return;
        }
        fseek(state_fp, var.length, SEEK_CUR);
    }
    LOGW("emu", "Brak klucza %s w zapisie stanu", tagName);
    state_errors++;
}

// Appends a tag with its data to the state file.
void saveGwenesisStateSetBuffer(SaveState *state, const char *tagName, void *buffer, int length)
{
    svar_t var = {{0}, length};
    strncpy(var.key, tagName, sizeof(var.key) - 1);
    fwrite(&var, sizeof(var), 1, state_fp);
    fwrite(buffer, length, 1, state_fp);
}

// Integer variants of the two functions above.
int saveGwenesisStateGet(SaveState *state, const char *tagName)
{
    int value = 0;
    saveGwenesisStateGetBuffer(state, tagName, &value, sizeof(value));
    return value;
}

void saveGwenesisStateSet(SaveState *state, const char *tagName, int value)
{
    saveGwenesisStateSetBuffer(state, tagName, &value, sizeof(value));
}

static void audio_drain(void);
static void start_rom(void *rom, size_t size);
static void *cur_rom;            // running ROM (byte-swapped in place by Gwenesis)
static size_t cur_rom_size;
static bool cur_rom_heap;        // true = in PSRAM heap (from SD), false = in flash
static char cur_rom_path[256];   // SD path, "" = built-in ROM
static float last_fps;           // emulated frames per second (last statistics period)

bool emu_save_state(const char *path)
{
    audio_drain();
    if (!(state_fp = fopen(path, "wb"))) return false;
    state_errors = 0;
    gwenesis_save_state();
    fclose(state_fp);
    LOGF_EMU("Zapis stanu: %s%s", path, state_errors ? " (z błędami)" : "");
    return state_errors == 0;
}

bool emu_load_state(const char *path)
{
    audio_drain();
    if (!(state_fp = fopen(path, "rb"))) return false;
    state_errors = 0;
    gwenesis_load_state();
    fclose(state_fp);
    LOGF_EMU("Wczytanie stanu: %s%s", path, state_errors ? " (błędy - reset gry)" : "");
    if (state_errors) reset_emulation();
    ym_offload_sync_timers();
    return state_errors == 0;
}

void gwenesis_io_get_buttons(void) {}   // buttons are set once per frame in the loop

// --- Initialisation ---
bool emu_init(void *rom, size_t rom_size, const char *path, bool rom_on_heap)
{
    VRAM = heap_caps_malloc(VRAM_MAX_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!VRAM) {
        // Fallback PSRAM: works, but drawing will be slower
        LOGW("emu", "Brak 64 KB SRAM na VRAM - używam PSRAM (wolniej)");
        VRAM = heap_caps_malloc(VRAM_MAX_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!VRAM) return false;

    LOGF_SYS("Wolny SRAM: %u B (najw. blok %u B), PSRAM: %u B",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    cur_rom = rom;
    cur_rom_size = rom_size;
    cur_rom_heap = rom_on_heap;
    snprintf(cur_rom_path, sizeof(cur_rom_path), "%s", path ? path : "");
    if (rom)
        start_rom(rom, rom_size);   // without a ROM the emulator task opens the menu first
    return true;
}

// --- Frame loop ---
/* ---------- YM2612 synthesis + audio output on core 0 ----------
 * The emulation (core 1) records a log of YM2612 register writes for one frame,
 * and this task replays it, mixes it with the SN76489 and sends it to I2S. Two slots:
 * the emulation runs at most 2 frames ahead of the sound, and I2S still sets the 60 Hz pace. */
#define YM_LOG_MAX 8192            // max YM2612 writes logged per frame
typedef struct {
    uint32_t *log;                 // YM2612 write log of one frame (PSRAM)
    int16_t *sn;                   // copy of the SN76489 samples of that frame (PSRAM)
    int nlog, nsamples;            // log entries, samples to render
    bool sn_on;                    // SN76489 enabled (sn is valid)
} audio_slot_t;

static audio_slot_t slots[2];
static QueueHandle_t q_free, q_full;   // free slots -> core 1, filled slots -> core 0
static volatile int64_t ym_core0_us;   // YM2612 time on core 0 (statistics)

// Core 0 task: renders each filled slot and returns it to q_free.

static void ym_task(void *arg)
{
    audio_slot_t *s;
    for (;;) {
        xQueueReceive(q_full, &s, portMAX_DELAY);
        int64_t t = esp_timer_get_time();
        ym_offload_render(s->log, s->nlog, s->nsamples, gwenesis_ym2612_buffer);
        ym_core0_us += esp_timer_get_time() - t;
        audio_submit(gwenesis_ym2612_buffer, s->sn_on ? s->sn : NULL, s->nsamples);
        xQueueSend(q_free, &s, portMAX_DELAY);
    }
}

// Creates the queues, slot buffers and the ym2612 task. false = out of memory.
static bool ym_offload_start(void)
{
    q_free = xQueueCreate(2, sizeof(audio_slot_t *));
    q_full = xQueueCreate(2, sizeof(audio_slot_t *));
    if (!q_free || !q_full) return false;
    for (int i = 0; i < 2; i++) {
        slots[i].log = heap_caps_malloc(YM_LOG_MAX * sizeof(uint32_t), MALLOC_CAP_SPIRAM);
        slots[i].sn = heap_caps_malloc(AUDIO_BUFFER_LENGTH * sizeof(int16_t), MALLOC_CAP_SPIRAM);
        if (!slots[i].log || !slots[i].sn) return false;
        audio_slot_t *p = &slots[i];
        xQueueSend(q_free, &p, 0);
    }
    ym_offload_sync_timers();
    if (xTaskCreatePinnedToCore(ym_task, "ym2612", 4096, NULL, PRIO_AUDIO, NULL, CORE_IO) != pdPASS) {
        LOGE("emu", "Nie udało się utworzyć wątku YM2612 (wolny SRAM %u B)",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        return false;
    }
    return true;
}

/* ---------- Volume: MENU + up/down (or the menu), MUTE on the pad page ---------- */
static int64_t vol_save_at;   // when to save to NVS (0 = nothing to save)

// Changes the volume by d steps (clamped) and schedules a save.
static void volume_step(int d)
{
    settings.volume = settings.volume + d < 0 ? 0 : (settings.volume + d > AUDIO_VOL_MAX ? AUDIO_VOL_MAX : settings.volume + d);
    audio_set_volume(settings.volume);
    LOGF_SOUND("Głośność %d/%d", settings.volume, AUDIO_VOL_MAX);
    vol_save_at = esp_timer_get_time() + 3000000;   // save 3 s after the last change
}

// Saves the settings once the delay after the last volume / mute change has passed.
static void volume_save_pending(void)
{
    if (vol_save_at && esp_timer_get_time() > vol_save_at) {
        vol_save_at = 0;
        settings_save();
    }
}

/* ---------- Game, region, reset, save state (for the menu) ---------- */
extern unsigned char io_reg[16];   // Gwenesis I/O registers; [0] = version (region) register

static void apply_region(const uint8_t *raw)   // raw = header before the byte swap
// Sets the console region: from settings, or from the ROM header (0x1F0) in Auto mode.
{
    int r = settings.region;
    if (r == REGION_AUTO) {
        char reg[4] = {0};
        memcpy(reg, raw + 0x1F0, 3);
        r = strchr(reg, 'U') ? REGION_USA : strchr(reg, 'E') ? REGION_EUROPE :
            strchr(reg, 'J') ? REGION_JAPAN : REGION_USA;
    }
    static const uint8_t ver[REGION_COUNT] = {0x81, 0x81, 0xC1, 0x01};
    io_reg[0] = ver[r];
    LOGF_EMU("Region: %s", r == REGION_USA ? "USA (NTSC)" : r == REGION_EUROPE ? "Europa (PAL)" : "Japonia (NTSC)");
}

// Hands the ROM to Gwenesis and powers on / resets the console.
static void start_rom(void *rom, size_t size)
{
    apply_region(rom);
    load_cartridge(rom, size);   // takes the buffer (RETRO_GO), swaps bytes in place
    power_on();
    reset_emulation();
    if (q_free) ym_offload_sync_timers();
}

// Waits until core 0 has finished the queued sound (both slots free) - only then
// may core 1 touch the YM2612 state.
static void audio_drain(void)
{
    for (int i = 0; i < 100 && q_free && uxQueueMessagesWaiting(q_free) < 2; i++)
        vTaskDelay(pdMS_TO_TICKS(5));
}

// Loads a ROM from SD and starts it; on failure tries to go back to the previous game.
bool emu_load_game(const char *path)
{
    audio_drain();
    struct stat st;
    if (stat(path, &st) != 0) return false;
    // If the new game does not fit next to the old one, free the old one first
    if (cur_rom_heap && heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < (size_t)st.st_size + 0x20000) {
        heap_caps_free(cur_rom);
        cur_rom = NULL;
    }
    size_t size;
    void *rom = storage_load_rom(path, &size);
    if (!rom) {
        if (!cur_rom && cur_rom_path[0]) {   // try to go back to the previous game
            cur_rom = storage_load_rom(cur_rom_path, &cur_rom_size);
            if (cur_rom) start_rom(cur_rom, cur_rom_size);
        }
        return false;
    }
    if (cur_rom && cur_rom_heap) heap_caps_free(cur_rom);
    cur_rom = rom;
    cur_rom_size = size;
    cur_rom_heap = true;
    snprintf(cur_rom_path, sizeof(cur_rom_path), "%s", path);
    start_rom(rom, size);
    snprintf(settings.last_rom, sizeof(settings.last_rom), "%s", path);
    settings_save();
    LOGF_EMU("Gra: %s (%u KB)", path, (unsigned)(size / 1024));
    return true;
}

bool emu_has_game(void) { return cur_rom != NULL; }
const char *emu_game_path(void) { return cur_rom_path; }
size_t emu_game_size(void) { return cur_rom_size; }
float emu_fps(void) { return last_fps; }

// --- game chosen on the web page: the server task only stores the path ---
static char req_path[300];          // requested game path
static volatile bool req_pending;   // set by emu_request_game, cleared by emu_task
static portMUX_TYPE req_lock = portMUX_INITIALIZER_UNLOCKED;

void emu_request_game(const char *path)
{
    portENTER_CRITICAL(&req_lock);
    snprintf(req_path, sizeof(req_path), "%s", path);
    req_pending = true;
    portEXIT_CRITICAL(&req_lock);
}

bool emu_game_pending(void) { return req_pending; }

void emu_reset(void)
{
    audio_drain();
    if (cur_rom) {
        // the region may have changed in the settings; the header is already byte-swapped,
        // so undo the swap on a copy of the first 512 bytes
        uint8_t hdr[0x200];
        const uint8_t *r = cur_rom;
        for (int i = 0; i < 0x200; i += 2) { hdr[i] = r[i + 1]; hdr[i + 1] = r[i]; }
        apply_region(hdr);
    }
    reset_emulation();
    ym_offload_sync_timers();
}

#define FRAME_BUDGET_US 16600     // 1/60 s with a small margin
#define LAG_CREDIT_US   4000      // how much may be "saved up" in advance (then we draw more often)

// Emulator task (core 1): one loop iteration = one Mega Drive frame.
static void emu_task(void *arg)
{
    uint32_t pad = 0, pad_old = 0, pad2_old = 0;
    int64_t t_stat = esp_timer_get_time();
    int frames_emu = 0, frames_drawn = 0, skipped = 0;
    int64_t us_cpu = 0, us_render = 0;   // CPU time (without waiting for I2S) and drawing time
    int64_t us_z80 = 0;                  // Z80 time
    int64_t lag_us = 0;                  // how far the emulation is behind 60 fps [us]

    audio_slot_t *slot;

    bool menu_armed = false;   // MENU pressed without up/down: open the menu on release
    uint32_t raw_old = 0;      // buttons at the previous frame

    for (;;) {
        // --- buttons: MENU (short press) opens the menu, MENU + up/down = volume
        const uint32_t raw = input_read() | (input_read_p2() & ((1u << BTN_MENU) | (1u << BTN_MUTE)));
        const uint32_t pressed = raw & ~raw_old;
        const uint32_t M = 1u << BTN_MENU;
        if (pressed & M) menu_armed = true;
        if (pressed & (1u << BTN_MUTE)) {
            settings.mute = !settings.mute;
            audio_set_mute(settings.mute);
            LOGF_SOUND("Dźwięk %s", settings.mute ? "wyciszony" : "włączony");
            vol_save_at = esp_timer_get_time() + 3000000;
        }
        if (raw & M) {
            if (pressed & (1u << BTN_UP))   { volume_step(+1); menu_armed = false; }
            if (pressed & (1u << BTN_DOWN)) { volume_step(-1); menu_armed = false; }
        }
        volume_save_pending();
        // game requested from the web page: release all buttons and load it
        if (req_pending) {
            char p[sizeof(req_path)];
            portENTER_CRITICAL(&req_lock);
            memcpy(p, req_path, sizeof(p));
            req_pending = false;
            portEXIT_CRITICAL(&req_lock);
            for (int b = 0; b < 8; b++) {
                gwenesis_io_pad_release_button(0, b);
                gwenesis_io_pad_release_button(1, b);
            }
            pad = pad2_old = 0;
            LOGF_EMU("Gra wybrana na stronie WWW: %s", p);
            if (!emu_load_game(p)) LOGE("emu", "Nie udało się wczytać %s", p);
            skipped = 99;
            if (!emu_has_game()) { menu_run(); raw_old = input_read(); }
            continue;
        }
        // no game yet (boot in "choose game" mode, or no game found): only the menu runs
        if (!emu_has_game()) {
            menu_run();
            raw_old = input_read();
            menu_armed = false;
            skipped = 99;
            continue;
        }
        const bool open_menu = menu_armed && (raw_old & M) && !(raw & M);
        raw_old = raw;
        if (open_menu) {
            menu_armed = false;
            for (int b = 0; b < 8; b++) {
                gwenesis_io_pad_release_button(0, b);
                gwenesis_io_pad_release_button(1, b);
            }
            pad = pad2_old = 0;
            menu_run();                      // blocks until back in the game
            raw_old = input_read();
            skipped = 99;
            continue;
        }

        // waits for a free audio slot: this is where the emulation syncs with I2S (60 Hz)
        xQueueReceive(q_free, &slot, portMAX_DELAY);
        ym_offload_set_log(slot->log, YM_LOG_MAX);

        pad_old = pad;
        pad = raw;
        if (pad & M)   // MENU + up/down = volume, not passed to the game
            pad &= ~((1u << BTN_UP) | (1u << BTN_DOWN));
        pad = input_game(1, pad);      // stick tilt -> pulses, only for the game
        if (pad != pad_old) {
            for (int b = 0; b < 8; b++) {
                if (pad & (1u << b)) gwenesis_io_pad_press_button(0, b);
                else                 gwenesis_io_pad_release_button(0, b);
            }
        }
        const uint32_t p2 = input_game(2, input_read_p2());
        if (p2 != pad2_old) {
            for (int b = 0; b < 8; b++) {
                if (p2 & (1u << b)) gwenesis_io_pad_press_button(1, b);
                else                gwenesis_io_pad_release_button(1, b);
            }
            pad2_old = p2;
        }

        const int64_t t_frame = esp_timer_get_time();

        // Draw when the minimum frameskip has passed, the emulation is not late (lag <= 0)
        // and the LCD has no frame waiting. Lag = sum of (frame time - 16.7 ms):
        // when frames with drawing do not fit the budget, the next one runs without drawing,
        // so the game always runs at 60 fps (frame skipping adapts by itself).
        // After 3 skipped frames we draw anyway.
        frame_t *f = (skipped >= settings.frameskip && (lag_us <= 0 || skipped >= 3)) ? display_acquire() : NULL;
        const bool draw = f != NULL;
        skipped = draw ? 0 : skipped + 1;

        const int lines_per_frame = REG1_PAL ? LINES_PER_FRAME_PAL : LINES_PER_FRAME_NTSC;
        int hint_counter = gwenesis_vdp_regs[10];

        screen_width = REG12_MODE_H40 ? 320 : 256;
        screen_height = REG1_PAL ? 240 : 224;

        if (draw)
            gwenesis_vdp_set_buffer((unsigned short *)f->pixels);
        gwenesis_vdp_render_config();

        system_clock = 0;
        zclk = z80_enabled ? 0 : 0x1000000;
        ym2612_clock = yfm_enabled ? 0 : 0x1000000;
        ym2612_index = 0;
        sn76489_clock = sn76489_enabled ? 0 : 0x1000000;
        sn76489_index = 0;
        scan_line = 0;

        // one scan line at a time: 68000, Z80, sound chips, VDP line, interrupts
        while (scan_line < lines_per_frame) {
            m68k_run(system_clock + VDP_CYCLES_PER_LINE);
            int64_t tz = esp_timer_get_time();
            z80_run(system_clock + VDP_CYCLES_PER_LINE);
            us_z80 += esp_timer_get_time() - tz;

            if (GWENESIS_AUDIO_ACCURATE == 0) {
                gwenesis_SN76489_run(system_clock + VDP_CYCLES_PER_LINE);
                ym2612_run(system_clock + VDP_CYCLES_PER_LINE);
            }

            if (draw && scan_line < screen_height) {
                int64_t t = esp_timer_get_time();
                gwenesis_vdp_render_line(scan_line);
                us_render += esp_timer_get_time() - t;
            }

            if (scan_line == 0 || scan_line > screen_height)
                hint_counter = REG10_LINE_COUNTER;

            if (--hint_counter < 0) {
                if (REG0_LINE_INTERRUPT != 0 && scan_line <= screen_height) {
                    hint_pending = 1;
                    if ((gwenesis_vdp_status & STATUS_VIRQPENDING) == 0)
                        m68k_update_irq(4);
                }
                hint_counter = REG10_LINE_COUNTER;
            }

            scan_line++;

            if (scan_line == screen_height) {
                if (REG1_VBLANK_INTERRUPT != 0) {
                    gwenesis_vdp_status |= STATUS_VIRQPENDING;
                    m68k_set_irq(6);
                }
                z80_irq_line(1);
            }
            if (scan_line == screen_height + 1)
                z80_irq_line(0);

            system_clock += VDP_CYCLES_PER_LINE;
        }

        if (GWENESIS_AUDIO_ACCURATE == 1) {
            gwenesis_SN76489_run(system_clock);
            ym2612_run(system_clock);
        }
        m68k.cycles -= system_clock;
        frame_counter++;
        frames_emu++;

        if (draw) {
            for (int i = 0; i < 256; i++)
                f->palette[i] = (CRAM565[i] << 8) | (CRAM565[i] >> 8);   // big-endian for the ILI9341
            f->width = screen_width;
            f->height = screen_height;
            display_submit(f);
            frames_drawn++;
        }
        // hand the frame's sound to core 0 (YM2612 synthesis + I2S)
        int n = ym2612_index > sn76489_index ? ym2612_index : sn76489_index;
        if (n > AUDIO_BUFFER_LENGTH) n = AUDIO_BUFFER_LENGTH;
        slot->nlog = ym_offload_log_count();
        slot->nsamples = n;
        slot->sn_on = sn76489_enabled;
        if (sn76489_enabled)
            memcpy(slot->sn, gwenesis_sn76489_buffer, n * sizeof(int16_t));
        xQueueSend(q_full, &slot, portMAX_DELAY);
        const int64_t frame_us = esp_timer_get_time() - t_frame;
        us_cpu += frame_us;
        lag_us += frame_us - FRAME_BUDGET_US;
        if (lag_us < -LAG_CREDIT_US) lag_us = -LAG_CREDIT_US;   // a small credit, no more
        if (lag_us > 100000) lag_us = 100000;

        // statistics every LOG_INTERVAL_MS
        int64_t now = esp_timer_get_time();
        if (now - t_stat >= (int64_t)LOG_INTERVAL_MS * 1000) {
            const float n = frames_emu;
            last_fps = n * 1e6f / (now - t_stat);
#ifdef LOG_STAT
            const float cpu = us_cpu / 1000.0f / n, ren = us_render / 1000.0f / n;
            const float z80 = us_z80 / 1000.0f / n, ym = ym_core0_us / 1000.0f / n;
            LOGF_STAT("emulacja %.1f kl/s, ekran %.1f kl/s, LCD %.1f ms/kl, SRAM min %u B",
                     n * 1e6f / (now - t_stat), frames_drawn * 1e6f / (now - t_stat),
                     display_send_time_us() / 1000.0f,
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
            LOGF_STAT("  rdzeń 1: %.1f ms/kl = 68000+reszta %.1f + Z80 %.1f + rysowanie %.1f (budżet 16.7) | rdzeń 0: YM2612 %.1f ms/kl%s",
                     cpu, cpu - z80 - ren, z80, ren, ym, ym_log_overflow ? " (PRZEPEŁNIENIE dziennika YM!)" : "");
            int pin, pout;
            audio_get_peaks(&pin, &pout);
            LOGF_STAT("  dźwięk: głośność %d/%d, szczyt przed %.1f dBFS, po %.1f dBFS",
                     audio_get_volume(), AUDIO_VOL_MAX,
                     pin ? 20.0f * log10f(pin / 32768.0f) : -99.0f,
                     pout ? 20.0f * log10f(pout / 32768.0f) : -99.0f);
#endif
            ym_log_overflow = 0;
            ym_core0_us = 0;
            t_stat = now;
            frames_emu = frames_drawn = 0;
            us_cpu = us_render = us_z80 = 0;
            gw_prof_ym_us = 0;
        }
    }
}

// Starts the sound offload and the emulator task (called once from main).
void emu_start_task(void)
{
    if (!ym_offload_start()) {
        LOGE("emu", "Brak pamięci na bufory dźwięku - emulacja nie wystartuje");
        return;
    }
    if (xTaskCreatePinnedToCore(emu_task, "emu", 8192, NULL, PRIO_EMU, NULL, CORE_EMU) != pdPASS)
        LOGE("emu", "Nie udało się uruchomić zadania emulatora (brak SRAM na stos 8 KB)");
}
