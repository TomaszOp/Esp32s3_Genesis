/*
 * audio.c - sound output for the emulator (see audio.h).
 *
 * Signal path per emulated frame (called from the YM2612 task on core 0):
 *   YM2612 + SN76489 (53267 Hz, mono) -> volume (Q15 gain) -> soft limiter
 *   -> linear resampler to 48000 Hz -> same sample on L and R -> I2S DMA -> MAX98357A
 */
#include "audio.h"
#include "board.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "log.h"
#include "freertos/FreeRTOS.h"
#include <string.h>

static i2s_chan_handle_t tx;            // I2S TX channel (master, std mode)
static int16_t *mixbuf;                 // one frame of mixed mono samples at 53267 Hz (internal RAM)
// Volume 0..AUDIO_VOL_MAX as Q15 gains (32768 = 0 dB), 3.5 dB per step:
// 15 = 0 dB, 14 = -3.5 dB, ... 1 = -49 dB, 0 = silence.
static const uint16_t vol_gain[AUDIO_VOL_MAX + 1] = {0, 116, 174, 260, 389, 583, 872, 1305, 1952, 2920, 4370, 6538, 9783, 14637, 21900, 32768};
static volatile int peak_in, peak_out;   // peak levels for the [stat] log (diagnostics)
static volatile int volume = AUDIO_VOLUME_DEFAULT;   // current volume level 0..AUDIO_VOL_MAX
static volatile bool muted;             // true = output silence (MUTE button)

// Output is 48 kHz stereo (L = R). The MAX98357A only locks to standard rates
// (8/16/32/44.1/48/88.2/96 kHz); at 26.6 kHz it produced loud noise.
#define OUT_FRAMES_MAX  (AUDIO_BUFFER_LENGTH * AUDIO_SAMPLE_RATE_I2S / AUDIO_SAMPLE_RATE_EMU + 4)   // max stereo frames per call
static int16_t *outbuf;                 // interleaved stereo output, OUT_FRAMES_MAX * 2 samples (PSRAM)
static uint32_t rs_pos;                 // resampler position in Q16 (0 = previous frame's last sample)
static int16_t rs_prev;                 // last input sample of the previous frame (for interpolation)
static const uint32_t RS_STEP = (uint32_t)(((uint64_t)AUDIO_SAMPLE_RATE_EMU << 16) / AUDIO_SAMPLE_RATE_I2S);   // input step per output sample, Q16

// Writes `frames` stereo frames from outbuf; blocks until there is room in the DMA buffers.
static void write_stereo(int frames)
{
    size_t written;
    i2s_channel_write(tx, outbuf, frames * 2 * sizeof(int16_t), &written, portMAX_DELAY);
}

// Boot test (AUDIO_TEST_BEEPS in board.h): three 1 kHz beeps of rising loudness
// (-40, -26, -12 dBFS), 0.4 s each with pauses. A correct signal path gives clearly
// rising, clean tones; three equally loud or distorted beeps mean the I2S data is
// received wrongly (BCLK/LRC/DIN wiring, ground, power).
#if AUDIO_TEST_BEEPS
static void test_tone(void)
{
    static const int16_t q[12] = {0, 848, 1638, 2317, 2837, 3164, 3276, 3164, 2837, 2317, 1638, 848};   // half sine, peak 3276 (-20 dBFS)
    static const int mul[3] = {33, 165, 826};   // Q8 multipliers of the -20 dBFS table: -40, -26, -12 dBFS
    const int frames = 480;   // 10 ms
    for (int t = 0; t < 3; t++) {
        for (int i = 0; i < frames; i++) {
            int ph = i % 48, v = (q[(ph % 24) / 2] * mul[t]) >> 8;
            outbuf[2 * i] = outbuf[2 * i + 1] = ph < 24 ? v : -v;
        }
        for (int n = 0; n < 40; n++) write_stereo(frames);
        memset(outbuf, 0, frames * 4);
        for (int n = 0; n < 30; n++) write_stereo(frames);
    }
}
#endif

void audio_init(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;             // 4 buffers = about 66 ms of audio queued
    chan_cfg.dma_frame_num = 800;          // 1/60 s at 48 kHz per buffer
    chan_cfg.auto_clear = true;            // send silence instead of repeating old data when the emulator is late
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx, NULL));

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE_I2S),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = I2S_PIN_BCLK,
            .ws = I2S_PIN_WS,
            .dout = I2S_PIN_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));

    mixbuf = heap_caps_malloc(AUDIO_BUFFER_LENGTH * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    outbuf = heap_caps_malloc(OUT_FRAMES_MAX * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    assert(mixbuf && outbuf);
    LOGF_SOUND("I2S %d Hz stereo 16-bit (Philips)", AUDIO_SAMPLE_RATE_I2S);
#if AUDIO_TEST_BEEPS
    test_tone();
#endif
}

void audio_set_volume(int v) { volume = v < 0 ? 0 : (v > AUDIO_VOL_MAX ? AUDIO_VOL_MAX : v); }
int audio_get_volume(void) { return volume; }
void audio_set_mute(bool m) { muted = m; }
bool audio_get_mute(void) { return muted; }
void audio_get_peaks(int *in, int *out) { *in = peak_in; *out = peak_out; peak_in = peak_out = 0; }

// Soft limiter: above the threshold the signal is compressed 4:1 instead of hard clipped,
// then clamped to the int16 range.
static inline int16_t soft_limit(int s)
{
    const int T = 24576;   // threshold: -2.5 dBFS
    if (s > T)       s = T + ((s - T) >> 2);
    else if (s < -T) s = -T + ((s + T) >> 2);
    return s > 32767 ? 32767 : (s < -32768 ? -32768 : s);
}

void audio_submit(const int16_t *ym, const int16_t *sn, int samples)
{
    // 1) mix YM2612 + SN76489, apply volume and the limiter (53267 Hz mono), track peaks
    const int g = muted ? 0 : vol_gain[volume];
    int pin = peak_in, pout = peak_out;
    for (int i = 0; i < samples; i++) {
        int s = ym[i] + (sn ? sn[i] : 0);
        int o = (s * g) >> 15;
        int a = s < 0 ? -s : s, b = o < 0 ? -o : o;
        if (a > pin) pin = a;
        if (b > pout) pout = b;
        mixbuf[i] = soft_limit(o);
    }
    peak_in = pin;
    peak_out = pout;
    if (samples <= 0) return;

    // 2) linear resampling 53267 -> 48000 Hz, the same sample on L and R.
    //    The fractional position carries over between frames, so there are no clicks.
    int frames = 0;
    uint32_t pos = rs_pos;
    while ((int)(pos >> 16) < samples && frames < OUT_FRAMES_MAX) {
        const int i = pos >> 16;              // 0 = rs_prev, k = mixbuf[k-1]
        const int a = i ? mixbuf[i - 1] : rs_prev;
        const int b = mixbuf[i];
        const int v = a + (((b - a) * (int)(pos & 0xffff)) >> 16);
        outbuf[2 * frames] = outbuf[2 * frames + 1] = v;
        frames++;
        pos += RS_STEP;
    }
    rs_pos = pos - ((uint32_t)samples << 16);
    rs_prev = mixbuf[samples - 1];
    write_stereo(frames);   // blocks while the DMA queue is full -> paces the emulator
}

void audio_mute(void)
{
    memset(outbuf, 0, OUT_FRAMES_MAX * 4);
    write_stereo(OUT_FRAMES_MAX);
}
