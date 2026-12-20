/*
 * test_smoke.c — Phase 2 smoke test for the flat eu-audio C ABI.
 *
 * Tests against EUAUDIO_FLAG_NULL_BACKEND (headless, zero audio hardware needed):
 *   1. Probes (version, miniaudio version, has_vorbis, last_error).
 *   2. Engine init (idempotent), sample rate/channels, master volume, device enum.
 *   3. Memory WAV load, playback controls (start/pause/stop/seek/volume/pitch/pan/loop/fade).
 *   4. Raw PCM f32 and s16 loads + cursor/length queries + invalid handle safety.
 *   5. Invalid Vorbis memory rejected cleanly with per-thread last_error.
 *   6. SPSC stream create/write/available/volume/destroy.
 *   7. Headless capture start/read/available/stop.
 *   8. Clean shutdown releasing any still-open child handles.
 */

#include "euaudio.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  include <windows.h>
static void sleep_ms(unsigned int ms) { Sleep(ms); }
#else
#  include <unistd.h>
static void sleep_ms(unsigned int ms) { usleep((useconds_t)ms * 1000u); }
#endif

static int failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", (msg), __FILE__, __LINE__); \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static void write_u16_le(uint8_t *dst, uint16_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint8_t *build_sine_wav_s16(uint32_t sample_rate, uint16_t channels, uint32_t frames, double freq_hz, size_t *out_size)
{
    uint32_t data_bytes = frames * channels * sizeof(int16_t);
    size_t total = 44u + data_bytes;
    uint8_t *buf = (uint8_t *)malloc(total);
    uint32_t i;
    uint16_t c;
    const double two_pi = 6.28318530717958647692;

    if (!buf) {
        return NULL;
    }

    memcpy(buf + 0, "RIFF", 4);
    write_u32_le(buf + 4, (uint32_t)(total - 8u));
    memcpy(buf + 8, "WAVE", 4);
    memcpy(buf + 12, "fmt ", 4);
    write_u32_le(buf + 16, 16u);
    write_u16_le(buf + 20, 1u);
    write_u16_le(buf + 22, channels);
    write_u32_le(buf + 24, sample_rate);
    write_u32_le(buf + 28, sample_rate * channels * (uint32_t)sizeof(int16_t));
    write_u16_le(buf + 32, (uint16_t)(channels * sizeof(int16_t)));
    write_u16_le(buf + 34, 16u);
    memcpy(buf + 36, "data", 4);
    write_u32_le(buf + 40, data_bytes);

    for (i = 0; i < frames; i++) {
        double s = 0.5 * sin(two_pi * freq_hz * (double)i / (double)sample_rate);
        int16_t sample = (int16_t)(s * 32767.0);
        for (c = 0; c < channels; c++) {
            size_t offset = 44u + ((size_t)i * channels + c) * sizeof(int16_t);
            write_u16_le(buf + offset, (uint16_t)sample);
        }
    }

    *out_size = total;
    return buf;
}

static void test_probes_and_not_init(void)
{
    const char *ver = euaudio_version();
    const char *ma_ver = euaudio_miniaudio_version();

    printf("[smoke] eu-audio=%s miniaudio=%s has_vorbis=%d\n",
           ver ? ver : "(null)", ma_ver ? ma_ver : "(null)", euaudio_has_vorbis());
    CHECK(ver != NULL && strlen(ver) > 0, "euaudio_version non-empty");
    CHECK(ma_ver != NULL && strlen(ma_ver) > 0, "euaudio_miniaudio_version non-empty");
    CHECK(euaudio_has_vorbis() == 1, "euaudio_has_vorbis == 1");
    CHECK(euaudio_is_initialized() == 0, "not initialized initially");
    CHECK(euaudio_set_master_volume(0.5f) == EUAUDIO_ERR_NOT_INIT, "set_master_volume before init returns NOT_INIT");
    CHECK(strlen(euaudio_last_error()) > 0, "last_error populated on error");
    CHECK(euaudio_sound_load("nonexistent.wav") == 0, "sound_load before init fails");
    CHECK(euaudio_play_oneshot("nonexistent.wav") == EUAUDIO_ERR_NOT_INIT, "play_oneshot before init returns NOT_INIT");
}

static void test_engine_and_devices(void)
{
    int pb_count, cp_count, i;

    CHECK(euaudio_init(48000, 2, EUAUDIO_FLAG_NULL_BACKEND) == EUAUDIO_OK, "euaudio_init null backend");
    CHECK(euaudio_init(44100, 1, EUAUDIO_FLAG_NULL_BACKEND) == EUAUDIO_OK, "euaudio_init is idempotent");
    CHECK(euaudio_is_initialized() == 1, "is_initialized == 1");
    CHECK(euaudio_sample_rate() == 48000, "sample_rate == 48000");
    CHECK(euaudio_channels() == 2, "channels == 2");

    CHECK(euaudio_set_master_volume(0.75f) == EUAUDIO_OK, "set_master_volume 0.75");
    CHECK(fabsf(euaudio_get_master_volume() - 0.75f) < 0.01f, "get_master_volume == 0.75");

    pb_count = euaudio_playback_device_count();
    cp_count = euaudio_capture_device_count();
    CHECK(pb_count >= 0, "playback_device_count >= 0");
    CHECK(cp_count >= 0, "capture_device_count >= 0");
    for (i = 0; i < pb_count; i++) {
        CHECK(euaudio_playback_device_name(i) != NULL, "playback_device_name non-NULL");
    }
    for (i = 0; i < cp_count; i++) {
        CHECK(euaudio_capture_device_name(i) != NULL, "capture_device_name non-NULL");
    }
    CHECK(strcmp(euaudio_playback_device_name(-1), "") == 0, "playback_device_name(-1) empty");
    CHECK(strcmp(euaudio_playback_device_name(pb_count + 5), "") == 0, "playback_device_name(OOB) empty");
    CHECK(strcmp(euaudio_capture_device_name(-1), "") == 0, "capture_device_name(-1) empty");
}

static void test_sounds_wav_and_pcm(void)
{
    size_t wav_size = 0;
    uint8_t *wav_buf = build_sine_wav_s16(48000, 2, 48000, 440.0, &wav_size); /* 1.0 s */
    euaudio_handle snd;
    float pcm_f32[4800 * 2];
    int16_t pcm_s16[4800];
    size_t i;
    static const unsigned char bogus_ogg[32] = "not-a-valid-ogg-vorbis-stream!!";

    CHECK(wav_buf != NULL, "build synthetic 1s WAV");
    if (wav_buf) {
        snd = euaudio_sound_load_memory(wav_buf, wav_size);
        /* Free caller buffer immediately to verify internal copy. */
        free(wav_buf);

        CHECK(snd != 0, "euaudio_sound_load_memory(WAV)");
        CHECK(fabs(euaudio_sound_get_length_seconds(snd) - 1.0) < 0.02, "WAV length ~= 1.0s");

        CHECK(euaudio_sound_set_volume(snd, 0.5f) == EUAUDIO_OK, "set_volume");
        CHECK(fabsf(euaudio_sound_get_volume(snd) - 0.5f) < 0.01f, "get_volume");
        CHECK(euaudio_sound_set_pitch(snd, 1.25f) == EUAUDIO_OK, "set_pitch");
        CHECK(fabsf(euaudio_sound_get_pitch(snd) - 1.25f) < 0.01f, "get_pitch");
        CHECK(euaudio_sound_set_pan(snd, -0.5f) == EUAUDIO_OK, "set_pan");
        CHECK(fabsf(euaudio_sound_get_pan(snd) - (-0.5f)) < 0.01f, "get_pan");
        CHECK(euaudio_sound_set_looping(snd, 1) == EUAUDIO_OK, "set_looping(1)");
        CHECK(euaudio_sound_is_looping(snd) == 1, "is_looping == 1");
        CHECK(euaudio_sound_fade(snd, 0.0f, 0.8f, 100) == EUAUDIO_OK, "sound_fade");

        CHECK(euaudio_sound_start(snd) == EUAUDIO_OK, "sound_start");
        CHECK(euaudio_sound_is_playing(snd) == 1, "sound_is_playing == 1");
        sleep_ms(30);
        CHECK(euaudio_sound_pause(snd) == EUAUDIO_OK, "sound_pause");
        CHECK(euaudio_sound_is_playing(snd) == 0, "sound_is_playing == 0 after pause");
        CHECK(euaudio_sound_seek_seconds(snd, 0.5) == EUAUDIO_OK, "sound_seek_seconds(0.5)");
        CHECK(fabs(euaudio_sound_get_cursor_seconds(snd) - 0.5) < 0.05, "cursor ~= 0.5s after seek");
        CHECK(euaudio_sound_stop(snd) == EUAUDIO_OK, "sound_stop");
        CHECK(euaudio_sound_get_cursor_seconds(snd) < 0.05, "cursor rewound after stop");

        euaudio_sound_destroy(snd);
        /* Double destroy must be a safe no-op. */
        euaudio_sound_destroy(snd);
        CHECK(euaudio_sound_start(snd) == EUAUDIO_ERR_INVALID_ARG, "stale sound handle rejected");
    }

    /* Invalid OGG Vorbis data rejected cleanly. */
    CHECK(euaudio_sound_load_memory(bogus_ogg, sizeof(bogus_ogg)) == 0, "invalid vorbis rejected");
    CHECK(strlen(euaudio_last_error()) > 0, "last_error set on invalid vorbis");

    /* Raw PCM f32 (0.1 s stereo) */
    for (i = 0; i < 4800; i++) {
        float v = (float)(0.25 * sin(6.2831853071795864 * 440.0 * (double)i / 48000.0));
        pcm_f32[i * 2 + 0] = v;
        pcm_f32[i * 2 + 1] = v;
    }
    snd = euaudio_sound_load_pcm_f32(pcm_f32, 4800, 2, 48000);
    CHECK(snd != 0, "sound_load_pcm_f32");
    CHECK(fabs(euaudio_sound_get_length_seconds(snd) - 0.1) < 0.01, "pcm_f32 length ~= 0.1s");
    CHECK(euaudio_sound_start(snd) == EUAUDIO_OK, "start pcm_f32");
    euaudio_sound_destroy(snd);

    /* Raw PCM s16 (0.1 s mono) */
    for (i = 0; i < 4800; i++) {
        pcm_s16[i] = (int16_t)(16000.0 * sin(6.2831853071795864 * 880.0 * (double)i / 48000.0));
    }
    snd = euaudio_sound_load_pcm_s16(pcm_s16, 4800, 1, 48000);
    CHECK(snd != 0, "sound_load_pcm_s16");
    CHECK(fabs(euaudio_sound_get_length_seconds(snd) - 0.1) < 0.01, "pcm_s16 length ~= 0.1s");
    euaudio_sound_destroy(snd);
}

static void test_stream_and_capture(void)
{
    euaudio_handle st;
    euaudio_handle cap;
    float buf[512 * 2];
    float cap_buf[512];
    int avail, written, total_read = 0, tries;
    size_t i;

    for (i = 0; i < 512 * 2; i++) {
        buf[i] = 0.1f;
    }

    st = euaudio_stream_create(48000, 2, 4096);
    CHECK(st != 0, "stream_create");
    avail = euaudio_stream_available_write(st);
    CHECK(avail >= 4096, "stream_available_write >= 4096");
    CHECK(euaudio_stream_set_volume(st, 0.4f) == EUAUDIO_OK, "stream_set_volume");
    CHECK(fabsf(euaudio_stream_get_volume(st) - 0.4f) < 0.01f, "stream_get_volume");

    written = euaudio_stream_write_f32(st, buf, 512);
    CHECK(written == 512, "stream_write_f32 wrote 512 frames");
    sleep_ms(30);
    euaudio_stream_destroy(st);
    euaudio_stream_destroy(st);

    cap = euaudio_capture_start(48000, 1, 4096, -1);
    CHECK(cap != 0, "capture_start (null backend)");
    for (tries = 0; tries < 20 && total_read == 0; tries++) {
        sleep_ms(10);
        if (euaudio_capture_available_read(cap) > 0) {
            int n = euaudio_capture_read_f32(cap, cap_buf, 512);
            CHECK(n >= 0, "capture_read_f32 >= 0");
            total_read += n;
        }
    }
    CHECK(total_read > 0, "capture received frames on null backend");
    euaudio_capture_stop(cap);
    euaudio_capture_stop(cap);
}

static void test_shutdown_cleans_children(void)
{
    euaudio_handle st = euaudio_stream_create(0, 0, 0);
    euaudio_handle cap = euaudio_capture_start(0, 0, 0, -1);
    float sample[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    euaudio_handle snd = euaudio_sound_load_pcm_f32(sample, 2, 2, 48000);

    CHECK(st != 0 && cap != 0 && snd != 0, "create open children before shutdown");
    euaudio_shutdown();
    CHECK(euaudio_is_initialized() == 0, "is_initialized == 0 after shutdown");
    /* Calling shutdown twice is safe. */
    euaudio_shutdown();
}

int main(void)
{
    test_probes_and_not_init();
    test_engine_and_devices();
    test_sounds_wav_and_pcm();
    test_stream_and_capture();
    test_shutdown_cleans_children();

    if (failures != 0) {
        fprintf(stderr, "[smoke] FAILED with %d error(s)\n", failures);
        return 1;
    }

    printf("[smoke] ALL PASSED\n");
    return 0;
}
