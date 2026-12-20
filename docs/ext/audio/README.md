# eu-audio

Lightweight, self-contained, thread-safe audio extension for **Threaded Euphoria**, built on **miniaudio 0.11.26** (MIT-0 / Public Domain) and **stb_vorbis v1.25** (MIT / Public Domain) with zero external build or runtime dependencies.

## Highlights

- **Single self-contained binary** in `lib/` (`libeuaudio.so` on Linux using runtime `dlopen` for PulseAudio/ALSA/JACK; `euaudio.dll` on Windows with `-static-libgcc` and native Win32 TLS — zero `libgcc`/`libwinpthread` DLLs).
- **Formats out of the box:** WAV, MP3, FLAC, OGG Vorbis (via `miniaudio`'s official `stb_vorbis` vtable), and raw PCM (`f32` / `s16`) from disk or memory buffers.
- **2-layer "Euphoria style" API:** simple auto-initializing Layer 1 (`audio_play`, `audio_load`, `audio_volume`, `audio_stop`, `audio_pause`) plus full Layer 2 (`sound.e`, `stream.e`, `capture.e` with RMS/dB/VU DSP helpers).
- **Real-time safe & thread-safe:** lock-free SPSC `ma_pcm_rb` ring buffers with mutex-protected non-audio sides (`[RISK-050]`), `std/thread.e` channel workers, and headless `AUDIO_FLAG_NULL_BACKEND` for CI and sanitizers.

## Quick Start

```euphoria
include ext/audio/audio.e

-- Layer 1: auto-initializes engine with sensible defaults (48 kHz, stereo)
atom snd = audio_load("sfx/chime.ogg")
audio_volume(snd, 0.75)
audio_start(snd)
```

For fire-and-forget playback:

```euphoria
include ext/audio/audio.e
audio_play("sfx/chime.wav")
```

## Documentation

- [API Reference](./API.md) — Simple Layer 1 + Full Layer 2 reference
- [Threading & Concurrency Guide](./THREADING.md) — Real-time callbacks, SPSC ring buffers, and `std/thread.e` patterns
- [Demos](../../../demo/ext/audio/README.md) — Progressive runnable examples (all support `--null` headless mode)
