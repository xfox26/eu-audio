/*
 * euaudio.c — Thread-safe flat C shim over miniaudio + stb_vorbis.
 *
 * Key design choices:
 *   - Global one-time init via InitOnceExecuteOnce (Win32) / pthread_once (POSIX).
 *   - Per-thread error buffer via native Win32 TLS (TlsAlloc/DllMain) on Windows
 *     to avoid pulling libwinpthread-1.dll on MinGW posix runners ([EINS-013]),
 *     and pthread_key_t with automatic destructor on POSIX.
 *   - Real-time audio callbacks are lock-free and allocation-free.
 *   - SPSC ma_pcm_rb ring buffers protect their non-audio side (stream producer /
 *     capture consumer) with an internal mutex ([RISK-050]).
 *   - Flat device enumeration via count() + name(idx) ([RISK-052]).
 *   - Built-in miniaudio stb_vorbis ma_decoding_backend_vtable registered on
 *     ma_resource_manager and ma_decoder ([RISK-051]).
 */

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include "miniaudio.h"
#include "euaudio.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <pthread.h>
#endif

extern ma_decoding_backend_vtable *euaudio_internal_vorbis_vtable(void);
extern int euaudio_internal_has_vorbis(void);

#define EUAUDIO_VERSION_STRING    "0.1.0"
#define EUAUDIO_DEFAULT_RATE      48000
#define EUAUDIO_DEFAULT_CHANNELS  2
#define EUAUDIO_ERR_BUF_SIZE      256

/* ---- Cross-platform mutex and one-time init ---- */

#if defined(_WIN32)
typedef SRWLOCK euaudio_mutex_t;
#define EUAUDIO_MUTEX_STATIC_INIT SRWLOCK_INIT

static void euaudio_mutex_init(euaudio_mutex_t *m)
{
    InitializeSRWLock(m);
}

static void euaudio_mutex_destroy(euaudio_mutex_t *m)
{
    (void)m;
}

static void euaudio_mutex_lock(euaudio_mutex_t *m)
{
    AcquireSRWLockExclusive(m);
}

static void euaudio_mutex_unlock(euaudio_mutex_t *m)
{
    ReleaseSRWLockExclusive(m);
}

static INIT_ONCE g_tls_init_once = INIT_ONCE_STATIC_INIT;
static DWORD g_tls_err_index = TLS_OUT_OF_INDEXES;

static BOOL CALLBACK euaudio_tls_init_cb(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    (void)once;
    (void)param;
    (void)ctx;
    g_tls_err_index = TlsAlloc();
    return (g_tls_err_index != TLS_OUT_OF_INDEXES) ? TRUE : FALSE;
}

static void euaudio_tls_ensure_init(void)
{
    InitOnceExecuteOnce(&g_tls_init_once, euaudio_tls_init_cb, NULL, NULL);
}

static char *euaudio_get_err_buf(int create)
{
    char *buf;
    euaudio_tls_ensure_init();
    if (g_tls_err_index == TLS_OUT_OF_INDEXES) {
        return NULL;
    }
    buf = (char *)TlsGetValue(g_tls_err_index);
    if (buf == NULL && create) {
        buf = (char *)calloc(1, EUAUDIO_ERR_BUF_SIZE);
        if (buf != NULL) {
            TlsSetValue(g_tls_err_index, buf);
        }
    }
    return buf;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)hinst;
    if (reason == DLL_THREAD_DETACH) {
        if (g_tls_err_index != TLS_OUT_OF_INDEXES) {
            char *buf = (char *)TlsGetValue(g_tls_err_index);
            if (buf != NULL) {
                free(buf);
                TlsSetValue(g_tls_err_index, NULL);
            }
        }
    } else if (reason == DLL_PROCESS_DETACH && reserved == NULL) {
        if (g_tls_err_index != TLS_OUT_OF_INDEXES) {
            char *buf = (char *)TlsGetValue(g_tls_err_index);
            if (buf != NULL) {
                free(buf);
                TlsSetValue(g_tls_err_index, NULL);
            }
            TlsFree(g_tls_err_index);
            g_tls_err_index = TLS_OUT_OF_INDEXES;
        }
    }
    return TRUE;
}

#else /* POSIX */

typedef pthread_mutex_t euaudio_mutex_t;
#define EUAUDIO_MUTEX_STATIC_INIT PTHREAD_MUTEX_INITIALIZER

static void euaudio_mutex_init(euaudio_mutex_t *m)
{
    pthread_mutex_init(m, NULL);
}

static void euaudio_mutex_destroy(euaudio_mutex_t *m)
{
    pthread_mutex_destroy(m);
}

static void euaudio_mutex_lock(euaudio_mutex_t *m)
{
    pthread_mutex_lock(m);
}

static void euaudio_mutex_unlock(euaudio_mutex_t *m)
{
    pthread_mutex_unlock(m);
}

static pthread_once_t g_tls_init_once = PTHREAD_ONCE_INIT;
static pthread_key_t g_tls_err_key;
static int g_tls_key_ready = 0;

static void euaudio_tls_init_fn(void)
{
    if (pthread_key_create(&g_tls_err_key, free) == 0) {
        g_tls_key_ready = 1;
    }
}

static char *euaudio_get_err_buf(int create)
{
    char *buf;
    pthread_once(&g_tls_init_once, euaudio_tls_init_fn);
    if (!g_tls_key_ready) {
        return NULL;
    }
    buf = (char *)pthread_getspecific(g_tls_err_key);
    if (buf == NULL && create) {
        buf = (char *)calloc(1, EUAUDIO_ERR_BUF_SIZE);
        if (buf != NULL) {
            pthread_setspecific(g_tls_err_key, buf);
        }
    }
    return buf;
}

#endif

static void euaudio_clear_error(void)
{
    char *buf = euaudio_get_err_buf(0);
    if (buf != NULL) {
        buf[0] = '\0';
    }
}

static void euaudio_set_error(const char *fmt, ...)
{
    char *buf = euaudio_get_err_buf(1);
    va_list args;
    if (buf == NULL) {
        return;
    }
    va_start(args, fmt);
    vsnprintf(buf, EUAUDIO_ERR_BUF_SIZE, fmt, args);
    va_end(args);
}

/* ---- Internal handle types ---- */

typedef enum {
    EUAUDIO_SND_FILE = 1,
    EUAUDIO_SND_MEMORY = 2,
    EUAUDIO_SND_PCM = 3
} euaudio_sound_kind_t;

typedef struct euaudio_sound {
    struct euaudio_sound *prev;
    struct euaudio_sound *next;
    euaudio_sound_kind_t kind;
    ma_sound sound;
    ma_decoder decoder;
    ma_audio_buffer audio_buf;
    void *owned_mem;
    int sample_rate;
} euaudio_sound_t;

typedef struct euaudio_stream {
    /* Must remain the first member so ma_data_source* casts cleanly. */
    ma_data_source_base ds;
    struct euaudio_stream *prev;
    struct euaudio_stream *next;
    ma_sound sound;
    ma_pcm_rb rb;
    euaudio_mutex_t producer_lock;
    uint32_t channels;
    uint32_t sample_rate;
} euaudio_stream_t;

typedef struct euaudio_capture {
    struct euaudio_capture *prev;
    struct euaudio_capture *next;
    ma_device device;
    ma_pcm_rb rb;
    euaudio_mutex_t consumer_lock;
    uint32_t channels;
    uint32_t sample_rate;
} euaudio_capture_t;

/* ---- Global engine state (protected by g_state_lock) ---- */

static euaudio_mutex_t g_state_lock = EUAUDIO_MUTEX_STATIC_INIT;
static int g_initialized = 0;
static int g_null_backend = 0;
static int g_sample_rate = 0;
static int g_channels = 0;

static ma_context g_context;
static ma_device g_device;
static ma_resource_manager g_rm;
static ma_engine g_engine;
static ma_decoding_backend_vtable *g_custom_vtables[1];

static ma_device_info *g_playback_infos = NULL;
static ma_uint32 g_playback_count = 0;
static ma_device_info *g_capture_infos = NULL;
static ma_uint32 g_capture_count = 0;

static euaudio_sound_t *g_sounds_head = NULL;
static euaudio_stream_t *g_streams_head = NULL;
static euaudio_capture_t *g_captures_head = NULL;

/* ---- Linked list helpers (caller holds g_state_lock) ---- */

static void sound_list_add(euaudio_sound_t *s)
{
    s->prev = NULL;
    s->next = g_sounds_head;
    if (g_sounds_head != NULL) {
        g_sounds_head->prev = s;
    }
    g_sounds_head = s;
}

static int sound_list_contains(euaudio_sound_t *target)
{
    euaudio_sound_t *cur = g_sounds_head;
    while (cur != NULL) {
        if (cur == target) {
            return 1;
        }
        cur = cur->next;
    }
    return 0;
}

static int sound_list_unlink(euaudio_sound_t *target)
{
    if (!sound_list_contains(target)) {
        return 0;
    }
    if (target->prev != NULL) {
        target->prev->next = target->next;
    } else {
        g_sounds_head = target->next;
    }
    if (target->next != NULL) {
        target->next->prev = target->prev;
    }
    target->prev = NULL;
    target->next = NULL;
    return 1;
}

static void stream_list_add(euaudio_stream_t *s)
{
    s->prev = NULL;
    s->next = g_streams_head;
    if (g_streams_head != NULL) {
        g_streams_head->prev = s;
    }
    g_streams_head = s;
}

static int stream_list_contains(euaudio_stream_t *target)
{
    euaudio_stream_t *cur = g_streams_head;
    while (cur != NULL) {
        if (cur == target) {
            return 1;
        }
        cur = cur->next;
    }
    return 0;
}

static int stream_list_unlink(euaudio_stream_t *target)
{
    if (!stream_list_contains(target)) {
        return 0;
    }
    if (target->prev != NULL) {
        target->prev->next = target->next;
    } else {
        g_streams_head = target->next;
    }
    if (target->next != NULL) {
        target->next->prev = target->prev;
    }
    target->prev = NULL;
    target->next = NULL;
    return 1;
}

static void capture_list_add(euaudio_capture_t *c)
{
    c->prev = NULL;
    c->next = g_captures_head;
    if (g_captures_head != NULL) {
        g_captures_head->prev = c;
    }
    g_captures_head = c;
}

static int capture_list_contains(euaudio_capture_t *target)
{
    euaudio_capture_t *cur = g_captures_head;
    while (cur != NULL) {
        if (cur == target) {
            return 1;
        }
        cur = cur->next;
    }
    return 0;
}

static int capture_list_unlink(euaudio_capture_t *target)
{
    if (!capture_list_contains(target)) {
        return 0;
    }
    if (target->prev != NULL) {
        target->prev->next = target->next;
    } else {
        g_captures_head = target->next;
    }
    if (target->next != NULL) {
        target->next->prev = target->prev;
    }
    target->prev = NULL;
    target->next = NULL;
    return 1;
}

/* ---- Teardown helpers (no lock held, audio device stopped or detached) ---- */

static void sound_free_resources(euaudio_sound_t *s)
{
    ma_sound_uninit(&s->sound);
    if (s->kind == EUAUDIO_SND_MEMORY) {
        ma_decoder_uninit(&s->decoder);
    } else if (s->kind == EUAUDIO_SND_PCM) {
        ma_audio_buffer_uninit(&s->audio_buf);
    }
    free(s->owned_mem);
    free(s);
}

static void stream_free_resources(euaudio_stream_t *s)
{
    ma_sound_uninit(&s->sound);
    ma_data_source_uninit(&s->ds);
    ma_pcm_rb_uninit(&s->rb);
    euaudio_mutex_destroy(&s->producer_lock);
    free(s);
}

static void capture_free_resources(euaudio_capture_t *c)
{
    ma_device_uninit(&c->device);
    ma_pcm_rb_uninit(&c->rb);
    euaudio_mutex_destroy(&c->consumer_lock);
    free(c);
}

/* ---- Real-time audio callbacks (lock-free, allocation-free) ---- */

static void playback_data_callback(ma_device *pDevice, void *pOutput, const void *pInput, ma_uint32 frameCount)
{
    ma_engine *pEngine = (ma_engine *)pDevice->pUserData;
    (void)pInput;
    if (pEngine != NULL) {
        ma_engine_read_pcm_frames(pEngine, pOutput, frameCount, NULL);
    } else {
        memset(pOutput, 0, (size_t)frameCount * pDevice->playback.channels * sizeof(float));
    }
}

static ma_result stream_ds_read(ma_data_source *pDataSource, void *pFramesOut, ma_uint64 frameCount, ma_uint64 *pFramesRead)
{
    euaudio_stream_t *s = (euaudio_stream_t *)pDataSource;
    float *out = (float *)pFramesOut;
    ma_uint32 total = (ma_uint32)frameCount;
    ma_uint32 copied = 0;

    while (copied < total) {
        ma_uint32 frames = total - copied;
        void *rb_ptr = NULL;
        ma_result res = ma_pcm_rb_acquire_read(&s->rb, &frames, &rb_ptr);
        if (res != MA_SUCCESS || frames == 0) {
            break;
        }
        memcpy(out + (size_t)copied * s->channels, rb_ptr, (size_t)frames * s->channels * sizeof(float));
        ma_pcm_rb_commit_read(&s->rb, frames);
        copied += frames;
    }

    if (copied < total) {
        /* Underrun: emit silence without blocking or signaling EOF. */
        memset(out + (size_t)copied * s->channels, 0, (size_t)(total - copied) * s->channels * sizeof(float));
    }

    if (pFramesRead != NULL) {
        *pFramesRead = (ma_uint64)total;
    }
    return MA_SUCCESS;
}

static ma_result stream_ds_get_data_format(ma_data_source *pDataSource, ma_format *pFormat, ma_uint32 *pChannels, ma_uint32 *pSampleRate, ma_channel *pChannelMap, size_t channelMapCap)
{
    euaudio_stream_t *s = (euaudio_stream_t *)pDataSource;
    if (pFormat != NULL) {
        *pFormat = ma_format_f32;
    }
    if (pChannels != NULL) {
        *pChannels = s->channels;
    }
    if (pSampleRate != NULL) {
        *pSampleRate = s->sample_rate;
    }
    if (pChannelMap != NULL) {
        ma_channel_map_init_standard(ma_standard_channel_map_default, pChannelMap, channelMapCap, s->channels);
    }
    return MA_SUCCESS;
}

static ma_data_source_vtable g_stream_ds_vtable = {
    stream_ds_read,
    NULL, /* onSeek */
    stream_ds_get_data_format,
    NULL, /* onGetCursor */
    NULL, /* onGetLength */
    NULL, /* onSetLooping */
    0
};

static void capture_data_callback(ma_device *pDevice, void *pOutput, const void *pInput, ma_uint32 frameCount)
{
    euaudio_capture_t *c = (euaudio_capture_t *)pDevice->pUserData;
    const float *in = (const float *)pInput;
    ma_uint32 written = 0;

    (void)pOutput;
    if (c == NULL) {
        return;
    }

    while (written < frameCount) {
        ma_uint32 frames = frameCount - written;
        void *rb_ptr = NULL;
        ma_result res = ma_pcm_rb_acquire_write(&c->rb, &frames, &rb_ptr);
        if (res != MA_SUCCESS || frames == 0) {
            /* Overrun: drop excess silently to stay real-time safe. */
            break;
        }
        if (in != NULL) {
            memcpy(rb_ptr, in + (size_t)written * c->channels, (size_t)frames * c->channels * sizeof(float));
        } else {
            memset(rb_ptr, 0, (size_t)frames * c->channels * sizeof(float));
        }
        ma_pcm_rb_commit_write(&c->rb, frames);
        written += frames;
    }
}

/* ---- Metadata & diagnostics ---- */

EUAUDIO_API const char *euaudio_version(void)
{
    return EUAUDIO_VERSION_STRING;
}

EUAUDIO_API const char *euaudio_miniaudio_version(void)
{
    return ma_version_string();
}

EUAUDIO_API int euaudio_has_vorbis(void)
{
    return euaudio_internal_has_vorbis() && (euaudio_internal_vorbis_vtable() != NULL);
}

EUAUDIO_API const char *euaudio_last_error(void)
{
    char *buf = euaudio_get_err_buf(0);
    return (buf != NULL) ? buf : "";
}

/* ---- Engine lifecycle & devices ---- */

EUAUDIO_API int euaudio_init(int sample_rate, int channels, uint32_t flags)
{
    ma_backend null_backends[1] = { ma_backend_null };
    ma_device_config dev_cfg;
    ma_resource_manager_config rm_cfg;
    ma_engine_config eng_cfg;
    ma_device_info *pb_infos = NULL;
    ma_uint32 pb_count = 0;
    ma_device_info *cp_infos = NULL;
    ma_uint32 cp_count = 0;
    ma_result res;
    int use_null = ((flags & EUAUDIO_FLAG_NULL_BACKEND) != 0) ? 1 : 0;

    euaudio_clear_error();

    if (sample_rate < 0 || channels < 0 || channels > 32) {
        euaudio_set_error("invalid sample_rate or channels");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    if (sample_rate == 0) {
        sample_rate = EUAUDIO_DEFAULT_RATE;
    }
    if (channels == 0) {
        channels = EUAUDIO_DEFAULT_CHANNELS;
    }

    euaudio_mutex_lock(&g_state_lock);

    if (g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        return EUAUDIO_OK;
    }

    memset(&g_context, 0, sizeof(g_context));
    memset(&g_device, 0, sizeof(g_device));
    memset(&g_rm, 0, sizeof(g_rm));
    memset(&g_engine, 0, sizeof(g_engine));

    res = ma_context_init(use_null ? null_backends : NULL, use_null ? 1 : 0, NULL, &g_context);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("ma_context_init failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }

    /* Cache device enumeration lists once while context is active ([RISK-052]). */
    if (ma_context_get_devices(&g_context, &pb_infos, &pb_count, &cp_infos, &cp_count) == MA_SUCCESS) {
        if (pb_count > 0 && pb_infos != NULL) {
            g_playback_infos = (ma_device_info *)malloc((size_t)pb_count * sizeof(ma_device_info));
            if (g_playback_infos != NULL) {
                memcpy(g_playback_infos, pb_infos, (size_t)pb_count * sizeof(ma_device_info));
                g_playback_count = pb_count;
            }
        }
        if (cp_count > 0 && cp_infos != NULL) {
            g_capture_infos = (ma_device_info *)malloc((size_t)cp_count * sizeof(ma_device_info));
            if (g_capture_infos != NULL) {
                memcpy(g_capture_infos, cp_infos, (size_t)cp_count * sizeof(ma_device_info));
                g_capture_count = cp_count;
            }
        }
    }

    dev_cfg = ma_device_config_init(ma_device_type_playback);
    dev_cfg.playback.format = ma_format_f32;
    dev_cfg.playback.channels = (ma_uint32)channels;
    dev_cfg.sampleRate = (ma_uint32)sample_rate;
    dev_cfg.dataCallback = playback_data_callback;
    dev_cfg.pUserData = &g_engine;

    res = ma_device_init(&g_context, &dev_cfg, &g_device);
    if (res != MA_SUCCESS) {
        free(g_playback_infos);
        free(g_capture_infos);
        g_playback_infos = NULL;
        g_capture_infos = NULL;
        g_playback_count = 0;
        g_capture_count = 0;
        ma_context_uninit(&g_context);
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("ma_device_init failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }

    rm_cfg = ma_resource_manager_config_init();
    rm_cfg.decodedFormat = ma_format_f32;
    rm_cfg.decodedChannels = (ma_uint32)channels;
    rm_cfg.decodedSampleRate = (ma_uint32)sample_rate;
    g_custom_vtables[0] = euaudio_internal_vorbis_vtable();
    if (g_custom_vtables[0] != NULL) {
        rm_cfg.ppCustomDecodingBackendVTables = g_custom_vtables;
        rm_cfg.customDecodingBackendCount = 1;
    }

    res = ma_resource_manager_init(&rm_cfg, &g_rm);
    if (res != MA_SUCCESS) {
        ma_device_uninit(&g_device);
        free(g_playback_infos);
        free(g_capture_infos);
        g_playback_infos = NULL;
        g_capture_infos = NULL;
        g_playback_count = 0;
        g_capture_count = 0;
        ma_context_uninit(&g_context);
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("ma_resource_manager_init failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }

    eng_cfg = ma_engine_config_init();
    eng_cfg.pDevice = &g_device;
    eng_cfg.pResourceManager = &g_rm;
    eng_cfg.noAutoStart = MA_TRUE;

    res = ma_engine_init(&eng_cfg, &g_engine);
    if (res != MA_SUCCESS) {
        ma_resource_manager_uninit(&g_rm);
        ma_device_uninit(&g_device);
        free(g_playback_infos);
        free(g_capture_infos);
        g_playback_infos = NULL;
        g_capture_infos = NULL;
        g_playback_count = 0;
        g_capture_count = 0;
        ma_context_uninit(&g_context);
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("ma_engine_init failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }

    res = ma_engine_start(&g_engine);
    if (res != MA_SUCCESS) {
        ma_engine_uninit(&g_engine);
        ma_resource_manager_uninit(&g_rm);
        ma_device_uninit(&g_device);
        free(g_playback_infos);
        free(g_capture_infos);
        g_playback_infos = NULL;
        g_capture_infos = NULL;
        g_playback_count = 0;
        g_capture_count = 0;
        ma_context_uninit(&g_context);
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("ma_engine_start failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }

    g_initialized = 1;
    g_null_backend = use_null;
    g_sample_rate = sample_rate;
    g_channels = channels;

    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API int euaudio_is_initialized(void)
{
    int init;
    euaudio_mutex_lock(&g_state_lock);
    init = g_initialized;
    euaudio_mutex_unlock(&g_state_lock);
    return init;
}

EUAUDIO_API int euaudio_sample_rate(void)
{
    int rate;
    euaudio_mutex_lock(&g_state_lock);
    rate = g_initialized ? g_sample_rate : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return rate;
}

EUAUDIO_API int euaudio_channels(void)
{
    int ch;
    euaudio_mutex_lock(&g_state_lock);
    ch = g_initialized ? g_channels : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return ch;
}

EUAUDIO_API void euaudio_shutdown(void)
{
    euaudio_sound_t *sounds;
    euaudio_stream_t *streams;
    euaudio_capture_t *captures;

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        return;
    }

    /* Stop playback device first so the audio thread exits before freeing nodes. */
    ma_device_stop(&g_device);

    sounds = g_sounds_head;
    g_sounds_head = NULL;
    streams = g_streams_head;
    g_streams_head = NULL;
    captures = g_captures_head;
    g_captures_head = NULL;

    g_initialized = 0;
    g_null_backend = 0;
    g_sample_rate = 0;
    g_channels = 0;

    while (captures != NULL) {
        euaudio_capture_t *next = captures->next;
        capture_free_resources(captures);
        captures = next;
    }
    while (streams != NULL) {
        euaudio_stream_t *next = streams->next;
        stream_free_resources(streams);
        streams = next;
    }
    while (sounds != NULL) {
        euaudio_sound_t *next = sounds->next;
        sound_free_resources(sounds);
        sounds = next;
    }

    ma_engine_uninit(&g_engine);
    ma_resource_manager_uninit(&g_rm);
    ma_device_uninit(&g_device);
    ma_context_uninit(&g_context);

    free(g_playback_infos);
    free(g_capture_infos);
    g_playback_infos = NULL;
    g_capture_infos = NULL;
    g_playback_count = 0;
    g_capture_count = 0;

    euaudio_mutex_unlock(&g_state_lock);
}

EUAUDIO_API int euaudio_set_master_volume(float volume)
{
    ma_result res;
    euaudio_clear_error();
    if (volume < 0.0f) {
        volume = 0.0f;
    }
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("engine not initialized");
        return EUAUDIO_ERR_NOT_INIT;
    }
    res = ma_engine_set_volume(&g_engine, volume);
    euaudio_mutex_unlock(&g_state_lock);
    if (res != MA_SUCCESS) {
        euaudio_set_error("ma_engine_set_volume failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }
    return EUAUDIO_OK;
}

EUAUDIO_API float euaudio_get_master_volume(void)
{
    float vol = 0.0f;
    euaudio_mutex_lock(&g_state_lock);
    if (g_initialized) {
        vol = ma_engine_get_volume(&g_engine);
    }
    euaudio_mutex_unlock(&g_state_lock);
    return vol;
}

EUAUDIO_API int euaudio_playback_device_count(void)
{
    int count;
    euaudio_mutex_lock(&g_state_lock);
    count = g_initialized ? (int)g_playback_count : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return count;
}

EUAUDIO_API const char *euaudio_playback_device_name(int index)
{
    const char *name = "";
    euaudio_mutex_lock(&g_state_lock);
    if (g_initialized && index >= 0 && (ma_uint32)index < g_playback_count && g_playback_infos != NULL) {
        name = g_playback_infos[index].name;
    }
    euaudio_mutex_unlock(&g_state_lock);
    return name;
}

EUAUDIO_API int euaudio_capture_device_count(void)
{
    int count;
    euaudio_mutex_lock(&g_state_lock);
    count = g_initialized ? (int)g_capture_count : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return count;
}

EUAUDIO_API const char *euaudio_capture_device_name(int index)
{
    const char *name = "";
    euaudio_mutex_lock(&g_state_lock);
    if (g_initialized && index >= 0 && (ma_uint32)index < g_capture_count && g_capture_infos != NULL) {
        name = g_capture_infos[index].name;
    }
    euaudio_mutex_unlock(&g_state_lock);
    return name;
}

/* ---- High-level playback (ma_engine / ma_sound) ---- */

EUAUDIO_API int euaudio_play_oneshot(const char *path)
{
    ma_result res;
    euaudio_clear_error();
    if (path == NULL || path[0] == '\0') {
        euaudio_set_error("invalid path");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_set_error("engine not initialized");
        return EUAUDIO_ERR_NOT_INIT;
    }
    res = ma_engine_play_sound(&g_engine, path, NULL);
    euaudio_mutex_unlock(&g_state_lock);
    if (res != MA_SUCCESS) {
        euaudio_set_error("euaudio_play_oneshot failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_IO;
    }
    return EUAUDIO_OK;
}

EUAUDIO_API euaudio_handle euaudio_sound_load(const char *path)
{
    euaudio_sound_t *s;
    ma_result res;

    euaudio_clear_error();
    if (path == NULL || path[0] == '\0') {
        euaudio_set_error("invalid path");
        return 0;
    }

    s = (euaudio_sound_t *)calloc(1, sizeof(*s));
    if (s == NULL) {
        euaudio_set_error("out of memory");
        return 0;
    }
    s->kind = EUAUDIO_SND_FILE;

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        free(s);
        euaudio_set_error("engine not initialized");
        return 0;
    }
    s->sample_rate = g_sample_rate;
    res = ma_sound_init_from_file(&g_engine, path, 0, NULL, NULL, &s->sound);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        free(s);
        euaudio_set_error("ma_sound_init_from_file failed: %s", ma_result_description(res));
        return 0;
    }
    sound_list_add(s);
    euaudio_mutex_unlock(&g_state_lock);
    return (euaudio_handle)s;
}

EUAUDIO_API euaudio_handle euaudio_sound_load_memory(const void *data, size_t size)
{
    euaudio_sound_t *s;
    ma_decoder_config dec_cfg;
    ma_decoding_backend_vtable *vt;
    ma_result res;

    euaudio_clear_error();
    if (data == NULL || size == 0) {
        euaudio_set_error("invalid memory buffer");
        return 0;
    }

    s = (euaudio_sound_t *)calloc(1, sizeof(*s));
    if (s == NULL) {
        euaudio_set_error("out of memory");
        return 0;
    }
    s->kind = EUAUDIO_SND_MEMORY;
    s->owned_mem = malloc(size);
    if (s->owned_mem == NULL) {
        free(s);
        euaudio_set_error("out of memory copying audio buffer");
        return 0;
    }
    memcpy(s->owned_mem, data, size);

    dec_cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    vt = euaudio_internal_vorbis_vtable();
    if (vt != NULL) {
        dec_cfg.ppCustomBackendVTables = &vt;
        dec_cfg.customBackendCount = 1;
    }

    res = ma_decoder_init_memory(s->owned_mem, size, &dec_cfg, &s->decoder);
    if (res != MA_SUCCESS) {
        free(s->owned_mem);
        free(s);
        euaudio_set_error("ma_decoder_init_memory failed: %s", ma_result_description(res));
        return 0;
    }

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_decoder_uninit(&s->decoder);
        free(s->owned_mem);
        free(s);
        euaudio_set_error("engine not initialized");
        return 0;
    }
    s->sample_rate = g_sample_rate;
    res = ma_sound_init_from_data_source(&g_engine, &s->decoder, 0, NULL, &s->sound);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_decoder_uninit(&s->decoder);
        free(s->owned_mem);
        free(s);
        euaudio_set_error("ma_sound_init_from_data_source failed: %s", ma_result_description(res));
        return 0;
    }
    sound_list_add(s);
    euaudio_mutex_unlock(&g_state_lock);
    return (euaudio_handle)s;
}

static euaudio_handle sound_load_pcm_common(const void *samples, size_t frame_count, int channels, int sample_rate, ma_format fmt, size_t sample_bytes)
{
    euaudio_sound_t *s;
    ma_audio_buffer_config buf_cfg;
    ma_result res;
    size_t total_bytes;

    euaudio_clear_error();
    if (samples == NULL || frame_count == 0 || channels <= 0 || channels > 32 || sample_rate <= 0) {
        euaudio_set_error("invalid PCM parameters");
        return 0;
    }
    if (frame_count > (SIZE_MAX / (size_t)channels) / sample_bytes) {
        euaudio_set_error("PCM buffer size overflow");
        return 0;
    }
    total_bytes = frame_count * (size_t)channels * sample_bytes;

    s = (euaudio_sound_t *)calloc(1, sizeof(*s));
    if (s == NULL) {
        euaudio_set_error("out of memory");
        return 0;
    }
    s->kind = EUAUDIO_SND_PCM;
    s->owned_mem = malloc(total_bytes);
    if (s->owned_mem == NULL) {
        free(s);
        euaudio_set_error("out of memory copying PCM buffer");
        return 0;
    }
    memcpy(s->owned_mem, samples, total_bytes);

    buf_cfg = ma_audio_buffer_config_init(fmt, (ma_uint32)channels, (ma_uint64)frame_count, s->owned_mem, NULL);
    buf_cfg.sampleRate = (ma_uint32)sample_rate;
    res = ma_audio_buffer_init(&buf_cfg, &s->audio_buf);
    if (res != MA_SUCCESS) {
        free(s->owned_mem);
        free(s);
        euaudio_set_error("ma_audio_buffer_init failed: %s", ma_result_description(res));
        return 0;
    }

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_audio_buffer_uninit(&s->audio_buf);
        free(s->owned_mem);
        free(s);
        euaudio_set_error("engine not initialized");
        return 0;
    }
    s->sample_rate = sample_rate;
    res = ma_sound_init_from_data_source(&g_engine, &s->audio_buf, 0, NULL, &s->sound);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_audio_buffer_uninit(&s->audio_buf);
        free(s->owned_mem);
        free(s);
        euaudio_set_error("ma_sound_init_from_data_source failed: %s", ma_result_description(res));
        return 0;
    }
    sound_list_add(s);
    euaudio_mutex_unlock(&g_state_lock);
    return (euaudio_handle)s;
}

EUAUDIO_API euaudio_handle euaudio_sound_load_pcm_f32(const float *samples, size_t frame_count, int channels, int sample_rate)
{
    return sound_load_pcm_common(samples, frame_count, channels, sample_rate, ma_format_f32, sizeof(float));
}

EUAUDIO_API euaudio_handle euaudio_sound_load_pcm_s16(const int16_t *samples, size_t frame_count, int channels, int sample_rate)
{
    return sound_load_pcm_common(samples, frame_count, channels, sample_rate, ma_format_s16, sizeof(int16_t));
}

static euaudio_sound_t *lock_valid_sound(euaudio_handle handle)
{
    euaudio_sound_t *s = (euaudio_sound_t *)handle;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || s == NULL || !sound_list_contains(s)) {
        euaudio_mutex_unlock(&g_state_lock);
        return NULL;
    }
    return s;
}

EUAUDIO_API int euaudio_sound_start(euaudio_handle snd)
{
    euaudio_sound_t *s;
    ma_result res;
    euaudio_clear_error();
    s = lock_valid_sound(snd);
    if (s == NULL) {
        euaudio_set_error("invalid sound handle");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    res = ma_sound_start(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    if (res != MA_SUCCESS) {
        euaudio_set_error("ma_sound_start failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }
    return EUAUDIO_OK;
}

EUAUDIO_API int euaudio_sound_stop(euaudio_handle snd)
{
    euaudio_sound_t *s;
    ma_result res;
    euaudio_clear_error();
    s = lock_valid_sound(snd);
    if (s == NULL) {
        euaudio_set_error("invalid sound handle");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    res = ma_sound_stop(&s->sound);
    if (res == MA_SUCCESS) {
        ma_sound_seek_to_pcm_frame(&s->sound, 0);
    }
    euaudio_mutex_unlock(&g_state_lock);
    return (res == MA_SUCCESS) ? EUAUDIO_OK : EUAUDIO_ERR_BACKEND;
}

EUAUDIO_API int euaudio_sound_pause(euaudio_handle snd)
{
    euaudio_sound_t *s;
    ma_result res;
    euaudio_clear_error();
    s = lock_valid_sound(snd);
    if (s == NULL) {
        euaudio_set_error("invalid sound handle");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    res = ma_sound_stop(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    return (res == MA_SUCCESS) ? EUAUDIO_OK : EUAUDIO_ERR_BACKEND;
}

EUAUDIO_API int euaudio_sound_seek_seconds(euaudio_handle snd, double seconds)
{
    euaudio_sound_t *s;
    ma_uint32 src_rate = 0;
    ma_uint64 frame = 0;
    ma_result res;

    euaudio_clear_error();
    if (seconds < 0.0) {
        seconds = 0.0;
    }
    s = lock_valid_sound(snd);
    if (s == NULL) {
        euaudio_set_error("invalid sound handle");
        return EUAUDIO_ERR_INVALID_ARG;
    }
    if (ma_sound_get_data_format(&s->sound, NULL, NULL, &src_rate, NULL, 0) == MA_SUCCESS && src_rate > 0) {
        frame = (ma_uint64)(seconds * (double)src_rate);
    } else if (s->sample_rate > 0) {
        frame = (ma_uint64)(seconds * (double)s->sample_rate);
    }
    res = ma_sound_seek_to_pcm_frame(&s->sound, frame);
    euaudio_mutex_unlock(&g_state_lock);
    if (res != MA_SUCCESS) {
        euaudio_set_error("ma_sound_seek_to_pcm_frame failed: %s", ma_result_description(res));
        return EUAUDIO_ERR_BACKEND;
    }
    return EUAUDIO_OK;
}

EUAUDIO_API int euaudio_sound_is_playing(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    int playing;
    if (s == NULL) {
        return 0;
    }
    playing = ma_sound_is_playing(&s->sound) ? 1 : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return playing;
}

EUAUDIO_API int euaudio_sound_at_end(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    int at_end;
    if (s == NULL) {
        return 0;
    }
    at_end = ma_sound_at_end(&s->sound) ? 1 : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return at_end;
}

EUAUDIO_API int euaudio_sound_set_volume(euaudio_handle snd, float volume)
{
    euaudio_sound_t *s;
    if (volume < 0.0f) {
        volume = 0.0f;
    }
    s = lock_valid_sound(snd);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_volume(&s->sound, volume);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API float euaudio_sound_get_volume(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    float vol;
    if (s == NULL) {
        return 0.0f;
    }
    vol = ma_sound_get_volume(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    return vol;
}

EUAUDIO_API int euaudio_sound_set_pitch(euaudio_handle snd, float pitch)
{
    euaudio_sound_t *s;
    if (pitch <= 0.0f) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    s = lock_valid_sound(snd);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_pitch(&s->sound, pitch);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API float euaudio_sound_get_pitch(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    float pitch;
    if (s == NULL) {
        return 0.0f;
    }
    pitch = ma_sound_get_pitch(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    return pitch;
}

EUAUDIO_API int euaudio_sound_set_pan(euaudio_handle snd, float pan)
{
    euaudio_sound_t *s;
    if (pan < -1.0f) {
        pan = -1.0f;
    } else if (pan > 1.0f) {
        pan = 1.0f;
    }
    s = lock_valid_sound(snd);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_pan(&s->sound, pan);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API float euaudio_sound_get_pan(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    float pan;
    if (s == NULL) {
        return 0.0f;
    }
    pan = ma_sound_get_pan(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    return pan;
}

EUAUDIO_API int euaudio_sound_set_looping(euaudio_handle snd, int looping)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_looping(&s->sound, looping ? MA_TRUE : MA_FALSE);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API int euaudio_sound_is_looping(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    int looping;
    if (s == NULL) {
        return 0;
    }
    looping = ma_sound_is_looping(&s->sound) ? 1 : 0;
    euaudio_mutex_unlock(&g_state_lock);
    return looping;
}

EUAUDIO_API int euaudio_sound_fade(euaudio_handle snd, float volume_beg, float volume_end, uint64_t duration_ms)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_fade_in_milliseconds(&s->sound, volume_beg, volume_end, (ma_uint64)duration_ms);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API double euaudio_sound_get_length_seconds(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    float len = 0.0f;
    if (s == NULL) {
        return 0.0;
    }
    if (ma_sound_get_length_in_seconds(&s->sound, &len) != MA_SUCCESS) {
        len = 0.0f;
    }
    euaudio_mutex_unlock(&g_state_lock);
    return (double)len;
}

EUAUDIO_API double euaudio_sound_get_cursor_seconds(euaudio_handle snd)
{
    euaudio_sound_t *s = lock_valid_sound(snd);
    float cur = 0.0f;
    if (s == NULL) {
        return 0.0;
    }
    if (ma_sound_get_cursor_in_seconds(&s->sound, &cur) != MA_SUCCESS) {
        cur = 0.0f;
    }
    euaudio_mutex_unlock(&g_state_lock);
    return (double)cur;
}

EUAUDIO_API void euaudio_sound_destroy(euaudio_handle snd)
{
    euaudio_sound_t *s = (euaudio_sound_t *)snd;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || s == NULL || !sound_list_unlink(s)) {
        euaudio_mutex_unlock(&g_state_lock);
        return;
    }
    sound_free_resources(s);
    euaudio_mutex_unlock(&g_state_lock);
}

/* ---- Streaming / real-time synthesis (SPSC ma_pcm_rb, [RISK-050]) ---- */

EUAUDIO_API euaudio_handle euaudio_stream_create(int sample_rate, int channels, uint32_t buffer_frames)
{
    euaudio_stream_t *s;
    ma_data_source_config ds_cfg;
    ma_result res;

    euaudio_clear_error();
    if (sample_rate < 0 || channels < 0 || channels > 32) {
        euaudio_set_error("invalid stream parameters");
        return 0;
    }

    s = (euaudio_stream_t *)calloc(1, sizeof(*s));
    if (s == NULL) {
        euaudio_set_error("out of memory");
        return 0;
    }

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        free(s);
        euaudio_set_error("engine not initialized");
        return 0;
    }

    if (sample_rate == 0) {
        sample_rate = g_sample_rate;
    }
    if (channels == 0) {
        channels = g_channels;
    }
    if (buffer_frames == 0) {
        buffer_frames = (uint32_t)(sample_rate / 10); /* ~100 ms default */
        if (buffer_frames < 256u) {
            buffer_frames = 256u;
        }
    }

    s->sample_rate = (uint32_t)sample_rate;
    s->channels = (uint32_t)channels;
    euaudio_mutex_init(&s->producer_lock);

    res = ma_pcm_rb_init(ma_format_f32, s->channels, buffer_frames, NULL, NULL, &s->rb);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_mutex_destroy(&s->producer_lock);
        free(s);
        euaudio_set_error("ma_pcm_rb_init failed: %s", ma_result_description(res));
        return 0;
    }

    ds_cfg = ma_data_source_config_init();
    ds_cfg.vtable = &g_stream_ds_vtable;
    res = ma_data_source_init(&ds_cfg, &s->ds);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_pcm_rb_uninit(&s->rb);
        euaudio_mutex_destroy(&s->producer_lock);
        free(s);
        euaudio_set_error("ma_data_source_init failed: %s", ma_result_description(res));
        return 0;
    }

    res = ma_sound_init_from_data_source(&g_engine, &s->ds, 0, NULL, &s->sound);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_data_source_uninit(&s->ds);
        ma_pcm_rb_uninit(&s->rb);
        euaudio_mutex_destroy(&s->producer_lock);
        free(s);
        euaudio_set_error("ma_sound_init_from_data_source (stream) failed: %s", ma_result_description(res));
        return 0;
    }

    res = ma_sound_start(&s->sound);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_sound_uninit(&s->sound);
        ma_data_source_uninit(&s->ds);
        ma_pcm_rb_uninit(&s->rb);
        euaudio_mutex_destroy(&s->producer_lock);
        free(s);
        euaudio_set_error("ma_sound_start (stream) failed: %s", ma_result_description(res));
        return 0;
    }

    stream_list_add(s);
    euaudio_mutex_unlock(&g_state_lock);
    return (euaudio_handle)s;
}

static euaudio_stream_t *lock_valid_stream(euaudio_handle handle)
{
    euaudio_stream_t *s = (euaudio_stream_t *)handle;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || s == NULL || !stream_list_contains(s)) {
        euaudio_mutex_unlock(&g_state_lock);
        return NULL;
    }
    return s;
}

EUAUDIO_API int euaudio_stream_write_f32(euaudio_handle stream, const float *samples, uint32_t frame_count)
{
    euaudio_stream_t *s;
    ma_uint32 written = 0;

    if (samples == NULL || frame_count == 0) {
        return (frame_count == 0) ? 0 : EUAUDIO_ERR_INVALID_ARG;
    }

    s = lock_valid_stream(stream);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }

    /* Protect producer side of SPSC ma_pcm_rb without blocking the audio callback ([RISK-050]). */
    euaudio_mutex_lock(&s->producer_lock);
    while (written < frame_count) {
        ma_uint32 frames = frame_count - written;
        void *rb_ptr = NULL;
        ma_result res = ma_pcm_rb_acquire_write(&s->rb, &frames, &rb_ptr);
        if (res != MA_SUCCESS || frames == 0) {
            break;
        }
        memcpy(rb_ptr, samples + (size_t)written * s->channels, (size_t)frames * s->channels * sizeof(float));
        ma_pcm_rb_commit_write(&s->rb, frames);
        written += frames;
    }
    euaudio_mutex_unlock(&s->producer_lock);
    euaudio_mutex_unlock(&g_state_lock);
    return (int)written;
}

EUAUDIO_API int euaudio_stream_available_write(euaudio_handle stream)
{
    euaudio_stream_t *s = lock_valid_stream(stream);
    ma_uint32 avail;
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    avail = ma_pcm_rb_available_write(&s->rb);
    euaudio_mutex_unlock(&g_state_lock);
    return (int)avail;
}

EUAUDIO_API int euaudio_stream_set_volume(euaudio_handle stream, float volume)
{
    euaudio_stream_t *s;
    if (volume < 0.0f) {
        volume = 0.0f;
    }
    s = lock_valid_stream(stream);
    if (s == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    ma_sound_set_volume(&s->sound, volume);
    euaudio_mutex_unlock(&g_state_lock);
    return EUAUDIO_OK;
}

EUAUDIO_API float euaudio_stream_get_volume(euaudio_handle stream)
{
    euaudio_stream_t *s = lock_valid_stream(stream);
    float vol;
    if (s == NULL) {
        return 0.0f;
    }
    vol = ma_sound_get_volume(&s->sound);
    euaudio_mutex_unlock(&g_state_lock);
    return vol;
}

EUAUDIO_API void euaudio_stream_destroy(euaudio_handle stream)
{
    euaudio_stream_t *s = (euaudio_stream_t *)stream;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || s == NULL || !stream_list_unlink(s)) {
        euaudio_mutex_unlock(&g_state_lock);
        return;
    }
    stream_free_resources(s);
    euaudio_mutex_unlock(&g_state_lock);
}

/* ---- Microphone / input capture (SPSC ma_pcm_rb, [RISK-050]) ---- */

EUAUDIO_API euaudio_handle euaudio_capture_start(int sample_rate, int channels, uint32_t buffer_frames, int device_index)
{
    euaudio_capture_t *c;
    ma_device_config dev_cfg;
    ma_result res;

    euaudio_clear_error();
    if (sample_rate < 0 || channels < 0 || channels > 32) {
        euaudio_set_error("invalid capture parameters");
        return 0;
    }

    c = (euaudio_capture_t *)calloc(1, sizeof(*c));
    if (c == NULL) {
        euaudio_set_error("out of memory");
        return 0;
    }

    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized) {
        euaudio_mutex_unlock(&g_state_lock);
        free(c);
        euaudio_set_error("engine not initialized");
        return 0;
    }

    if (sample_rate == 0) {
        sample_rate = g_sample_rate;
    }
    if (channels == 0) {
        channels = 1;
    }
    if (buffer_frames == 0) {
        buffer_frames = (uint32_t)(sample_rate / 10);
        if (buffer_frames < 256u) {
            buffer_frames = 256u;
        }
    }

    if (device_index >= 0 && (ma_uint32)device_index >= g_capture_count) {
        euaudio_mutex_unlock(&g_state_lock);
        free(c);
        euaudio_set_error("capture device index out of range");
        return 0;
    }

    c->sample_rate = (uint32_t)sample_rate;
    c->channels = (uint32_t)channels;
    euaudio_mutex_init(&c->consumer_lock);

    res = ma_pcm_rb_init(ma_format_f32, c->channels, buffer_frames, NULL, NULL, &c->rb);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        euaudio_mutex_destroy(&c->consumer_lock);
        free(c);
        euaudio_set_error("ma_pcm_rb_init (capture) failed: %s", ma_result_description(res));
        return 0;
    }

    dev_cfg = ma_device_config_init(ma_device_type_capture);
    dev_cfg.capture.format = ma_format_f32;
    dev_cfg.capture.channels = c->channels;
    if (device_index >= 0 && g_capture_infos != NULL) {
        dev_cfg.capture.pDeviceID = &g_capture_infos[device_index].id;
    }
    dev_cfg.sampleRate = c->sample_rate;
    dev_cfg.dataCallback = capture_data_callback;
    dev_cfg.pUserData = c;

    res = ma_device_init(&g_context, &dev_cfg, &c->device);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_pcm_rb_uninit(&c->rb);
        euaudio_mutex_destroy(&c->consumer_lock);
        free(c);
        euaudio_set_error("ma_device_init (capture) failed: %s", ma_result_description(res));
        return 0;
    }

    res = ma_device_start(&c->device);
    if (res != MA_SUCCESS) {
        euaudio_mutex_unlock(&g_state_lock);
        ma_device_uninit(&c->device);
        ma_pcm_rb_uninit(&c->rb);
        euaudio_mutex_destroy(&c->consumer_lock);
        free(c);
        euaudio_set_error("ma_device_start (capture) failed: %s", ma_result_description(res));
        return 0;
    }

    capture_list_add(c);
    euaudio_mutex_unlock(&g_state_lock);
    return (euaudio_handle)c;
}

static euaudio_capture_t *lock_valid_capture(euaudio_handle handle)
{
    euaudio_capture_t *c = (euaudio_capture_t *)handle;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || c == NULL || !capture_list_contains(c)) {
        euaudio_mutex_unlock(&g_state_lock);
        return NULL;
    }
    return c;
}

EUAUDIO_API int euaudio_capture_read_f32(euaudio_handle cap, float *out_samples, uint32_t max_frames)
{
    euaudio_capture_t *c;
    ma_uint32 copied = 0;

    if (out_samples == NULL || max_frames == 0) {
        return (max_frames == 0) ? 0 : EUAUDIO_ERR_INVALID_ARG;
    }

    c = lock_valid_capture(cap);
    if (c == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }

    /* Protect consumer side of SPSC ma_pcm_rb outside the audio callback ([RISK-050]). */
    euaudio_mutex_lock(&c->consumer_lock);
    while (copied < max_frames) {
        ma_uint32 frames = max_frames - copied;
        void *rb_ptr = NULL;
        ma_result res = ma_pcm_rb_acquire_read(&c->rb, &frames, &rb_ptr);
        if (res != MA_SUCCESS || frames == 0) {
            break;
        }
        memcpy(out_samples + (size_t)copied * c->channels, rb_ptr, (size_t)frames * c->channels * sizeof(float));
        ma_pcm_rb_commit_read(&c->rb, frames);
        copied += frames;
    }
    euaudio_mutex_unlock(&c->consumer_lock);
    euaudio_mutex_unlock(&g_state_lock);
    return (int)copied;
}

EUAUDIO_API int euaudio_capture_available_read(euaudio_handle cap)
{
    euaudio_capture_t *c = lock_valid_capture(cap);
    ma_uint32 avail;
    if (c == NULL) {
        return EUAUDIO_ERR_INVALID_ARG;
    }
    avail = ma_pcm_rb_available_read(&c->rb);
    euaudio_mutex_unlock(&g_state_lock);
    return (int)avail;
}

EUAUDIO_API void euaudio_capture_stop(euaudio_handle cap)
{
    euaudio_capture_t *c = (euaudio_capture_t *)cap;
    euaudio_mutex_lock(&g_state_lock);
    if (!g_initialized || c == NULL || !capture_list_unlink(c)) {
        euaudio_mutex_unlock(&g_state_lock);
        return;
    }
    capture_free_resources(c);
    euaudio_mutex_unlock(&g_state_lock);
}
