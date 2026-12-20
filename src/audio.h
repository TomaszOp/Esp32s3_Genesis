/*
 * audio.h - sound output: YM2612 + SN76489 mix -> I2S -> MAX98357A amplifier.
 *
 * Gwenesis produces samples at the native YM2612 rate (53267 Hz). audio.c mixes both
 * sound chips, applies volume and a soft limiter, resamples to 48 kHz (the amplifier
 * only accepts standard rates) and writes stereo frames to I2S. The blocking I2S write
 * is the clock that keeps emulation at 60 (or 50) frames per second.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define AUDIO_SAMPLE_RATE_EMU  53267                 // native YM2612 sample rate in Gwenesis [Hz]
#define AUDIO_SAMPLE_RATE_I2S  48000                 // I2S output rate; MAX98357A needs a standard rate [Hz]
#define AUDIO_BUFFER_LENGTH    (AUDIO_SAMPLE_RATE_EMU / 50 + 4)  // samples per frame, sized for PAL (50 Hz) + margin

#define AUDIO_VOL_MAX 15                             // highest volume level (0 = silence, 15 = 0 dB)

/** Creates the I2S channel (48 kHz, 16-bit stereo, Philips) and allocates mix buffers. */
void audio_init(void);

/**
 * Mixes one frame of YM2612 and SN76489 samples and sends it to I2S.
 * @param ym       YM2612 samples (mono, 53267 Hz)
 * @param sn       SN76489 samples, or NULL when the PSG is silent
 * @param samples  number of samples in each buffer
 * Blocks while the I2S DMA buffers are full: this is what paces the emulator.
 */
void audio_submit(const int16_t *ym, const int16_t *sn, int samples);

/** Sets the volume 0..AUDIO_VOL_MAX (3.5 dB per step); values outside the range are clamped. */
void audio_set_volume(int vol_0_to_15);

/** Returns the current volume level 0..AUDIO_VOL_MAX. */
int audio_get_volume(void);

/** Returns the peak sample before (in) and after (out) volume/limiter since the last call, then resets them. */
void audio_get_peaks(int *in, int *out);

/** Mutes (true) or unmutes (false) the output without changing the volume level. */
void audio_set_mute(bool mute);

/** Returns true when the output is muted. */
bool audio_get_mute(void);

/** Writes one buffer of silence to I2S (helper, currently not called; auto_clear already outputs silence on underrun). */
void audio_mute(void);
