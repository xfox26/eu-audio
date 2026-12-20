# eu-audio — API Reference

> Auto-generated from `--**` docstrings in `include/ext/audio/` by `gen_ext_docs.py`.

## Modules

- [`audio.e`](#audio) — 20 routines, 8 constants
- [`capture.e`](#capture) — 11 routines, 0 constants
- [`loader.e`](#loader) — 9 routines, 62 constants
- [`sound.e`](#sound) — 22 routines, 0 constants
- [`stream.e`](#stream) — 8 routines, 0 constants

## `audio.e`

### Constants

| Name | Description |
| :--- | :--- |
| `AUDIO_OK` | Operation completed successfully (`0`). |
| `AUDIO_ERR_GENERIC` | Generic / unspecified failure. |
| `AUDIO_ERR_INVALID_ARG` | Invalid argument or stale handle. |
| `AUDIO_ERR_NOT_INIT` | Global audio engine is not initialized. |
| `AUDIO_ERR_NO_MEMORY` | Memory allocation failure. |
| `AUDIO_ERR_IO` | File I/O or audio decoding failure. |
| `AUDIO_ERR_BACKEND` | Audio backend or device failure. |
| `AUDIO_FLAG_NULL_BACKEND` | Use headless `MA_BACKEND_NULL` backend (CI, ASan, and TSan). |

### Routines

#### `audio_version`

```euphoria
public function audio_version()
```

Return the `eu-audio` version string (e.g. `"0.1.0"`).

#### `audio_miniaudio_version`

```euphoria
public function audio_miniaudio_version()
```

Return the bundled `miniaudio` version string (e.g. `"0.11.26"`).

#### `audio_has_vorbis`

```euphoria
public function audio_has_vorbis()
```

Return `1` if Ogg Vorbis decoding (`stb_vorbis`) is compiled in, `0` otherwise.

#### `audio_last_error`

```euphoria
public function audio_last_error()
```

Return the last error message recorded on the calling OS thread (`""` if none).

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
`AUDIO_OK` (`0`) on success, or a negative error code.

#### `audio_is_initialized`

```euphoria
public function audio_is_initialized()
```

Return `1` if the global audio engine is currently initialized, `0` otherwise.

#### `audio_shutdown`

```euphoria
public procedure audio_shutdown()
```

Shut down the global audio engine and release all open sounds, streams, and captures.

#### `audio_sample_rate`

```euphoria
public function audio_sample_rate()
```

Return the active engine sample rate in Hz (`0` if not initialized).

#### `audio_channels`

```euphoria
public function audio_channels()
```

Return the active engine channel count (`0` if not initialized).

#### `audio_set_master_volume`

```euphoria
public function audio_set_master_volume(atom volume)
```

Set the master output volume (`0.0` = silence, `1.0` = unity).

#### `audio_master_volume`

```euphoria
public function audio_master_volume()
```

Get the current master output volume.

#### `audio_playback_devices`

```euphoria
public function audio_playback_devices()
```

Return a sequence of available playback device names.
Ensures the engine is initialized if not already started.

#### `audio_capture_devices`

```euphoria
public function audio_capture_devices()
```

Return a sequence of available capture device names.
Ensures the engine is initialized if not already started.

#### `audio_play`

```euphoria
public function audio_play(sequence path)
```

Play an audio file (WAV, MP3, FLAC, or OGG Vorbis) fire-and-forget.
Automatically initializes the engine with default settings on first call.

Returns:
`AUDIO_OK` (`0`) on success, or a negative error code.

#### `audio_load`

```euphoria
public function audio_load(sequence path)
```

Load an audio file into a controllable sound handle.
Automatically initializes the engine with default settings on first call.

Returns:
Non-zero sound handle on success, or `0` on failure.

#### `audio_start`

```euphoria
public function audio_start(atom snd)
```

Start or resume playback of sound handle `snd`.

#### `audio_volume`

```euphoria
public function audio_volume(atom snd, atom volume)
```

Set the linear volume of sound handle `snd` (`0.0` = silence, `1.0` = unity).

#### `audio_stop`

```euphoria
public function audio_stop(atom snd)
```

Stop playback of sound handle `snd` and rewind to the beginning.

#### `audio_pause`

```euphoria
public function audio_pause(atom snd)
```

Pause playback of sound handle `snd` while keeping its current cursor.

#### `audio_free`

```euphoria
public procedure audio_free(atom snd)
```

Release sound handle `snd`. Safe to call twice.

## `capture.e`

### Routines

#### `capture_start`

```euphoria
public function capture_start(integer sample_rate = 0, integer channels = 1, integer buffer_frames = 0, integer device_index = -1)
```

Open and start an audio capture device backed by a lock-free SPSC ring buffer.
Under `EUAUDIO_FLAG_NULL_BACKEND`, captures silent frames headlessly for CI tests.

Parameters:
- `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
- `channels`: channel count (default `1` mono).
- `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).
- `device_index`: zero-based index from `audio_capture_devices()`, or `-1` for default.

Returns:
Non-zero capture handle on success, or `0` on failure.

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

Return the number of PCM frames currently readable without blocking (`>= 0`).

#### `capture_stop`

```euphoria
public procedure capture_stop(atom cap)
```

Stop and destroy a capture handle, releasing its device and ring buffer.

#### `audio_rms`

```euphoria
public function audio_rms(sequence samples)
```

Compute the Root Mean Square (RMS) amplitude of a sequence of float PCM samples.

#### `audio_peak`

```euphoria
public function audio_peak(sequence samples)
```

Compute the peak absolute amplitude of a sequence of float PCM samples.

#### `audio_db`

```euphoria
public function audio_db(atom rms, atom floor_db = -96.0)
```

Convert a linear RMS amplitude (`>= 0.0`) to decibels relative to full scale (dBFS).
Values at or below `floor_db` are clamped to `floor_db` (default `-96.0`).

#### `audio_vu_level`

```euphoria
public function audio_vu_level(sequence samples, atom floor_db = -60.0)
```

Compute a normalized VU meter level in `[0.0, 1.0]` from float PCM samples.
Maps `floor_db .. 0.0 dBFS` linearly onto `0.0 .. 1.0`.

#### `capture_start_vu_worker`

```euphoria
public function capture_start_vu_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.03)
```

Start a background OS worker thread that reads blocks from `cap` and publishes
`{rms, db, peak, vu}` tuples to `out_ch` using non-blocking `chan_try_send()`
(ready for UI consumers such as `eu-lvgl`).

Returns:
A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`.

#### `capture_start_pcm_worker`

```euphoria
public function capture_start_pcm_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.01)
```

Start a background OS worker thread that reads float PCM blocks from `cap` and
publishes them to `out_ch` using non-blocking `chan_try_send()`.

Returns:
A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`.

#### `capture_stop_worker`

```euphoria
public procedure capture_stop_worker(object worker)
```

Signal a capture worker thread to stop, join it, and free its stop flag.

## `loader.e`

### Constants

| Name | Description |
| :--- | :--- |
| `EU_C_SIZE_T` | Exact 64-bit unsigned `size_t` (`std/dll.e`'s `C_SIZE_T` is 32-bit on Windows x64). |
| `EU_C_UINT64` | Exact 64-bit unsigned integer (avoids missing `C_ULONGLONG` on older 4.2 installs). |
| `EU_C_HANDLE` | Exact pointer-width opaque handle (`uintptr_t`). |
| `EU_C_SIZE_T` | Exact 32-bit unsigned `size_t`. |
| `EU_C_UINT64` | Exact 64-bit integer on 32-bit platforms. |
| `EU_C_HANDLE` | Exact pointer-width opaque handle (`uintptr_t`). |
| `EUAUDIO_OK` | Operation completed successfully. |
| `EUAUDIO_ERR_GENERIC` | Generic / unspecified failure. |
| `EUAUDIO_ERR_INVALID_ARG` | Invalid argument or stale handle. |
| `EUAUDIO_ERR_NOT_INIT` | Global audio engine is not initialized. |
| `EUAUDIO_ERR_NO_MEMORY` | Memory allocation failure. |
| `EUAUDIO_ERR_IO` | File I/O or audio decoding failure. |
| `EUAUDIO_ERR_BACKEND` | Audio backend / device initialization or operation failure. |
| `EUAUDIO_FLAG_NULL_BACKEND` | Use the headless `MA_BACKEND_NULL` backend (for CI, ASan, and TSan). |
| `EA_VERSION` | Metadata & diagnostics |
| `EA_MINIAUDIO_VERSION` | — |
| `EA_HAS_VORBIS` | — |
| `EA_LAST_ERROR` | — |
| `EA_INIT` | Engine lifecycle & devices |
| `EA_IS_INITIALIZED` | — |
| `EA_SAMPLE_RATE` | — |
| `EA_CHANNELS` | — |
| `EA_SHUTDOWN` | — |
| `EA_SET_MASTER_VOLUME` | — |
| `EA_GET_MASTER_VOLUME` | — |
| `EA_PLAYBACK_DEVICE_COUNT` | — |
| `EA_PLAYBACK_DEVICE_NAME` | — |
| `EA_CAPTURE_DEVICE_COUNT` | — |
| `EA_CAPTURE_DEVICE_NAME` | — |
| `EA_PLAY_ONESHOT` | High-level sounds |
| `EA_SOUND_LOAD` | — |
| `EA_SOUND_LOAD_MEMORY` | — |
| `EA_SOUND_LOAD_PCM_F32` | — |
| `EA_SOUND_LOAD_PCM_S16` | — |
| `EA_SOUND_START` | — |
| `EA_SOUND_STOP` | — |
| `EA_SOUND_PAUSE` | — |
| `EA_SOUND_SEEK_SECONDS` | — |
| `EA_SOUND_IS_PLAYING` | — |
| `EA_SOUND_AT_END` | — |
| `EA_SOUND_SET_VOLUME` | — |
| `EA_SOUND_GET_VOLUME` | — |
| `EA_SOUND_SET_PITCH` | — |
| `EA_SOUND_GET_PITCH` | — |
| `EA_SOUND_SET_PAN` | — |
| `EA_SOUND_GET_PAN` | — |
| `EA_SOUND_SET_LOOPING` | — |
| `EA_SOUND_IS_LOOPING` | — |
| `EA_SOUND_FADE` | — |
| `EA_SOUND_GET_LEN_SECONDS` | — |
| `EA_SOUND_GET_CUR_SECONDS` | — |
| `EA_SOUND_DESTROY` | — |
| `EA_STREAM_CREATE` | SPSC streaming |
| `EA_STREAM_WRITE_F32` | — |
| `EA_STREAM_AVAILABLE_WRITE` | — |
| `EA_STREAM_SET_VOLUME` | — |
| `EA_STREAM_GET_VOLUME` | — |
| `EA_STREAM_DESTROY` | — |
| `EA_CAPTURE_START` | SPSC capture |
| `EA_CAPTURE_READ_F32` | — |
| `EA_CAPTURE_AVAILABLE_READ` | — |
| `EA_CAPTURE_STOP` | — |

### Routines

#### `load_ext_library`

```euphoria
public function load_ext_library(sequence candidates, sequence display_name)
```

Locate and open a shared library using the canonical zero-config Bundle search order
(`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, then OS loader fallback).
Never calls `SetDllDirectoryW`.

#### `c_sym`

```euphoria
public function c_sym(sequence name)
```

Apply the `'+'` `cdecl` prefix automatically on Windows 32-bit builds.

#### `get_euaudio_dll`

```euphoria
public function get_euaudio_dll()
```

Lazily load and return the native `eu-audio` shared library handle.
Aborts with a clear diagnostic message if the library cannot be found.

#### `ea_bind_func`

```euphoria
public function ea_bind_func(sequence name, sequence args, atom ret)
```

_No docstring provided._

#### `ea_bind_proc`

```euphoria
public function ea_bind_proc(sequence name, sequence args)
```

_No docstring provided._

#### `ea_c_str`

```euphoria
public function ea_c_str(atom ptr)
```

_No docstring provided._

#### `ea_alloc_f32`

```euphoria
public function ea_alloc_f32(sequence samples)
```

_No docstring provided._

#### `ea_peek_f32`

```euphoria
public function ea_peek_f32(atom ptr, integer count)
```

_No docstring provided._

#### `ea_alloc_s16`

```euphoria
public function ea_alloc_s16(sequence samples)
```

_No docstring provided._

## `sound.e`

### Routines

#### `sound_load`

```euphoria
public function sound_load(sequence path)
```

Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.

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
Non-zero sound handle on success, or `0` on failure.

#### `sound_load_pcm_f32`

```euphoria
public function sound_load_pcm_f32(sequence samples, integer channels, integer sample_rate = 0)
```

Load raw interleaved 32-bit float PCM samples into a controllable sound handle.

Parameters:
- `samples`: flat interleaved float samples in `[-1.0, 1.0]`.
- `channels`: channel count (e.g. `1` mono, `2` stereo).
- `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).

Returns:
Non-zero sound handle on success, or `0` on failure.

#### `sound_load_pcm_s16`

```euphoria
public function sound_load_pcm_s16(sequence samples, integer channels, integer sample_rate = 0)
```

Load raw interleaved signed 16-bit PCM samples into a controllable sound handle.

Parameters:
- `samples`: flat interleaved integers in `[-32768, 32767]`.
- `channels`: channel count (e.g. `1` mono, `2` stereo).
- `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).

Returns:
Non-zero sound handle on success, or `0` on failure.

#### `sound_start`

```euphoria
public function sound_start(atom snd)
```

Start or resume playback of sound handle `snd`.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_stop`

```euphoria
public function sound_stop(atom snd)
```

Stop playback of `snd` and rewind its cursor back to the beginning.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_pause`

```euphoria
public function sound_pause(atom snd)
```

Pause playback of `snd` while preserving its current cursor position.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_seek`

```euphoria
public function sound_seek(atom snd, atom seconds)
```

Seek `snd` to the given timestamp in seconds.

Returns:
`EUAUDIO_OK` (`0`) on success, or a negative error code.

#### `sound_is_playing`

```euphoria
public function sound_is_playing(atom snd)
```

Return `1` if `snd` is currently playing, `0` otherwise.

#### `sound_at_end`

```euphoria
public function sound_at_end(atom snd)
```

Return `1` if `snd` has reached the end of its audio data, `0` otherwise.

#### `sound_set_volume`

```euphoria
public function sound_set_volume(atom snd, atom volume)
```

Set the linear volume multiplier of `snd` (`0.0` = silence, `1.0` = unity).

#### `sound_get_volume`

```euphoria
public function sound_get_volume(atom snd)
```

Get the current linear volume multiplier of `snd`.

#### `sound_set_pitch`

```euphoria
public function sound_set_pitch(atom snd, atom pitch)
```

Set the pitch multiplier of `snd` (`1.0` = normal, `> 1.0` = higher/faster).

#### `sound_get_pitch`

```euphoria
public function sound_get_pitch(atom snd)
```

Get the current pitch multiplier of `snd`.

#### `sound_set_pan`

```euphoria
public function sound_set_pan(atom snd, atom pan)
```

Set the stereo pan of `snd` (`-1.0` = left, `0.0` = center, `1.0` = right).

#### `sound_get_pan`

```euphoria
public function sound_get_pan(atom snd)
```

Get the current stereo pan of `snd`.

#### `sound_set_looping`

```euphoria
public function sound_set_looping(atom snd, integer looping)
```

Enable (`1`) or disable (`0`) continuous looping on `snd`.

#### `sound_is_looping`

```euphoria
public function sound_is_looping(atom snd)
```

Return `1` if looping is enabled on `snd`, `0` otherwise.

#### `sound_fade`

```euphoria
public function sound_fade(atom snd, atom vol_beg, atom vol_end, atom duration_ms)
```

Smoothly fade `snd` from `vol_beg` (`-1.0` to start from current volume) to `vol_end`
over `duration_ms` milliseconds.

#### `sound_length`

```euphoria
public function sound_length(atom snd)
```

Return the total length of `snd` in seconds (`0.0` if unknown or invalid).

#### `sound_cursor`

```euphoria
public function sound_cursor(atom snd)
```

Return the current playback cursor of `snd` in seconds.

#### `sound_free`

```euphoria
public procedure sound_free(atom snd)
```

Destroy a sound handle and release its native resources. Safe to call twice.

## `stream.e`

### Routines

#### `stream_create`

```euphoria
public function stream_create(integer sample_rate = 0, integer channels = 0, integer buffer_frames = 0)
```

Create a streaming 32-bit float PCM output backed by a lock-free SPSC ring buffer.

Parameters:
- `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
- `channels`: channel count (`0` matches the active engine channel count).
- `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).

Returns:
Non-zero stream handle on success, or `0` on failure.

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

Return the number of PCM frames currently writable without blocking (`>= 0`),
or a negative error code on an invalid handle.

#### `stream_set_volume`

```euphoria
public function stream_set_volume(atom st, atom volume)
```

Set the linear volume multiplier of stream `st`.

#### `stream_get_volume`

```euphoria
public function stream_get_volume(atom st)
```

Get the current linear volume multiplier of stream `st`.

#### `stream_close`

```euphoria
public procedure stream_close(atom st)
```

Stop and destroy a stream handle, releasing its ring buffer and native resources.

#### `stream_start_worker`

```euphoria
public function stream_start_worker(atom st, atom ch, integer channels = 0, atom poll_sec = 0.005)
```

Start a dedicated single-producer OS worker thread that reads float PCM chunks
from channel `ch` and feeds them into stream `st` with automatic backpressure.

Parameters:
- `st`: stream handle created with `stream_create()`.
- `ch`: `std/thread.e` channel carrying flat float PCM sequences.
- `channels`: channel count (`0` matches the active engine channel count).
- `poll_sec`: sleep interval when the stream ring buffer is full (default `0.005` s).

Returns:
A worker handle `{tid, stop_sv}` to pass to `stream_stop_worker()`.

#### `stream_stop_worker`

```euphoria
public procedure stream_stop_worker(object worker)
```

Signal a worker created by `stream_start_worker()` to stop, join its OS thread,
and destroy its stop flag. Close the input channel first if the worker may be
blocked in `chan_recv()`.
