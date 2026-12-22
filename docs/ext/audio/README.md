# eu-audio

Lightweight, self-contained, thread-safe audio extension for **Threaded Euphoria**, built on **miniaudio 0.11.26** (MIT-0 / Public Domain) and **stb_vorbis v1.25** (MIT / Public Domain) with zero external build or runtime dependencies.

## API Layers

Include `ext/audio/audio.e` once to access all public layers:

| Layer | Module(s) | Purpose | Key Entry Points |
| :--- | :--- | :--- | :--- |
| **1 — Simple** | [`audio.e`](./API.md#audioe) | Quick playback with automatic engine init (`48 kHz`, stereo), lifecycle, and device listing | `audio_play`, `audio_load`, `audio_start`, `audio_volume`, `audio_pause`, `audio_stop`, `audio_free`, `audio_init`, `audio_shutdown`, `audio_playback_devices`, `audio_capture_devices` |
| **2 — Complete** | [`sound.e`](./API.md#sounde), [`stream.e`](./API.md#streame), [`capture.e`](./API.md#capturee) | Full control: memory/raw PCM buffers, seek/pitch/pan/loop/fade, SPSC output & capture ring buffers, and DSP/VU helpers | `sound_load_memory`, `sound_load_pcm_f32/s16`, `sound_seek`, `sound_fade`, `sound_set_pitch/pan/looping`, `stream_create/write_f32`, `capture_start/read_f32`, `audio_rms`, `audio_peak`, `audio_db`, `audio_vu_level` |
| **Threaded (`std/thread.e`)** | [`stream.e`](./API.md#streame), [`capture.e`](./API.md#capturee) | Channel-driven background OS workers for real-time synthesis, VU metering, and UI integration (`eu-lvgl`) | `stream_start_worker`, `stream_stop_worker`, `capture_start_vu_worker`, `capture_start_pcm_worker`, `capture_stop_worker` |
| **Internal (FFI)** | [`loader.e`](./API.md#loadere) | Shared-library discovery (no `SetDllDirectoryW`), cross-arch types (`EU_C_*`), `euaudio_dll` cache, and raw `EA_*` C bindings | Not normally called directly by applications |

## Highlights

- **Single self-contained binary** in `lib/` (`libeuaudio.so` on Linux using runtime `dlopen` for PulseAudio/ALSA/JACK; `euaudio.dll` on Windows with `-static-libgcc` and native Win32 TLS — zero `libgcc`/`libwinpthread` DLLs).
- **Formats out of the box:** WAV, MP3, FLAC, OGG Vorbis (via `miniaudio`'s official `stb_vorbis` vtable), and raw PCM (`f32` / `s16`) from disk or memory buffers.
- **Real-time safe & thread-safe:** lock-free SPSC `ma_pcm_rb` ring buffers with mutex-protected non-audio sides (`[RISK-050]`), `std/thread.e` channel workers, and headless `AUDIO_FLAG_NULL_BACKEND` for CI and sanitizers.

## Quick Start

### Layer 1 — Simple

```euphoria
include ext/audio/audio.e

-- Auto-initializes engine with defaults (48 kHz, stereo)
audio_play("sfx/click.wav")

atom snd = audio_load("sfx/chime.ogg")
audio_volume(snd, 0.75)
audio_start(snd)
```

### Layer 2 — Complete Control

```euphoria
include ext/audio/audio.e

audio_init(48000, 2, 0)
atom snd = sound_load("music/theme.ogg")
sound_set_looping(snd, 1)
sound_set_pan(snd, -0.25)
sound_fade(snd, 0.0, 0.8, 500)
sound_start(snd)
```

### Threaded — Channel Streaming (`std/thread.e`)

```euphoria
include std/thread.e
include ext/audio/audio.e

audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND)
atom st = stream_create(48000, 2, 4096)
atom ch = chan_create(16)
object worker = stream_start_worker(st, ch, 2)

chan_send(ch, repeat(0.0, 512 * 2))

chan_close(ch)
stream_stop_worker(worker)
chan_destroy(ch)
stream_close(st)
audio_shutdown()
```

## Documentation

- [API Reference](./API.md) — Full reference for all modules, constants, variables, and routines
- [Threading & Concurrency Guide](./THREADING.md) — Real-time callbacks, SPSC ring buffers, and `std/thread.e` patterns
- [Demos](../../../demo/ext/audio/README.md) — Progressive runnable examples (all support `--null` headless mode)
