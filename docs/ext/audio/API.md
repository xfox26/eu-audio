# eu-audio — API Reference

> Auto-generated from `--**` docstrings in `include/ext/audio/` by `gen_ext_docs.py`.

## Modules

| Module | Summary | Exports |
| :--- | :--- | :--- |
| [`audio.e`](#audioe) | **Layer 1 — Simple API ("Euphoria style") & Public Entry Point.** | 20 routines, 8 constants |
| [`capture.e`](#capturee) | **Layer 2 (Complete) + Threaded (`std/thread.e`) — Audio Capture & DSP/VU** | 11 routines, 0 constants |
| [`sound.e`](#sounde) | **Layer 2 — Complete Playback API** (re-exported by `ext/audio/audio.e`). | 22 routines, 0 constants |
| [`stream.e`](#streame) | **Layer 2 (Complete) + Threaded (`std/thread.e`) — Real-Time PCM Streaming** | 8 routines, 0 constants |
| [`loader.e`](#loadere) | **Internal / Low-Level FFI Layer** — Shared-library loader and raw C ABI bindings | 9 routines, 59 constants, 1 variables |

## `audio.e`

**Layer 1 — Simple API ("Euphoria style") & Public Entry Point.**

Including `ext/audio/audio.e` gives you a single entry point for all 3 API tiers:
- **Simple (Layer 1 — `audio.e`):** auto-initializes the engine at `48000 Hz`, stereo
  on first call (`audio_play`, `audio_load`, `audio_start`, `audio_volume`,
  `audio_pause`, `audio_stop`, `audio_free`), plus engine lifecycle and device listing.
- **Complete (Layer 2 — `sound.e`, `stream.e`, `capture.e`):** fine-grained playback
  (memory/PCM buffers, seek, pitch, pan, loop, fade, cursor/length), SPSC PCM output
  streams, SPSC capture streams, and DSP/VU helpers (`audio_rms`, `audio_peak`,
  `audio_db`, `audio_vu_level`).
- **Threaded (`std/thread.e` workers in `stream.e` and `capture.e`):** channel-driven
  background workers (`stream_start_worker`, `stream_stop_worker`,
  `capture_start_vu_worker`, `capture_start_pcm_worker`, `capture_stop_worker`).

Note: `loader.e` is an internal FFI layer used by the modules above.

### Constants

| Name | Value | Description |
| :--- | :--- | :--- |
| `AUDIO_OK` | `EUAUDIO_OK` | (`0`) Operation completed successfully. |
| `AUDIO_ERR_GENERIC` | `EUAUDIO_ERR_GENERIC` | (`-1`) Generic / unspecified failure. |
| `AUDIO_ERR_INVALID_ARG` | `EUAUDIO_ERR_INVALID_ARG` | (`-2`) Invalid argument, out-of-range value, or stale handle. |
| `AUDIO_ERR_NOT_INIT` | `EUAUDIO_ERR_NOT_INIT` | (`-3`) Global audio engine is not initialized. |
| `AUDIO_ERR_NO_MEMORY` | `EUAUDIO_ERR_NO_MEMORY` | (`-4`) Memory allocation failure. |
| `AUDIO_ERR_IO` | `EUAUDIO_ERR_IO` | (`-5`) File I/O or audio decoding failure. |
| `AUDIO_ERR_BACKEND` | `EUAUDIO_ERR_BACKEND` | (`-6`) Audio backend or device failure. |
| `AUDIO_FLAG_NULL_BACKEND` | `EUAUDIO_FLAG_NULL_BACKEND` | (`1`) Use headless `MA_BACKEND_NULL` backend (for CI, ASan, and TSan). |

### Routines

#### `audio_version`

```euphoria
public function audio_version()
```

Return the `eu-audio` version string.

Returns:
Semantic version string (e.g. `"0.1.0"`).

#### `audio_miniaudio_version`

```euphoria
public function audio_miniaudio_version()
```

Return the bundled `miniaudio` version string.

Returns:
Upstream version string (e.g. `"0.11.26"`).

#### `audio_has_vorbis`

```euphoria
public function audio_has_vorbis()
```

Query whether Ogg Vorbis decoding (`stb_vorbis`) is compiled into the native library.

Returns:
`1` if Ogg Vorbis support is enabled, `0` otherwise.

#### `audio_last_error`

```euphoria
public function audio_last_error()
```

Return the last error message recorded on the calling OS thread.
Isolated per thread via native Win32 TLS (`TlsAlloc`/`DllMain`) on Windows and
`pthread_key_t` on POSIX.

Returns:
Error message string, or `""` if no error has occurred on this thread.

#### `audio_init`

```euphoria
public function audio_init(integer sample_rate = 0, integer channels = 0, atom flags = 0)
```

Initialize the global audio engine. Safe to call multiple times (idempotent).

Parameters:
- `sample_rate`: output sample rate in Hz (`0` defaults to `48000`).
- `channels`: output channel count (`0` defaults to `2` stereo).
- `flags`: bitmask (pass `AUDIO_FLAG_NULL_BACKEND` for headless CI / sanitizers).

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_is_initialized`

```euphoria
public function audio_is_initialized()
```

Query whether the global audio engine is currently initialized.

Returns:
`1` if initialized, `0` otherwise.

#### `audio_shutdown`

```euphoria
public procedure audio_shutdown()
```

Shut down the global audio engine, stop active audio device threads, and release
all still-open sounds, streams, and capture handles. Call from the main thread after
joining any `std/thread.e` workers. Safe to call multiple times.

#### `audio_sample_rate`

```euphoria
public function audio_sample_rate()
```

Return the active engine sample rate in Hz.

Returns:
Sample rate in Hz (e.g. `48000`), or `0` if the engine is not initialized.

#### `audio_channels`

```euphoria
public function audio_channels()
```

Return the active engine output channel count.

Returns:
Number of output channels (e.g. `2`), or `0` if the engine is not initialized.

#### `audio_set_master_volume`

```euphoria
public function audio_set_master_volume(atom volume)
```

Set the global master output volume multiplier.
Values below `0.0` are clamped to `0.0`.

Parameters:
- `volume`: linear gain (`0.0` = silence, `1.0` = unity, `> 1.0` = amplification).

Returns:
`AUDIO_OK` (`0`) on success, or `AUDIO_ERR_NOT_INIT` / negative error code.

#### `audio_master_volume`

```euphoria
public function audio_master_volume()
```

Get the current global master output volume multiplier.

Returns:
Linear gain value (`0.0` if the engine is not initialized).

#### `audio_playback_devices`

```euphoria
public function audio_playback_devices()
```

Enumerate available playback device names using flat C `count()` + `name(idx)` calls.
Automatically initializes the engine with defaults if not already started.

Returns:
Sequence of UTF-8 device name strings (empty sequence on failure).

#### `audio_capture_devices`

```euphoria
public function audio_capture_devices()
```

Enumerate available capture device names using flat C `count()` + `name(idx)` calls.
Automatically initializes the engine with defaults if not already started.

Returns:
Sequence of UTF-8 device name strings (empty sequence on failure).

#### `audio_play`

```euphoria
public function audio_play(sequence path)
```

Play an audio file (WAV, MP3, FLAC, or OGG Vorbis) fire-and-forget.
Automatically initializes the engine with default settings (`48000 Hz`, stereo)
on first call. Safe to call concurrently from multiple worker threads for SFX.

Parameters:
- `path`: filesystem path to the audio file.

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_load`

```euphoria
public function audio_load(sequence path)
```

Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.
Automatically initializes the engine with default settings (`48000 Hz`, stereo)
on first call.

Parameters:
- `path`: filesystem path to the audio file.

Returns:
Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).

#### `audio_start`

```euphoria
public function audio_start(atom snd)
```

Start or resume playback of sound handle `snd`.

Parameters:
- `snd`: sound handle returned by `audio_load()` or `sound_load*()`.

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_volume`

```euphoria
public function audio_volume(atom snd, atom volume)
```

Set the linear volume multiplier of sound handle `snd`.

Parameters:
- `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
- `volume`: linear gain (`0.0` = silence, `1.0` = unity).

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_stop`

```euphoria
public function audio_stop(atom snd)
```

Stop playback of sound handle `snd` and rewind its cursor to `0.0` seconds.

Parameters:
- `snd`: sound handle returned by `audio_load()` or `sound_load*()`.

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_pause`

```euphoria
public function audio_pause(atom snd)
```

Pause playback of sound handle `snd` while preserving its current cursor position.

Parameters:
- `snd`: sound handle returned by `audio_load()` or `sound_load*()`.

Returns:
`AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.

#### `audio_free`

```euphoria
public procedure audio_free(atom snd)
```

Release sound handle `snd` and free its native resources. Safe to call twice
or with a stale/zero handle.

Parameters:
- `snd`: sound handle returned by `audio_load()` or `sound_load*()`.

## `capture.e`

**Layer 2 (Complete) + Threaded (`std/thread.e`) — Audio Capture & DSP/VU**
(re-exported by `ext/audio/audio.e`).

Captures microphone/input audio through a lock-free SPSC `ma_pcm_rb` ring buffer
(`[RISK-050]`). Overruns drop excess samples silently in the audio callback instead
of blocking. Includes pure-Euphoria DSP helpers (`audio_rms`, `audio_peak`,
`audio_db`, `audio_vu_level`) and non-blocking background workers ready for UI
consumers such as `eu-lvgl`.

### Routines

#### `capture_start`

```euphoria
public function capture_start(integer sample_rate = 0, integer channels = 1, integer buffer_frames = 0, integer device_index = -1)
```

Open and start an audio capture device backed by a lock-free SPSC ring buffer.
Under `AUDIO_FLAG_NULL_BACKEND`, captures silent frames headlessly for CI tests.

Parameters:
- `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
- `channels`: channel count (default `1` mono).
- `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).
- `device_index`: zero-based index from `audio_capture_devices()`, or `-1` for default.

Returns:
Non-zero capture handle on success, or `0` on failure (check `audio_last_error()`).

#### `capture_read_f32`

```euphoria
public function capture_read_f32(atom cap, integer max_frames, integer channels = 1)
```

Read up to `max_frames` interleaved 32-bit float PCM frames from capture handle `cap`.
Consumer side is mutex-protected outside the audio callback (`[RISK-050]`).

Parameters:
- `cap`: capture handle returned by `capture_start()`.
- `max_frames`: maximum number of PCM frames to read.
- `channels`: channel count matching `capture_start()` (default `1`).

Returns:
Sequence of interleaved float samples (`length = frames_read * channels`), or `{}`
if no frames are currently available.

#### `capture_available_read`

```euphoria
public function capture_available_read(atom cap)
```

Query the number of PCM frames currently readable from `cap` without blocking.

Parameters:
- `cap`: capture handle returned by `capture_start()`.

Returns:
Available readable frames (`>= 0`), or a negative error code on invalid handle.

#### `capture_stop`

```euphoria
public procedure capture_stop(atom cap)
```

Stop and destroy a capture handle, releasing its device and ring buffer.
Always stop any associated `capture_start_*_worker()` thread before calling this.
Safe to call twice or with a stale/zero handle.

Parameters:
- `cap`: capture handle returned by `capture_start()`.

#### `audio_rms`

```euphoria
public function audio_rms(sequence samples)
```

Compute the Root Mean Square (RMS) amplitude of a sequence of float PCM samples.

Parameters:
- `samples`: sequence of floating-point PCM samples.

Returns:
RMS amplitude (`>= 0.0`), or `0.0` when `samples` is empty.

#### `audio_peak`

```euphoria
public function audio_peak(sequence samples)
```

Compute the peak absolute amplitude of a sequence of float PCM samples.

Parameters:
- `samples`: sequence of floating-point PCM samples.

Returns:
Maximum `|sample|` value (`>= 0.0`), or `0.0` when `samples` is empty.

#### `audio_db`

```euphoria
public function audio_db(atom rms, atom floor_db = -96.0)
```

Convert a linear RMS amplitude (`>= 0.0`) to decibels relative to full scale (dBFS).

Parameters:
- `rms`: linear RMS amplitude (e.g. from `audio_rms()`).
- `floor_db`: minimum dB floor returned for silence or quiet signals (default `-96.0`).

Returns:
Level in dBFS, clamped to at least `floor_db`.

#### `audio_vu_level`

```euphoria
public function audio_vu_level(sequence samples, atom floor_db = -60.0)
```

Compute a normalized VU meter level in `[0.0, 1.0]` from float PCM samples.
Maps `floor_db .. 0.0 dBFS` linearly onto `0.0 .. 1.0`.

Parameters:
- `samples`: sequence of floating-point PCM samples.
- `floor_db`: negative dBFS value corresponding to meter level `0.0` (default `-60.0`).

Returns:
Normalized level in `[0.0, 1.0]`.

#### `capture_start_vu_worker`

```euphoria
public function capture_start_vu_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.03)
```

**Threaded (`std/thread.e`)** — Start a background OS worker thread that reads
blocks from `cap` and publishes `{rms, db, peak, vu}` tuples to `out_ch` using
non-blocking `chan_try_send()` (ready for UI consumers such as `eu-lvgl`).

Parameters:
- `cap`: capture handle returned by `capture_start()`.
- `out_ch`: `std/thread.e` channel receiving `{rms, db, peak, vu}` sequences.
- `block_frames`: frames per analysis block (default `512`).
- `channels`: channel count matching `capture_start()` (default `1`).
- `interval_sec`: polling sleep interval between reads (default `0.03` s).

Returns:
A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`, or `0` on failure.

#### `capture_start_pcm_worker`

```euphoria
public function capture_start_pcm_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.01)
```

**Threaded (`std/thread.e`)** — Start a background OS worker thread that reads
float PCM blocks from `cap` and publishes them to `out_ch` using non-blocking
`chan_try_send()`.

Parameters:
- `cap`: capture handle returned by `capture_start()`.
- `out_ch`: `std/thread.e` channel receiving flat float PCM sequences.
- `block_frames`: frames per published block (default `512`).
- `channels`: channel count matching `capture_start()` (default `1`).
- `interval_sec`: polling sleep interval between reads (default `0.01` s).

Returns:
A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`, or `0` on failure.

#### `capture_stop_worker`

```euphoria
public procedure capture_stop_worker(object worker)
```

**Threaded (`std/thread.e`)** — Signal a capture worker thread to stop, join it,
and destroy its stop flag.

Parameters:
- `worker`: `{tid, stop_sv}` handle returned by `capture_start_vu_worker()` or
  `capture_start_pcm_worker()`.

## `sound.e`

**Layer 2 — Complete Playback API** (re-exported by `ext/audio/audio.e`).

Provides full control over `ma_sound` handles loaded from disk files, in-memory
encoded buffers (ideal for audio fetched via `EULibCurl`), or raw interleaved
PCM (`f32` / `s16`), including seek, pitch, pan, looping, fades, cursor, and length.

### Routines

#### `sound_load`

```euphoria
public function sound_load(sequence path)
```

Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.
Requires the engine to be initialized (`audio_init()` or `audio_load()`).

Parameters:
- `path`: filesystem path to the audio file.

Returns:
Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).

#### `sound_load_memory`

```euphoria
public function sound_load_memory(sequence data)
```

Load an encoded audio file (WAV, MP3, FLAC, or OGG Vorbis) from an in-memory byte sequence.
The native library copies the buffer internally, so `data` does not need to remain alive.

Parameters:
- `data`: raw encoded bytes (sequence of integers `0..255`).

Returns:
Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).

#### `sound_load_pcm_f32`

```euphoria
public function sound_load_pcm_f32(sequence samples, integer channels, integer sample_rate = 0)
```

Load raw interleaved 32-bit float PCM samples into a controllable sound handle.
Samples are copied internally.

Parameters:
- `samples`: flat interleaved float samples in `[-1.0, 1.0]`.
- `channels`: channel count (e.g. `1` mono, `2` stereo).
- `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).

Returns:
Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).

#### `sound_load_pcm_s16`

```euphoria
public function sound_load_pcm_s16(sequence samples, integer channels, integer sample_rate = 0)
```

Load raw interleaved signed 16-bit PCM samples into a controllable sound handle.
Samples are clamped to `[-32768, 32767]` and copied internally.

Parameters:
- `samples`: flat interleaved integers in `[-32768, 32767]`.
- `channels`: channel count (e.g. `1` mono, `2` stereo).
- `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).

Returns:
Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).

#### `sound_start`

```euphoria
public function sound_start(atom snd)
```

Start or resume playback of sound handle `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_stop`

```euphoria
public function sound_stop(atom snd)
```

Stop playback of `snd` and rewind its cursor back to `0.0` seconds.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_pause`

```euphoria
public function sound_pause(atom snd)
```

Pause playback of `snd` while preserving its current cursor position.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_seek`

```euphoria
public function sound_seek(atom snd, atom seconds)
```

Seek `snd` to the given timestamp in seconds.
Negative timestamps are clamped to `0.0`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `seconds`: target position in seconds (`>= 0.0`).

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_is_playing`

```euphoria
public function sound_is_playing(atom snd)
```

Query whether sound handle `snd` is currently playing.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`1` if playing, `0` otherwise (including invalid/stale handles).

#### `sound_at_end`

```euphoria
public function sound_at_end(atom snd)
```

Query whether sound handle `snd` has reached the end of its audio data.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`1` if at end, `0` otherwise (including invalid/stale handles).

#### `sound_set_volume`

```euphoria
public function sound_set_volume(atom snd, atom volume)
```

Set the linear volume multiplier of `snd`. Values below `0.0` are clamped to `0.0`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `volume`: linear gain (`0.0` = silence, `1.0` = unity).

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_get_volume`

```euphoria
public function sound_get_volume(atom snd)
```

Get the current linear volume multiplier of `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
Linear gain value (`0.0` for invalid/stale handles).

#### `sound_set_pitch`

```euphoria
public function sound_set_pitch(atom snd, atom pitch)
```

Set the pitch/speed multiplier of `snd`. Must be strictly positive (`> 0.0`).

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `pitch`: pitch multiplier (`1.0` = normal, `> 1.0` = higher/faster, `< 1.0` = lower/slower).

Returns:
`EUAUDIO_OK` (`0`) on success, or `EUAUDIO_ERR_INVALID_ARG` (`-2`) if `pitch <= 0.0`.

#### `sound_get_pitch`

```euphoria
public function sound_get_pitch(atom snd)
```

Get the current pitch/speed multiplier of `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
Pitch multiplier (`0.0` for invalid/stale handles).

#### `sound_set_pan`

```euphoria
public function sound_set_pan(atom snd, atom pan)
```

Set the stereo pan position of `snd`. Values are clamped to `[-1.0, 1.0]`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `pan`: `-1.0` = full left, `0.0` = center, `1.0` = full right.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_get_pan`

```euphoria
public function sound_get_pan(atom snd)
```

Get the current stereo pan position of `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
Pan value in `[-1.0, 1.0]` (`0.0` for invalid/stale handles).

#### `sound_set_looping`

```euphoria
public function sound_set_looping(atom snd, integer looping)
```

Enable or disable continuous looping on `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `looping`: non-zero (`1`) to loop continuously, `0` to play once.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_is_looping`

```euphoria
public function sound_is_looping(atom snd)
```

Query whether continuous looping is enabled on `snd`.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
`1` if looping is enabled, `0` otherwise.

#### `sound_fade`

```euphoria
public function sound_fade(atom snd, atom vol_beg, atom vol_end, atom duration_ms)
```

Smoothly ramp the volume of `snd` over `duration_ms` milliseconds.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
- `vol_beg`: starting linear gain, or `-1.0` to begin from the current volume.
- `vol_end`: target linear gain (`0.0` = silence, `1.0` = unity).
- `duration_ms`: fade duration in milliseconds.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_length`

```euphoria
public function sound_length(atom snd)
```

Return the total duration of `snd` in seconds.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
Duration in seconds (`0.0` if unknown, streaming, or invalid handle).

#### `sound_cursor`

```euphoria
public function sound_cursor(atom snd)
```

Return the current playback cursor position of `snd` in seconds.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

Returns:
Current cursor in seconds (`0.0` for invalid/stale handles).

#### `sound_free`

```euphoria
public procedure sound_free(atom snd)
```

Destroy a sound handle and release its native resources. Safe to call twice
or with a stale/zero handle.

Parameters:
- `snd`: sound handle returned by `sound_load*()` or `audio_load()`.

## `stream.e`

**Layer 2 (Complete) + Threaded (`std/thread.e`) — Real-Time PCM Streaming**
(re-exported by `ext/audio/audio.e`).

Backed by a lock-free SPSC `ma_pcm_rb` ring buffer (`[RISK-050]`). The audio
callback drains the buffer without locks or allocations (emitting silence on
underrun), while `stream_write_f32()` protects the producer side with an internal
mutex outside the audio thread.

For cleanest real-time synthesis, use `stream_start_worker()` to dedicate a single
producer OS thread fed by a `std/thread.e` channel.

### Routines

#### `stream_create`

```euphoria
public function stream_create(integer sample_rate = 0, integer channels = 0, integer buffer_frames = 0)
```

Create a streaming 32-bit float PCM output backed by a lock-free SPSC ring buffer.
The stream starts playing immediately (emitting silence until samples are written).

Parameters:
- `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
- `channels`: channel count (`0` matches the active engine channel count).
- `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).

Returns:
Non-zero stream handle on success, or `0` on failure (check `audio_last_error()`).

#### `stream_write_f32`

```euphoria
public function stream_write_f32(atom st, sequence samples, integer channels = 0)
```

Write interleaved 32-bit float PCM samples into the stream ring buffer.
Multiple OS threads may call this concurrently because the producer side is
mutex-protected outside the real-time audio callback (`[RISK-050]`).

Parameters:
- `st`: stream handle returned by `stream_create()`.
- `samples`: flat sequence of interleaved float samples in `[-1.0, 1.0]`.
- `channels`: channel count (`0` matches the active engine channel count).

Returns:
Number of PCM frames actually written (`>= 0`), or a negative error code.

#### `stream_available_write`

```euphoria
public function stream_available_write(atom st)
```

Query the number of PCM frames currently writable into `st` without blocking.

Parameters:
- `st`: stream handle returned by `stream_create()`.

Returns:
Available write space in PCM frames (`>= 0`), or a negative error code on invalid handle.

#### `stream_set_volume`

```euphoria
public function stream_set_volume(atom st, atom volume)
```

Set the linear volume multiplier of stream `st`. Values below `0.0` are clamped to `0.0`.

Parameters:
- `st`: stream handle returned by `stream_create()`.
- `volume`: linear gain (`0.0` = silence, `1.0` = unity).

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `stream_get_volume`

```euphoria
public function stream_get_volume(atom st)
```

Get the current linear volume multiplier of stream `st`.

Parameters:
- `st`: stream handle returned by `stream_create()`.

Returns:
Linear gain value (`0.0` for invalid/stale handles).

#### `stream_close`

```euphoria
public procedure stream_close(atom st)
```

Stop and destroy a stream handle, releasing its ring buffer and native resources.
Always stop any associated `stream_start_worker()` thread before calling this.
Safe to call twice or with a stale/zero handle.

Parameters:
- `st`: stream handle returned by `stream_create()`.

#### `stream_start_worker`

```euphoria
public function stream_start_worker(atom st, atom ch, integer channels = 0, atom poll_sec = 0.005)
```

**Threaded (`std/thread.e`)** — Start a dedicated single-producer OS worker thread
that reads float PCM chunks from channel `ch` and feeds them into stream `st` with
automatic backpressure when the ring buffer is full.

Parameters:
- `st`: stream handle created with `stream_create()`.
- `ch`: `std/thread.e` channel carrying flat interleaved float PCM sequences.
- `channels`: channel count (`0` matches the active engine channel count).
- `poll_sec`: sleep interval when the stream ring buffer is full (default `0.005` s).

Returns:
A worker handle `{tid, stop_sv}` to pass to `stream_stop_worker()`, or `0` on failure.

#### `stream_stop_worker`

```euphoria
public procedure stream_stop_worker(object worker)
```

**Threaded (`std/thread.e`)** — Signal a worker created by `stream_start_worker()`
to stop, join its OS thread, and destroy its stop flag. Close the input channel
first if the worker may be blocked in `chan_recv()`.

Parameters:
- `worker`: `{tid, stop_sv}` handle returned by `stream_start_worker()`.

## `loader.e`

**Internal / Low-Level FFI Layer** — Shared-library loader and raw C ABI bindings
for `eu-audio`.

Application code should normally `include ext/audio/audio.e` instead of calling
symbols in this module directly.

Search order (never calls `SetDllDirectoryW`):
1. `<eu_root>/lib/<name>` (zero-config Bundle layout, relative to executable)
2. `$EUDIR/lib/<name>` (when `EUDIR` is set)
3. `./lib/<name>` (local repository / development checkout)
4. `<name>` (OS standard library search path)

### Variables

| Name | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `euaudio_dll` | `atom` | `0` | Cached native library handle (`libeuaudio.so` / `euaudio.dll`), populated lazily by `get_euaudio_dll()`. |

### Constants

| Name | Value | Description |
| :--- | :--- | :--- |
| `EU_C_SIZE_T` | `C_POINTER / C_UINT` | (64-bit) Exact 64-bit unsigned `size_t` (`std/dll.e`'s `C_SIZE_T` is 32-bit on Windows x64). (32-bit) Exact 32-bit unsigned `size_t`. |
| `EU_C_UINT64` | `C_POINTER / C_LONGLONG` | (64-bit) Exact 64-bit unsigned integer (avoids missing `C_ULONGLONG` on older 4.2 installs). (32-bit) 64-bit integer type on 32-bit platforms. |
| `EU_C_HANDLE` | `C_POINTER / C_UINT` | (64-bit) Exact pointer-width opaque handle (`uintptr_t`). (32-bit) Exact pointer-width opaque handle (`uintptr_t`). |
| `EUAUDIO_OK` | `0` | (`0`) Operation completed successfully. |
| `EUAUDIO_ERR_GENERIC` | `-1` | (`-1`) Generic / unspecified failure. |
| `EUAUDIO_ERR_INVALID_ARG` | `-2` | (`-2`) Invalid argument, out-of-range value, or stale handle. |
| `EUAUDIO_ERR_NOT_INIT` | `-3` | (`-3`) Global audio engine has not been initialized yet. |
| `EUAUDIO_ERR_NO_MEMORY` | `-4` | (`-4`) Memory allocation failure. |
| `EUAUDIO_ERR_IO` | `-5` | (`-5`) File I/O or audio decoding failure. |
| `EUAUDIO_ERR_BACKEND` | `-6` | (`-6`) Audio backend or device initialization/operation failure. |
| `EUAUDIO_FLAG_NULL_BACKEND` | `1` | (`1`) Bitflag selecting the headless `MA_BACKEND_NULL` backend (for CI, ASan, and TSan). |
| `EA_VERSION` | — | C routine ID for `euaudio_version()`. |
| `EA_MINIAUDIO_VERSION` | — | C routine ID for `euaudio_miniaudio_version()`. |
| `EA_HAS_VORBIS` | — | C routine ID for `euaudio_has_vorbis()`. |
| `EA_LAST_ERROR` | — | C routine ID for `euaudio_last_error()`. |
| `EA_INIT` | — | C routine ID for `euaudio_init()`. |
| `EA_IS_INITIALIZED` | — | C routine ID for `euaudio_is_initialized()`. |
| `EA_SAMPLE_RATE` | — | C routine ID for `euaudio_sample_rate()`. |
| `EA_CHANNELS` | — | C routine ID for `euaudio_channels()`. |
| `EA_SHUTDOWN` | — | C routine ID for `euaudio_shutdown()`. |
| `EA_SET_MASTER_VOLUME` | — | C routine ID for `euaudio_set_master_volume()`. |
| `EA_GET_MASTER_VOLUME` | — | C routine ID for `euaudio_get_master_volume()`. |
| `EA_PLAYBACK_DEVICE_COUNT` | — | C routine ID for `euaudio_playback_device_count()`. |
| `EA_PLAYBACK_DEVICE_NAME` | — | C routine ID for `euaudio_playback_device_name()`. |
| `EA_CAPTURE_DEVICE_COUNT` | — | C routine ID for `euaudio_capture_device_count()`. |
| `EA_CAPTURE_DEVICE_NAME` | — | C routine ID for `euaudio_capture_device_name()`. |
| `EA_PLAY_ONESHOT` | — | C routine ID for `euaudio_play_oneshot()`. |
| `EA_SOUND_LOAD` | — | C routine ID for `euaudio_sound_load()`. |
| `EA_SOUND_LOAD_MEMORY` | — | C routine ID for `euaudio_sound_load_memory()`. |
| `EA_SOUND_LOAD_PCM_F32` | — | C routine ID for `euaudio_sound_load_pcm_f32()`. |
| `EA_SOUND_LOAD_PCM_S16` | — | C routine ID for `euaudio_sound_load_pcm_s16()`. |
| `EA_SOUND_START` | — | C routine ID for `euaudio_sound_start()`. |
| `EA_SOUND_STOP` | — | C routine ID for `euaudio_sound_stop()`. |
| `EA_SOUND_PAUSE` | — | C routine ID for `euaudio_sound_pause()`. |
| `EA_SOUND_SEEK_SECONDS` | — | C routine ID for `euaudio_sound_seek_seconds()`. |
| `EA_SOUND_IS_PLAYING` | — | C routine ID for `euaudio_sound_is_playing()`. |
| `EA_SOUND_AT_END` | — | C routine ID for `euaudio_sound_at_end()`. |
| `EA_SOUND_SET_VOLUME` | — | C routine ID for `euaudio_sound_set_volume()`. |
| `EA_SOUND_GET_VOLUME` | — | C routine ID for `euaudio_sound_get_volume()`. |
| `EA_SOUND_SET_PITCH` | — | C routine ID for `euaudio_sound_set_pitch()`. |
| `EA_SOUND_GET_PITCH` | — | C routine ID for `euaudio_sound_get_pitch()`. |
| `EA_SOUND_SET_PAN` | — | C routine ID for `euaudio_sound_set_pan()`. |
| `EA_SOUND_GET_PAN` | — | C routine ID for `euaudio_sound_get_pan()`. |
| `EA_SOUND_SET_LOOPING` | — | C routine ID for `euaudio_sound_set_looping()`. |
| `EA_SOUND_IS_LOOPING` | — | C routine ID for `euaudio_sound_is_looping()`. |
| `EA_SOUND_FADE` | — | C routine ID for `euaudio_sound_fade()`. |
| `EA_SOUND_GET_LEN_SECONDS` | — | C routine ID for `euaudio_sound_get_length_seconds()`. |
| `EA_SOUND_GET_CUR_SECONDS` | — | C routine ID for `euaudio_sound_get_cursor_seconds()`. |
| `EA_SOUND_DESTROY` | — | C routine ID for `euaudio_sound_destroy()`. |
| `EA_STREAM_CREATE` | — | C routine ID for `euaudio_stream_create()`. |
| `EA_STREAM_WRITE_F32` | — | C routine ID for `euaudio_stream_write_f32()`. |
| `EA_STREAM_AVAILABLE_WRITE` | — | C routine ID for `euaudio_stream_available_write()`. |
| `EA_STREAM_SET_VOLUME` | — | C routine ID for `euaudio_stream_set_volume()`. |
| `EA_STREAM_GET_VOLUME` | — | C routine ID for `euaudio_stream_get_volume()`. |
| `EA_STREAM_DESTROY` | — | C routine ID for `euaudio_stream_destroy()`. |
| `EA_CAPTURE_START` | — | C routine ID for `euaudio_capture_start()`. |
| `EA_CAPTURE_READ_F32` | — | C routine ID for `euaudio_capture_read_f32()`. |
| `EA_CAPTURE_AVAILABLE_READ` | — | C routine ID for `euaudio_capture_available_read()`. |
| `EA_CAPTURE_STOP` | — | C routine ID for `euaudio_capture_stop()`. |

### Routines

#### `load_ext_library`

```euphoria
public function load_ext_library(sequence candidates, sequence display_name)
```

Locate and open a shared library using the canonical zero-config Bundle search order
(`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, then OS loader fallback).
Never calls `SetDllDirectoryW`.

Parameters:
- `candidates`: sequence of library filenames to try (e.g. `{"libeuaudio.so", "libeuaudio.so.0"}`).
- `display_name`: human-readable package label (reserved for diagnostics).

Returns:
Non-zero `open_dll()` handle on success, or `0` if no candidate could be loaded.

#### `c_sym`

```euphoria
public function c_sym(sequence name)
```

Apply the `'+'` `cdecl` prefix automatically on Windows 32-bit builds.

Parameters:
- `name`: exported C symbol name.

Returns:
`"+" & name` on Windows 32-bit (`cdecl` convention), or `name` unchanged on all other targets.

#### `get_euaudio_dll`

```euphoria
public function get_euaudio_dll()
```

Lazily load and return the native `eu-audio` shared library handle, caching it
in `euaudio_dll`. Aborts with a clear diagnostic message on stderr if the library
cannot be found.

Returns:
Non-zero `open_dll()` handle for `libeuaudio.so` or `euaudio.dll`.

#### `ea_bind_func`

```euphoria
public function ea_bind_func(sequence name, sequence args, atom ret)
```

Bind a C function exported by `euaudio` using portable `cdecl` naming (`c_sym()`).
Aborts with a diagnostic message if the symbol is missing.

Parameters:
- `name`: exported C function name.
- `args`: sequence of `std/dll.e` argument type constants.
- `ret`: `std/dll.e` return type constant.

Returns:
Valid Euphoria C routine ID (`>= 0`).

#### `ea_bind_proc`

```euphoria
public function ea_bind_proc(sequence name, sequence args)
```

Bind a C procedure (void return) exported by `euaudio` using portable `cdecl` naming.
Aborts with a diagnostic message if the symbol is missing.

Parameters:
- `name`: exported C function name.
- `args`: sequence of `std/dll.e` argument type constants.

Returns:
Valid Euphoria C routine ID (`>= 0`).

#### `ea_c_str`

```euphoria
public function ea_c_str(atom ptr)
```

Safely read a NUL-terminated C string from memory address `ptr`.

Parameters:
- `ptr`: C `const char*` address (`0` treated as empty string).

Returns:
Euphoria string sequence, or `""` when `ptr = 0`.

#### `ea_alloc_f32`

```euphoria
public function ea_alloc_f32(sequence samples)
```

Marshal a sequence of numbers into a newly allocated C `float*` buffer (IEEE-754 32-bit).
Caller is responsible for calling `free()` on the returned pointer when non-zero.

Parameters:
- `samples`: sequence of floating-point sample values.

Returns:
Allocated memory address (`length(samples) * 4` bytes), or `0` if `samples` is empty.

#### `ea_peek_f32`

```euphoria
public function ea_peek_f32(atom ptr, integer count)
```

Read `count` IEEE-754 32-bit `float` values from memory address `ptr` into a
Euphoria sequence.

Parameters:
- `ptr`: source C `float*` address.
- `count`: number of float elements to read.

Returns:
Sequence of `count` atoms, or `{}` when `ptr = 0` or `count <= 0`.

#### `ea_alloc_s16`

```euphoria
public function ea_alloc_s16(sequence samples)
```

Marshal a sequence of numbers into a newly allocated C `int16_t*` buffer, clamping
each element to `[-32768, 32767]`. Caller must call `free()` when non-zero.

Parameters:
- `samples`: sequence of sample values (floored to integers and clamped to 16-bit signed).

Returns:
Allocated memory address (`length(samples) * 2` bytes), or `0` if `samples` is empty.
