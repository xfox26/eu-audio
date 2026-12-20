/*
 * test_threads.c — Concurrency & sanitizer stress test for eu-audio.
 *
 * Validates under EUAUDIO_FLAG_NULL_BACKEND (TSan / ASan / Win64):
 *   1. Concurrent euaudio_init() calls from multiple threads (idempotent init).
 *   2. Multi-producer concurrent writes into the same SPSC euaudio_stream handle
 *      while the audio callback drains it ([RISK-050]).
 *   3. Concurrent per-thread error isolation via euaudio_last_error() ([EINS-013]).
 *   4. Concurrent capture reads while the null capture callback produces frames.
 *   5. Concurrent sound load/start/control/destroy across worker threads.
 *   6. Clean euaudio_shutdown() with zero leaks or races.
 */

#include "euaudio.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
typedef HANDLE th_t;
static int th_create(th_t *t, DWORD (WINAPI *fn)(LPVOID), void *arg)
{
    *t = CreateThread(NULL, 0, fn, arg, 0, NULL);
    return (*t != NULL) ? 0 : -1;
}
static void th_join(th_t t)
{
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
static void sleep_ms(unsigned int ms) { Sleep(ms); }
#define TH_RET DWORD WINAPI
#define TH_ARG LPVOID
#define TH_ZERO 0
#else
#  include <pthread.h>
#  include <unistd.h>
typedef pthread_t th_t;
static int th_create(th_t *t, void *(*fn)(void *), void *arg)
{
    return pthread_create(t, NULL, fn, arg);
}
static void th_join(th_t t)
{
    pthread_join(t, NULL);
}
static void sleep_ms(unsigned int ms) { usleep((useconds_t)ms * 1000u); }
#define TH_RET void *
#define TH_ARG void *
#define TH_ZERO NULL
#endif

#define NUM_WORKERS 4
#define ITERS       120

typedef struct {
    int id;
    euaudio_handle stream;
    euaudio_handle capture;
    int errors;
} worker_ctx_t;

static TH_RET init_worker(TH_ARG arg)
{
    worker_ctx_t *w = (worker_ctx_t *)arg;
    if (euaudio_init(48000, 2, EUAUDIO_FLAG_NULL_BACKEND) != EUAUDIO_OK) {
        w->errors++;
    }
    return TH_ZERO;
}

static TH_RET stress_worker(TH_ARG arg)
{
    worker_ctx_t *w = (worker_ctx_t *)arg;
    float chunk[128 * 2];
    float cap_buf[128];
    float sfx[64 * 2];
    int i;

    for (i = 0; i < 128 * 2; i++) {
        chunk[i] = (float)(w->id + 1) * 0.05f;
    }
    for (i = 0; i < 64 * 2; i++) {
        sfx[i] = 0.1f * (float)sin((double)i * 0.1);
    }

    for (i = 0; i < ITERS; i++) {
        int wr = euaudio_stream_write_f32(w->stream, chunk, 128);
        if (wr < 0) {
            w->errors++;
        }

        if ((i % 4) == 0) {
            int rd = euaudio_capture_read_f32(w->capture, cap_buf, 128);
            if (rd < 0) {
                w->errors++;
            }
        }

        if ((i % 8) == 0) {
            euaudio_handle snd = euaudio_sound_load_pcm_f32(sfx, 64, 2, 48000);
            if (snd == 0) {
                w->errors++;
            } else {
                euaudio_sound_set_volume(snd, 0.2f);
                euaudio_sound_start(snd);
                euaudio_sound_stop(snd);
                euaudio_sound_destroy(snd);
            }
        }

        if ((i % 10) == 0) {
            /* Force per-thread TLS error write and verify isolation. */
            if (euaudio_sound_load_memory(NULL, 0) != 0) {
                w->errors++;
            }
            if (strlen(euaudio_last_error()) == 0) {
                w->errors++;
            }
        }

        if ((i % 20) == 0) {
            sleep_ms(1);
        }
    }

    return TH_ZERO;
}

int main(void)
{
    th_t threads[NUM_WORKERS];
    worker_ctx_t ctx[NUM_WORKERS];
    euaudio_handle stream;
    euaudio_handle capture;
    int i;
    int total_errors = 0;

    memset(ctx, 0, sizeof(ctx));

    /* 1) Concurrent idempotent euaudio_init() */
    for (i = 0; i < NUM_WORKERS; i++) {
        ctx[i].id = i;
        if (th_create(&threads[i], init_worker, &ctx[i]) != 0) {
            fprintf(stderr, "FAIL: create init worker %d\n", i);
            return 1;
        }
    }
    for (i = 0; i < NUM_WORKERS; i++) {
        th_join(threads[i]);
        total_errors += ctx[i].errors;
    }
    if (total_errors != 0 || !euaudio_is_initialized()) {
        fprintf(stderr, "FAIL: concurrent init errors=%d\n", total_errors);
        euaudio_shutdown();
        return 1;
    }

    /* 2) Concurrent stream writers + capture readers + sound churn + TLS errors */
    stream = euaudio_stream_create(48000, 2, 4096);
    capture = euaudio_capture_start(48000, 1, 4096, -1);
    if (stream == 0 || capture == 0) {
        fprintf(stderr, "FAIL: create stream/capture: %s\n", euaudio_last_error());
        euaudio_shutdown();
        return 1;
    }

    for (i = 0; i < NUM_WORKERS; i++) {
        ctx[i].id = i;
        ctx[i].stream = stream;
        ctx[i].capture = capture;
        ctx[i].errors = 0;
        if (th_create(&threads[i], stress_worker, &ctx[i]) != 0) {
            fprintf(stderr, "FAIL: create stress worker %d\n", i);
            euaudio_shutdown();
            return 1;
        }
    }
    for (i = 0; i < NUM_WORKERS; i++) {
        th_join(threads[i]);
        total_errors += ctx[i].errors;
    }

    euaudio_capture_stop(capture);
    euaudio_stream_destroy(stream);
    euaudio_shutdown();

    if (total_errors != 0) {
        fprintf(stderr, "[threads] FAILED with %d error(s)\n", total_errors);
        return 1;
    }

    printf("[threads] ALL PASSED\n");
    return 0;
}
