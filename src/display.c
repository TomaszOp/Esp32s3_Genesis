// display.c - ILI9341 LCD driver on top of esp_lcd (SPI + DMA).
//
// The emulator (core 1) draws 8-bit palette indices into one of FRAME_COUNT
// frame buffers in PSRAM. The display task (core 0) converts the finished
// frame to RGB565 in small SRAM strips and streams them over SPI DMA, so the
// conversion of strip N+1 overlaps the transfer of strip N.
// The menu and messages use the blocking display_blit() instead.
#include "display.h"
#include "board.h"
#include "esp_lcd_panel_io.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include <string.h>


#define STRIP_LINES  8      // lines per DMA strip (320 x 8 x 2 B = 5 KB)
#define STRIP_COUNT  3      // strips queued in DMA: SPI keeps sending while core 0 renders sound
#define STRIP_PIXELS (LCD_WIDTH * STRIP_LINES)   // pixels in one strip

static esp_lcd_panel_io_handle_t io;      // esp_lcd SPI panel IO handle
static uint16_t *strip[STRIP_COUNT];      // RGB565 DMA strips in internal SRAM
static int strip_next;                   // strips are released in order (FIFO), so a counter is enough
static SemaphoreHandle_t strip_free;     // counting semaphore: free DMA strips (0..STRIP_COUNT)
static SemaphoreHandle_t bus_lock;       // exclusive LCD access (a frame or a blit)
static TaskHandle_t display_task_h;       // notified by display_submit()

// Triple buffering: core 1 draws into one buffer, core 0 sends another,
// the third waits in the queue. States change under a spinlock (two cores).
//   FB_FREE -> FB_RENDER (display_acquire) -> FB_PENDING (display_submit)
//   -> FB_SENDING (display task) -> FB_FREE
typedef enum { FB_FREE, FB_RENDER, FB_PENDING, FB_SENDING } fb_state_t;
static frame_t frames[FRAME_COUNT];
static fb_state_t state[FRAME_COUNT];
static portMUX_TYPE fb_mux = portMUX_INITIALIZER_UNLOCKED;   // guards state[]
static uint32_t send_us_avg;              // smoothed time of one frame transfer (us)

// DMA "color transfer done" ISR callback: one strip is free again.
static bool on_trans_done(esp_lcd_panel_io_handle_t h, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(strip_free, &woken);
    return woken == pdTRUE;
}

// Next free strip (blocks until DMA releases it)
static uint16_t *take_strip(void)
{
    xSemaphoreTake(strip_free, portMAX_DELAY);
    uint16_t *p = strip[strip_next];
    strip_next = (strip_next + 1) % STRIP_COUNT;
    return p;
}

// Waits until all queued DMA transfers have finished
static void wait_strips(void)
{
    for (int i = 0; i < STRIP_COUNT; i++) xSemaphoreTake(strip_free, portMAX_DELAY);
    for (int i = 0; i < STRIP_COUNT; i++) xSemaphoreGive(strip_free);
}

// Queues one strip. The first strip goes with RAMWR (0x2C), the next ones WITHOUT a command (-1):
// before every command esp_lcd waits for all queued transfers to finish, so with 0x3C the SPI bus
// stalled after each strip whenever the LCD task had to yield to the YM2612 synthesis.
// Without a command the strips go back to back.
static void send_strip(bool first, uint16_t *buf, size_t bytes)
{
    esp_lcd_panel_io_tx_color(io, first ? 0x2C : -1, buf, bytes);
}

// Sends one LCD command with optional parameter bytes (blocking).
static void cmd(uint8_t c, const uint8_t *data, size_t len)
{
    esp_lcd_panel_io_tx_param(io, c, data, len);
}
// CMD(cmd, bytes...) - command with an inline list of parameter bytes
#define CMD(c, ...) do { const uint8_t d[] = {__VA_ARGS__}; cmd(c, d, sizeof(d)); } while (0)

// Hardware reset and the ILI9341 power, gamma and pixel-format setup sequence.
static void ili9341_init(void)
{
    gpio_set_direction(LCD_PIN_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(LCD_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(LCD_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    cmd(0x01, NULL, 0);                         // SWRESET
    vTaskDelay(pdMS_TO_TICKS(120));
    CMD(0xCF, 0x00, 0xC1, 0x30);                // Power control B
    CMD(0xED, 0x64, 0x03, 0x12, 0x81);          // Power on sequence
    CMD(0xE8, 0x85, 0x00, 0x78);                // Driver timing A
    CMD(0xCB, 0x39, 0x2C, 0x00, 0x34, 0x02);    // Power control A
    CMD(0xF7, 0x20);                            // Pump ratio
    CMD(0xEA, 0x00, 0x00);                      // Driver timing B
    CMD(0xC0, 0x23);                            // PWCTR1
    CMD(0xC1, 0x10);                            // PWCTR2
    CMD(0xC5, 0x3E, 0x28);                      // VMCTR1
    CMD(0xC7, 0x86);                            // VMCTR2
    CMD(0x36, LCD_MADCTL);                      // MADCTL (orientation, RGB/BGR)
    CMD(0x3A, 0x55);                            // COLMOD: 16 bit/px
    CMD(0xB1, 0x00, 0x18);                      // FRMCTR1: 79 Hz
    CMD(0xB6, 0x08, 0x82, 0x27);                // DFUNCTR
    CMD(0xF2, 0x00);                            // 3Gamma off
    CMD(0x26, 0x01);                            // Gamma curve
    CMD(0xE0, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00);
    CMD(0xE1, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F);
    cmd(0x11, NULL, 0);                         // SLPOUT
    vTaskDelay(pdMS_TO_TICKS(120));
    cmd(0x29, NULL, 0);                         // DISPON
}

// Sets the LCD drawing window (column and page address) for the next RAMWR.
static void set_window(int x, int y, int w, int h)
{
    int x1 = x + w - 1, y1 = y + h - 1;
    CMD(0x2A, x >> 8, x & 0xFF, x1 >> 8, x1 & 0xFF);   // CASET
    CMD(0x2B, y >> 8, y & 0xFF, y1 >> 8, y1 & 0xFF);   // PASET
}

// Whole screen black (in DMA strips) - used when the picture size changes, so no leftovers
// of the menu / previous game stay at the borders (e.g. a 224-line or 256-px-wide game).
static void black_screen(void)
{
    set_window(0, 0, LCD_WIDTH, LCD_HEIGHT);
    for (int y = 0; y < LCD_HEIGHT; y += STRIP_LINES) {
        uint16_t *b = take_strip();
        memset(b, 0, STRIP_LINES * LCD_WIDTH * 2);
        send_strip(y == 0, b, STRIP_LINES * LCD_WIDTH * 2);
    }
    wait_strips();
}

// Converts one 8-bit frame to RGB565 strip by strip and sends it, centred on the LCD.
static void send_frame(const frame_t *f)
{
    static int last_w, last_h;
    if (f->width != last_w || f->height != last_h) {
        if (f->width < LCD_WIDTH || f->height < LCD_HEIGHT)
            black_screen();
        last_w = f->width;
        last_h = f->height;
    }
    const int x0 = (LCD_WIDTH - f->width) / 2;
    const int y0 = (LCD_HEIGHT - f->height) / 2;
    set_window(x0, y0, f->width, f->height);

    for (int y = 0; y < f->height; y += STRIP_LINES) {
        int lines = f->height - y < STRIP_LINES ? f->height - y : STRIP_LINES;
        uint16_t *b = take_strip();                        // wait until DMA frees a strip
        uint32_t *dst = (uint32_t *)b;
        const uint16_t *pal = f->palette;
        for (int l = 0; l < lines; l++) {
            // 4 pixels per iteration: one 32-bit read from PSRAM, two 32-bit writes to SRAM
            const uint32_t *src = (const uint32_t *)(f->pixels + (y + l) * FB_STRIDE);
            for (int x = 0; x < f->width; x += 4) {
                uint32_t p = *src++;
                *dst++ = pal[p & 0xFF] | (pal[(p >> 8) & 0xFF] << 16);
                *dst++ = pal[(p >> 16) & 0xFF] | (pal[p >> 24] << 16);
            }
        }
        send_strip(y == 0, b, lines * f->width * 2);
    }
    wait_strips();   // frame is on screen (for the LCD time measurement)
}

// Display task (core 0): woken by display_submit(), sends every pending frame.
static void display_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            int idx = -1;
            portENTER_CRITICAL(&fb_mux);
            for (int i = 0; i < FRAME_COUNT; i++)
                if (state[i] == FB_PENDING) { state[i] = FB_SENDING; idx = i; break; }
            portEXIT_CRITICAL(&fb_mux);
            if (idx < 0)
                break;
            int64_t t0 = esp_timer_get_time();
            xSemaphoreTake(bus_lock, portMAX_DELAY);
            send_frame(&frames[idx]);
            xSemaphoreGive(bus_lock);
            uint32_t dt = esp_timer_get_time() - t0;
            send_us_avg = send_us_avg ? (send_us_avg * 7 + dt) / 8 : dt;
            portENTER_CRITICAL(&fb_mux);
            state[idx] = FB_FREE;
            portEXIT_CRITICAL(&fb_mux);
        }
    }
}

frame_t *display_acquire(void)
{
    frame_t *f = NULL;
    portENTER_CRITICAL(&fb_mux);
    bool pending = false;
    for (int i = 0; i < FRAME_COUNT; i++)
        if (state[i] == FB_PENDING) pending = true;
    if (!pending) {   // LCD already has a next frame - drawing another one is wasted time
        for (int i = 0; i < FRAME_COUNT; i++)
            if (state[i] == FB_FREE) { state[i] = FB_RENDER; f = &frames[i]; break; }
    }
    portEXIT_CRITICAL(&fb_mux);
    return f;
}

void display_submit(frame_t *frame)
{
    int idx = frame - frames;
    portENTER_CRITICAL(&fb_mux);
    for (int i = 0; i < FRAME_COUNT; i++)
        if (state[i] == FB_PENDING) state[i] = FB_FREE;   // an older pending frame is dropped
    state[idx] = FB_PENDING;
    portEXIT_CRITICAL(&fb_mux);
    xTaskNotifyGive(display_task_h);
}

uint32_t display_send_time_us(void) { return send_us_avg; }

// Allocates one frame buffer (with margins of FB_OFFSET on both sides).
static uint8_t *alloc_fb(void)
{
    size_t sz = FB_STRIDE * FB_LINES + FB_OFFSET * 2;
    // SRAM is kept for the emulator and Wi-Fi; frame buffers live in PSRAM
    uint8_t *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    assert(p);
    return p;
}

void display_set_backlight(int percent)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent * 1023 / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void display_init(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = LCD_PIN_SCK,
        .mosi_io_num = LCD_PIN_MOSI,
        .miso_io_num = LCD_PIN_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = STRIP_PIXELS * 2 + 8,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = LCD_PIN_DC,
        .cs_gpio_num = LCD_PIN_CS,
        .pclk_hz = LCD_SPI_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = STRIP_COUNT + 1,
        .on_color_trans_done = on_trans_done,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg, &io));

    for (int i = 0; i < STRIP_COUNT; i++) {
        strip[i] = heap_caps_malloc(STRIP_PIXELS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);   // DMA from SRAM (fast)
        assert(strip[i]);
    }
    strip_free = xSemaphoreCreateCounting(STRIP_COUNT, STRIP_COUNT);
    bus_lock = xSemaphoreCreateMutex();
    for (int i = 0; i < FRAME_COUNT; i++) {
        frames[i].pixels = alloc_fb() + FB_OFFSET;
        state[i] = FB_FREE;
    }

    // backlight PWM: 20 kHz, 10-bit
    ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0, .freq_hz = 20000, .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&t);
    ledc_channel_config_t c = {
        .gpio_num = LCD_PIN_BL, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0, .duty = 0,
    };
    ledc_channel_config(&c);

    ili9341_init();
    display_clear();
    display_set_backlight(DEF_BRIGHTNESS);

    if (xTaskCreatePinnedToCore(display_task, "display", 4096, NULL, PRIO_DISPLAY, &display_task_h, CORE_IO) != pdPASS)
        LOGE("lcd", "Nie udało się uruchomić zadania display (brak SRAM)");
    LOGF_LCD("ILI9341 %dx%d, SPI %d MHz", LCD_WIDTH, LCD_HEIGHT, LCD_SPI_HZ / 1000000);
}

void display_blit(int x, int y, int w, int h, const uint16_t *pixels)
{
    // Blocking, for the menu and messages. Waits until the display task finishes its frame.
    xSemaphoreTake(bus_lock, portMAX_DELAY);
    set_window(x, y, w, h);
    const uint16_t *p = pixels;
    int left = w * h;
    bool first = true;
    while (left > 0) {
        int n = left > STRIP_PIXELS ? STRIP_PIXELS : left;
        uint16_t *b = take_strip();
        memcpy(b, p, n * 2);                        // DMA reads from SRAM only
        send_strip(first, b, n * 2);
        p += n; left -= n; first = false;
    }
    wait_strips();
    xSemaphoreGive(bus_lock);
}

void display_clear(void)
{
    uint16_t *black = heap_caps_calloc(STRIP_PIXELS, 2, MALLOC_CAP_INTERNAL);
    assert(black);
    for (int y = 0; y < LCD_HEIGHT; y += STRIP_LINES)
        display_blit(0, y, LCD_WIDTH, STRIP_LINES, black);
    heap_caps_free(black);
}

// ---------------------------------------------------------------------------
// LCD test: dark blue background with text at the top, 8 colour bars at the bottom.
// If red and blue are swapped, change the BGR bit in LCD_MADCTL (0x28 <-> 0x20).

// 8-bit R, G, B -> RGB565, byte-swapped for the SPI transfer.
static uint16_t rgb(int r, int g, int b)
{
    uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    return (c << 8) | (c >> 8);   // big-endian for the ILI9341
}

// 5x7 font, only for the characters used in the test
static const struct { char ch; uint8_t rows[7]; } font[] = {
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}}, {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}}, {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}}, {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}}, {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}}, {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}}, {'3', {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}},
    {'2', {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}}, {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
};

// Is pixel (gx, gy) of character ch set?
static bool glyph_pixel(char ch, int gx, int gy)
{
    for (int i = 0; i < sizeof(font) / sizeof(font[0]); i++)
        if (font[i].ch == ch)
            return (font[i].rows[gy] >> (4 - gx)) & 1;
    return false;
}

// Does pixel (x, y) belong to text, centred horizontally, starting at line y0, at scale s?
static bool text_pixel(const char *text, int y0, int s, int x, int y)
{
    int len = strlen(text), w = len * 6 * s;
    int x0 = (LCD_WIDTH - w) / 2;
    if (y < y0 || y >= y0 + 7 * s || x < x0 || x >= x0 + w)
        return false;
    int cx = (x - x0) / s, cy = (y - y0) / s;
    int gx = cx % 6;
    return gx < 5 && glyph_pixel(text[cx / 6], gx, cy);
}

void display_test(int ms)
{
    if (ms <= 0) return;
    const uint16_t bars[8] = {
        rgb(255,255,255), rgb(255,255,0), rgb(0,255,255), rgb(0,255,0),
        rgb(255,0,255), rgb(255,0,0), rgb(0,0,255), rgb(0,0,0),
    };
    const uint16_t bg = rgb(0, 0, 96), fg = rgb(255, 255, 255);
    uint16_t *buf = heap_caps_malloc(STRIP_PIXELS * 2, MALLOC_CAP_INTERNAL);
    assert(buf);
    for (int y0 = 0; y0 < LCD_HEIGHT; y0 += STRIP_LINES) {
        for (int l = 0; l < STRIP_LINES; l++) {
            int y = y0 + l;
            for (int x = 0; x < LCD_WIDTH; x++) {
                uint16_t c;
                if (y >= 170)
                    c = bars[x / (LCD_WIDTH / 8)];
                else if (text_pixel("LCD OK", 40, 7, x, y) || text_pixel("ESP32-S3 GENESIS", 120, 3, x, y))
                    c = fg;
                else
                    c = bg;
                buf[l * LCD_WIDTH + x] = c;
            }
        }
        display_blit(0, y0, LCD_WIDTH, STRIP_LINES, buf);
    }
    heap_caps_free(buf);
    LOGF_LCD("Test LCD: napis LCD OK + pasy: biały, żółty, cyjan, zielony, fioletowy, czerwony, niebieski, czarny");
    vTaskDelay(pdMS_TO_TICKS(ms));
    display_clear();
}
