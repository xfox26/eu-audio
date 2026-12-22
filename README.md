# eu-audio

Lightweight, self-contained, thread-safe audio extension for **[Threaded Euphoria](https://github.com/xfox26/threaded_euphoria)**, built on **[miniaudio 0.11.26](https://github.com/mackron/miniaudio)** (MIT-0 / Public Domain) and **[stb_vorbis v1.25](https://github.com/nothings/stb)** (MIT / Public Domain) with zero external build or runtime dependencies.

## API Layers

Include `ext/audio/audio.e` once to access all layers:

| Layer | Module(s) | Purpose |
| :--- | :--- | :--- |
| **1 — Simple** | [`audio.e`](docs/ext/audio/API.md#audioe) | Auto-initializing `audio_play`, `audio_load`, `audio_start`, `audio_volume`, `audio_pause`, `audio_stop`, `audio_free`, lifecycle & device listing |
| **2 — Complete** | [`sound.e`](docs/ext/audio/API.md#sounde), [`stream.e`](docs/ext/audio/API.md#streame), [`capture.e`](docs/ext/audio/API.md#capturee) | Memory / raw PCM buffers, seek/pitch/pan/loop/fade, SPSC streaming & capture ring buffers, DSP/VU helpers (`audio_rms`, `audio_peak`, `audio_db`, `audio_vu_level`) |
| **Threaded (`std/thread.e`)** | [`stream.e`](docs/ext/audio/API.md#streame), [`capture.e`](docs/ext/audio/API.md#capturee) | Channel-driven background workers: `stream_start_worker` / `stream_stop_worker`, `capture_start_vu_worker` / `capture_start_pcm_worker` / `capture_stop_worker` |
| **Internal (FFI)** | [`loader.e`](docs/ext/audio/API.md#loadere) | Zero-config shared-library loader, cross-arch `EU_C_*` types, `euaudio_dll` cache, and raw `EA_*` C routine IDs |

## Features

- **Single self-contained shared library:** `libeuaudio.so` on Linux (runtime `dlopen` for PulseAudio/ALSA/JACK — no `-dev` audio packages required) and `euaudio.dll` on Windows (`-static-libgcc` + native Win32 TLS — only `KERNEL32.dll` and `msvcrt.dll`).
- **Built-in formats:** WAV, MP3, FLAC, OGG Vorbis (via `miniaudio`'s official `stb_vorbis` `ma_decoding_backend_vtable`), and raw PCM (`f32` / `s16`), from disk or in-memory buffers.
- **Real-time & thread-safe:** lock-free, allocation-free OS audio callbacks; mutex-protected non-audio sides on `ma_pcm_rb` SPSC ring buffers; per-thread `audio_last_error()` (Win32 `TlsAlloc`/`DllMain` on Windows, `pthread_key_t` on POSIX).
- **Headless testing:** `AUDIO_FLAG_NULL_BACKEND` (`MA_BACKEND_NULL`) runs the full playback, streaming, and capture stack without audio hardware.
- **6 target platforms:** `linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`, `windows-x64`, `windows-x86`.

## Quick Start

```euphoria
include ext/audio/audio.e

-- Simple Layer 1 (auto-initializes at 48 kHz stereo)
atom snd = audio_load("sfx/chime.ogg")
audio_volume(snd, 0.75)
audio_start(snd)

-- Or fire-and-forget:
audio_play("sfx/click.wav")
```

## Building from Source

```bash
cmake -S c_src -B c_src/build -DCMAKE_BUILD_TYPE=Release
cmake --build c_src/build -j2
ctest --test-dir c_src/build --output-on-failure
```

Offline builds can pass `-DEUAUDIO_DEPS_DIR=/path/to/dir` containing `miniaudio.h` and `stb_vorbis.c`.

Sanitizer builds:

```bash
# ASan + UBSan + LSan
cmake -S c_src -B c_src/build_asan -DEUAUDIO_ENABLE_ASAN=ON
cmake --build c_src/build_asan -j2
ctest --test-dir c_src/build_asan --output-on-failure

# TSan
cmake -S c_src -B c_src/build_tsan -DEUAUDIO_ENABLE_TSAN=ON
cmake --build c_src/build_tsan -j2
setarch x86_64 -R ctest --test-dir c_src/build_tsan --output-on-failure
```

## Running Tests & Demos

From the repository root (where `eu.cfg` configures `-i include`):

```bash
eui tests/t_audio_api.e
eui tests/t_audio_threads.e

eui demo/ext/audio/01_play_audio.ex --null
eui demo/ext/audio/02_threaded_synth.ex --null
eui demo/ext/audio/03_mic_vu_meter.ex --null
eui demo/ext/audio/04_parallel_sfx_mixer.ex --null
```

## Documentation

- [Overview & Quick Start](docs/ext/audio/README.md)
- [API Reference](docs/ext/audio/API.md)
- [Threading & Concurrency Guide](docs/ext/audio/THREADING.md)
- [Demos](demo/ext/audio/README.md)
- [Changelog](CHANGELOG.md)
- [Third-Party Notices](THIRD_PARTY_NOTICES.txt)

## License

MIT — see [LICENSE](LICENSE). Bundled dependencies (`miniaudio` and `stb_vorbis`) are MIT-0 / MIT / Public Domain — see [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
