/*
 * test_smoke.c — Phase 1 smoke test for eu-audio (miniaudio + stb_vorbis).
 *
 * Validates:
 *   1. Exported eu-audio probes (version, miniaudio version, Vorbis enabled).
 *   2. Headless MA_BACKEND_NULL context, resource manager, and engine init/uninit.
 *   3. In-memory 440 Hz sine wave generation and WAV decoding round-trip.
 *   4. stb_vorbis decoding backend wired into miniaudio (graceful rejection on invalid bytes).
 *   5. SPSC ma_pcm_rb ring buffer write/read round-trip with wrap-around.
 */

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include "miniaudio.h"
#include "euaudio.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_SAMPLE_RATE 48000
#define TEST_CHANNELS    2
#define TEST_FRAMES      4800 /* 100 ms */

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

/* Build a minimal 16-bit PCM RIFF/WAVE buffer in memory (caller frees). */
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
    write_u16_le(buf + 20, 1u); /* PCM */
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

static void null_data_callback(ma_device *pDevice, void *pOutput, const void *pInput, ma_uint32 frameCount)
{
    ma_engine *pEngine = (ma_engine *)pDevice->pUserData;
    (void)pInput;
    if (pEngine != NULL) {
        ma_engine_read_pcm_frames(pEngine, pOutput, frameCount, NULL);
    } else {
        memset(pOutput, 0, (size_t)frameCount * pDevice->playback.channels * sizeof(float));
    }
}

static void test_probes(void)
{
    const char *ver = euaudio_version();
    const char *ma_ver = euaudio_miniaudio_version();
    int has_vorbis = euaudio_has_vorbis();

    printf("[smoke] eu-audio=%s miniaudio=%s has_vorbis=%d\n",
           ver ? ver : "(null)", ma_ver ? ma_ver : "(null)", has_vorbis);
    CHECK(ver != NULL && strlen(ver) > 0, "euaudio_version() non-empty");
    CHECK(ma_ver != NULL && strlen(ma_ver) > 0, "euaudio_miniaudio_version() non-empty");
    CHECK(has_vorbis == 1, "stb_vorbis backend must be enabled");
}

static void test_sine_and_decoder(void)
{
    ma_waveform_config wf_cfg = ma_waveform_config_init(ma_format_f32, TEST_CHANNELS, TEST_SAMPLE_RATE, ma_waveform_type_sine, 0.5, 440.0);
    ma_waveform wf;
    float *pcm = (float *)malloc((size_t)TEST_FRAMES * TEST_CHANNELS * sizeof(float));
    ma_uint64 read_frames = 0;
    double sum_sq = 0.0;
    size_t i;
    size_t wav_size = 0;
    uint8_t *wav_buf = NULL;
    ma_decoder dec;
    ma_decoder_config dec_cfg = ma_decoder_config_init(ma_format_f32, TEST_CHANNELS, TEST_SAMPLE_RATE);
    ma_uint64 decoded_frames = 0;
    ma_uint64 length_frames = 0;

    CHECK(pcm != NULL, "alloc waveform buffer");
    if (!pcm) {
        return;
    }

    CHECK(ma_waveform_init(&wf_cfg, &wf) == MA_SUCCESS, "ma_waveform_init");
    CHECK(ma_waveform_read_pcm_frames(&wf, pcm, TEST_FRAMES, &read_frames) == MA_SUCCESS, "ma_waveform_read_pcm_frames");
    CHECK(read_frames == TEST_FRAMES, "waveform frame count");
    for (i = 0; i < (size_t)TEST_FRAMES * TEST_CHANNELS; i++) {
        CHECK(pcm[i] >= -1.0f && pcm[i] <= 1.0f, "waveform sample in [-1, 1]");
        sum_sq += (double)pcm[i] * (double)pcm[i];
    }
    CHECK(sqrt(sum_sq / (double)((size_t)TEST_FRAMES * TEST_CHANNELS)) > 0.25, "waveform RMS amplitude > 0.25");
    ma_waveform_uninit(&wf);

    wav_buf = build_sine_wav_s16(TEST_SAMPLE_RATE, TEST_CHANNELS, TEST_FRAMES, 440.0, &wav_size);
    CHECK(wav_buf != NULL, "build synthetic WAV in memory");
    if (wav_buf) {
        CHECK(ma_decoder_init_memory(wav_buf, wav_size, &dec_cfg, &dec) == MA_SUCCESS, "ma_decoder_init_memory (WAV)");
        CHECK(ma_decoder_get_length_in_pcm_frames(&dec, &length_frames) == MA_SUCCESS, "ma_decoder_get_length_in_pcm_frames");
        CHECK(length_frames == TEST_FRAMES, "decoded WAV length matches");
        memset(pcm, 0, (size_t)TEST_FRAMES * TEST_CHANNELS * sizeof(float));
        CHECK(ma_decoder_read_pcm_frames(&dec, pcm, TEST_FRAMES, &decoded_frames) == MA_SUCCESS, "ma_decoder_read_pcm_frames");
        CHECK(decoded_frames == TEST_FRAMES, "decoded WAV frame count matches");
        ma_decoder_uninit(&dec);
        free(wav_buf);
    }

    free(pcm);
}

extern ma_decoding_backend_vtable *euaudio_internal_vorbis_vtable(void);

static void test_vorbis_backend_linked(void)
{
    static const unsigned char invalid_ogg[32] = "not-an-ogg-vorbis-stream-header!";
    ma_decoding_backend_vtable *vt = euaudio_internal_vorbis_vtable();
    ma_data_source *backend = NULL;
    ma_result res;
    ma_decoder_config dec_cfg;
    ma_decoder dec;

    CHECK(vt != NULL, "euaudio_internal_vorbis_vtable() is non-NULL");
    if (!vt) {
        return;
    }

    res = vt->onInitMemory(NULL, invalid_ogg, sizeof(invalid_ogg), NULL, NULL, &backend);
    CHECK(res != MA_SUCCESS && backend == NULL, "vorbis vtable rejects invalid memory buffer cleanly");

    /* Confirm vtable can be registered cleanly with ma_decoder_config. */
    dec_cfg = ma_decoder_config_init(ma_format_f32, TEST_CHANNELS, TEST_SAMPLE_RATE);
    dec_cfg.ppCustomBackendVTables = &vt;
    dec_cfg.customBackendCount = 1;
    dec_cfg.encodingFormat = ma_encoding_format_vorbis;
    res = ma_decoder_init_memory(invalid_ogg, sizeof(invalid_ogg), &dec_cfg, &dec);
    CHECK(res != MA_SUCCESS, "ma_decoder_init_memory with vorbis vtable rejects invalid bytes cleanly");
}

static void test_ring_buffer_wraparound(void)
{
    ma_pcm_rb rb;
    const ma_uint32 cap_frames = 256;
    const ma_uint32 chunk = 100;
    float write_buf[100 * TEST_CHANNELS];
    float read_buf[100 * TEST_CHANNELS];
    int iter;
    ma_uint32 seq = 0;

    CHECK(ma_pcm_rb_init(ma_format_f32, TEST_CHANNELS, cap_frames, NULL, NULL, &rb) == MA_SUCCESS, "ma_pcm_rb_init");

    for (iter = 0; iter < 8; iter++) {
        ma_uint32 avail_w = ma_pcm_rb_available_write(&rb);
        ma_uint32 to_write = chunk;
        ma_uint32 to_read = chunk;
        ma_uint32 copied = 0;
        void *ptr = NULL;
        ma_uint32 j;

        CHECK(avail_w >= chunk, "ring buffer has write capacity");
        for (j = 0; j < chunk * TEST_CHANNELS; j++) {
            write_buf[j] = (float)(seq + j) * 0.001f;
        }

        while (copied < to_write) {
            ma_uint32 frames = to_write - copied;
            CHECK(ma_pcm_rb_acquire_write(&rb, &frames, &ptr) == MA_SUCCESS, "ma_pcm_rb_acquire_write");
            CHECK(frames > 0, "acquire_write returned frames");
            memcpy(ptr, write_buf + (size_t)copied * TEST_CHANNELS, (size_t)frames * TEST_CHANNELS * sizeof(float));
            CHECK(ma_pcm_rb_commit_write(&rb, frames) == MA_SUCCESS, "ma_pcm_rb_commit_write");
            copied += frames;
        }

        CHECK(ma_pcm_rb_available_read(&rb) >= chunk, "ring buffer has read data");
        copied = 0;
        while (copied < to_read) {
            ma_uint32 frames = to_read - copied;
            CHECK(ma_pcm_rb_acquire_read(&rb, &frames, &ptr) == MA_SUCCESS, "ma_pcm_rb_acquire_read");
            CHECK(frames > 0, "acquire_read returned frames");
            memcpy(read_buf + (size_t)copied * TEST_CHANNELS, ptr, (size_t)frames * TEST_CHANNELS * sizeof(float));
            CHECK(ma_pcm_rb_commit_read(&rb, frames) == MA_SUCCESS, "ma_pcm_rb_commit_read");
            copied += frames;
        }

        CHECK(memcmp(write_buf, read_buf, sizeof(write_buf)) == 0, "ring buffer round-trip bit-exact");
        seq += chunk * TEST_CHANNELS;
    }

    ma_pcm_rb_uninit(&rb);
}

static void test_null_backend_engine(void)
{
    ma_backend backends[1] = { ma_backend_null };
    ma_context ctx;
    ma_device_config dev_cfg;
    ma_device dev;
    ma_resource_manager_config rm_cfg;
    ma_resource_manager rm;
    ma_engine_config eng_cfg;
    ma_engine eng;
    ma_waveform_config wf_cfg;
    ma_waveform wf;
    ma_sound snd;
    float mix_buf[512 * TEST_CHANNELS];
    ma_uint64 read_frames = 0;
    double sum_sq = 0.0;
    size_t i;

    CHECK(ma_context_init(backends, 1, NULL, &ctx) == MA_SUCCESS, "ma_context_init (null)");
    CHECK(ctx.backend == ma_backend_null, "active backend is ma_backend_null");

    dev_cfg = ma_device_config_init(ma_device_type_playback);
    dev_cfg.playback.format = ma_format_f32;
    dev_cfg.playback.channels = TEST_CHANNELS;
    dev_cfg.sampleRate = TEST_SAMPLE_RATE;
    dev_cfg.dataCallback = null_data_callback;
    dev_cfg.pUserData = NULL;

    CHECK(ma_device_init(&ctx, &dev_cfg, &dev) == MA_SUCCESS, "ma_device_init (null)");

    ma_decoding_backend_vtable *custom_vtables[1];

    rm_cfg = ma_resource_manager_config_init();
    rm_cfg.decodedFormat = ma_format_f32;
    rm_cfg.decodedChannels = TEST_CHANNELS;
    rm_cfg.decodedSampleRate = TEST_SAMPLE_RATE;
    custom_vtables[0] = euaudio_internal_vorbis_vtable();
    if (custom_vtables[0] != NULL) {
        rm_cfg.ppCustomDecodingBackendVTables = custom_vtables;
        rm_cfg.customDecodingBackendCount = 1;
    }
    CHECK(ma_resource_manager_init(&rm_cfg, &rm) == MA_SUCCESS, "ma_resource_manager_init");

    eng_cfg = ma_engine_config_init();
    eng_cfg.pDevice = &dev;
    eng_cfg.pResourceManager = &rm;
    eng_cfg.noAutoStart = MA_TRUE;
    CHECK(ma_engine_init(&eng_cfg, &eng) == MA_SUCCESS, "ma_engine_init (null + rm)");

    /* Pull frames manually through the engine graph with an active sine waveform sound. */
    wf_cfg = ma_waveform_config_init(ma_format_f32, TEST_CHANNELS, TEST_SAMPLE_RATE, ma_waveform_type_sine, 0.5, 440.0);
    CHECK(ma_waveform_init(&wf_cfg, &wf) == MA_SUCCESS, "engine waveform init");
    CHECK(ma_sound_init_from_data_source(&eng, &wf, 0, NULL, &snd) == MA_SUCCESS, "ma_sound_init_from_data_source");
    CHECK(ma_sound_start(&snd) == MA_SUCCESS, "ma_sound_start");

    memset(mix_buf, 0, sizeof(mix_buf));
    CHECK(ma_engine_read_pcm_frames(&eng, mix_buf, 512, &read_frames) == MA_SUCCESS, "ma_engine_read_pcm_frames");
    CHECK(read_frames == 512, "engine mixed 512 frames");
    for (i = 0; i < 512u * TEST_CHANNELS; i++) {
        sum_sq += (double)mix_buf[i] * (double)mix_buf[i];
    }
    CHECK(sum_sq > 0.0, "engine output contains non-zero sine energy");

    ma_sound_uninit(&snd);
    ma_waveform_uninit(&wf);
    ma_engine_uninit(&eng);
    ma_resource_manager_uninit(&rm);
    ma_device_uninit(&dev);
    ma_context_uninit(&ctx);
}

int main(void)
{
    test_probes();
    test_sine_and_decoder();
    test_vorbis_backend_linked();
    test_ring_buffer_wraparound();
    test_null_backend_engine();

    if (failures != 0) {
        fprintf(stderr, "[smoke] FAILED with %d error(s)\n", failures);
        return 1;
    }

    printf("[smoke] ALL PASSED\n");
    return 0;
}
