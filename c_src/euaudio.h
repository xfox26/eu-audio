#ifndef EUAUDIO_H
#define EUAUDIO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(EUAUDIO_EXPORTS)
#    define EUAUDIO_API __declspec(dllexport)
#  else
#    define EUAUDIO_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define EUAUDIO_API __attribute__((visibility("default")))
#else
#  define EUAUDIO_API
#endif

/* Status / error codes */
#define EUAUDIO_OK               0
#define EUAUDIO_ERR_GENERIC     -1
#define EUAUDIO_ERR_INVALID_ARG -2
#define EUAUDIO_ERR_NOT_INIT    -3
#define EUAUDIO_ERR_NO_MEMORY   -4
#define EUAUDIO_ERR_IO          -5
#define EUAUDIO_ERR_BACKEND     -6

/* Initialization flags */
#define EUAUDIO_FLAG_NULL_BACKEND  0x01u

/* Handle type (0 indicates invalid / failure) */
typedef uintptr_t euaudio_handle;

/* ---- Metadata & diagnostics ---- */

/* Returns the eu-audio library version string (e.g. "0.1.0"). */
EUAUDIO_API const char *euaudio_version(void);

/* Returns the underlying miniaudio version string (e.g. "0.11.26"). */
EUAUDIO_API const char *euaudio_miniaudio_version(void);

/* Returns 1 if Ogg Vorbis decoding via stb_vorbis is compiled in, 0 otherwise. */
EUAUDIO_API int euaudio_has_vorbis(void);

/* Returns the last error message on the calling thread ("" if none). */
EUAUDIO_API const char *euaudio_last_error(void);

/* ---- Engine lifecycle & devices ---- */

/*
 * Initializes the global audio engine. Safe to call multiple times (idempotent).
 * Pass sample_rate=0 and channels=0 for defaults (48000 Hz, 2 channels).
 * Pass EUAUDIO_FLAG_NULL_BACKEND for headless CI / sanitizer testing.
 * Returns EUAUDIO_OK or a negative error code.
 */
EUAUDIO_API int euaudio_init(int sample_rate, int channels, uint32_t flags);

/* Returns 1 if the global engine is currently initialized, 0 otherwise. */
EUAUDIO_API int euaudio_is_initialized(void);

/* Returns the active engine sample rate in Hz (0 if not initialized). */
EUAUDIO_API int euaudio_sample_rate(void);

/* Returns the active engine channel count (0 if not initialized). */
EUAUDIO_API int euaudio_channels(void);

/* Shuts down the global engine and frees all live child handles. */
EUAUDIO_API void euaudio_shutdown(void);

/* Master output volume (0.0 = silence, 1.0 = unity). */
EUAUDIO_API int euaudio_set_master_volume(float volume);
EUAUDIO_API float euaudio_get_master_volume(void);

/*
 * Flat C device enumeration (count + name(idx); avoids C string arrays [RISK-052]).
 * Names remain valid until euaudio_shutdown(). Returns "" on out-of-range index.
 */
EUAUDIO_API int euaudio_playback_device_count(void);
EUAUDIO_API const char *euaudio_playback_device_name(int index);
EUAUDIO_API int euaudio_capture_device_count(void);
EUAUDIO_API const char *euaudio_capture_device_name(int index);

/* ---- High-level playback (ma_engine / ma_sound) ---- */

/* Fire-and-forget playback of an audio file (WAV, MP3, FLAC, OGG Vorbis). */
EUAUDIO_API int euaudio_play_oneshot(const char *path);

/* Load a sound from disk (returns 0 on failure). */
EUAUDIO_API euaudio_handle euaudio_sound_load(const char *path);

/*
 * Load a sound from an encoded memory buffer (WAV, MP3, FLAC, OGG Vorbis).
 * Copies the buffer internally so the caller may free it immediately after return.
 * Returns 0 on failure.
 */
EUAUDIO_API euaudio_handle euaudio_sound_load_memory(const void *data, size_t size);

/*
 * Load a sound from raw interleaved 32-bit float PCM samples (copied internally).
 * Returns 0 on failure.
 */
EUAUDIO_API euaudio_handle euaudio_sound_load_pcm_f32(const float *samples, size_t frame_count, int channels, int sample_rate);

/*
 * Load a sound from raw interleaved signed 16-bit PCM samples (copied internally).
 * Returns 0 on failure.
 */
EUAUDIO_API euaudio_handle euaudio_sound_load_pcm_s16(const int16_t *samples, size_t frame_count, int channels, int sample_rate);

/* Playback controls. stop() halts and rewinds to 0; pause() halts keeping cursor. */
EUAUDIO_API int euaudio_sound_start(euaudio_handle snd);
EUAUDIO_API int euaudio_sound_stop(euaudio_handle snd);
EUAUDIO_API int euaudio_sound_pause(euaudio_handle snd);
EUAUDIO_API int euaudio_sound_seek_seconds(euaudio_handle snd, double seconds);

EUAUDIO_API int euaudio_sound_is_playing(euaudio_handle snd);
EUAUDIO_API int euaudio_sound_at_end(euaudio_handle snd);

EUAUDIO_API int euaudio_sound_set_volume(euaudio_handle snd, float volume);
EUAUDIO_API float euaudio_sound_get_volume(euaudio_handle snd);

EUAUDIO_API int euaudio_sound_set_pitch(euaudio_handle snd, float pitch);
EUAUDIO_API float euaudio_sound_get_pitch(euaudio_handle snd);

EUAUDIO_API int euaudio_sound_set_pan(euaudio_handle snd, float pan);
EUAUDIO_API float euaudio_sound_get_pan(euaudio_handle snd);

EUAUDIO_API int euaudio_sound_set_looping(euaudio_handle snd, int looping);
EUAUDIO_API int euaudio_sound_is_looping(euaudio_handle snd);

/* Smoothly fade volume from volume_beg (-1 = current) to volume_end over duration_ms. */
EUAUDIO_API int euaudio_sound_fade(euaudio_handle snd, float volume_beg, float volume_end, uint64_t duration_ms);

EUAUDIO_API double euaudio_sound_get_length_seconds(euaudio_handle snd);
EUAUDIO_API double euaudio_sound_get_cursor_seconds(euaudio_handle snd);

EUAUDIO_API void euaudio_sound_destroy(euaudio_handle snd);

/* ---- Streaming / real-time synthesis (SPSC ma_pcm_rb, [RISK-050]) ---- */

/*
 * Creates a streaming f32 PCM output backed by a lock-free SPSC ring buffer.
 * Pass 0 for sample_rate/channels to match the engine; pass 0 for buffer_frames
 * to use a sensible default (~100 ms).
 * Multiple caller threads may safely write via euaudio_stream_write_f32() because
 * the producer side is protected by an internal mutex outside the audio callback.
 */
EUAUDIO_API euaudio_handle euaudio_stream_create(int sample_rate, int channels, uint32_t buffer_frames);

/*
 * Writes up to frame_count interleaved f32 PCM frames into the stream ring buffer.
 * Returns the number of frames actually written (>= 0), or a negative error code.
 */
EUAUDIO_API int euaudio_stream_write_f32(euaudio_handle stream, const float *samples, uint32_t frame_count);

/* Returns the number of frames currently writable without blocking (>= 0). */
EUAUDIO_API int euaudio_stream_available_write(euaudio_handle stream);

EUAUDIO_API int euaudio_stream_set_volume(euaudio_handle stream, float volume);
EUAUDIO_API float euaudio_stream_get_volume(euaudio_handle stream);

EUAUDIO_API void euaudio_stream_destroy(euaudio_handle stream);

/* ---- Microphone / input capture (SPSC ma_pcm_rb, [RISK-050]) ---- */

/*
 * Opens and starts an audio capture device backed by a lock-free SPSC ring buffer.
 * Pass device_index = -1 for the default capture device.
 * Pass 0 for sample_rate/channels/buffer_frames for sensible defaults.
 * Under EUAUDIO_FLAG_NULL_BACKEND, captures silent frames headlessly for CI tests.
 */
EUAUDIO_API euaudio_handle euaudio_capture_start(int sample_rate, int channels, uint32_t buffer_frames, int device_index);

/*
 * Reads up to max_frames interleaved f32 PCM frames from the capture ring buffer.
 * Consumer side is protected by an internal mutex outside the audio callback.
 * Returns the number of frames actually read (>= 0), or a negative error code.
 */
EUAUDIO_API int euaudio_capture_read_f32(euaudio_handle cap, float *out_samples, uint32_t max_frames);

/* Returns the number of frames currently readable without blocking (>= 0). */
EUAUDIO_API int euaudio_capture_available_read(euaudio_handle cap);

/* Stops and destroys a capture handle. */
EUAUDIO_API void euaudio_capture_stop(euaudio_handle cap);

#ifdef __cplusplus
}
#endif

#endif /* EUAUDIO_H */
