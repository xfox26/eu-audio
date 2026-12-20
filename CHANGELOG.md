# Changelog

All notable changes to **eu-audio** are documented in this file.

## [Unreleased]

### Added
- Phase 5 CI/CD workflows (`.github/workflows/ci.yml` and `.github/workflows/release.yml`) for `linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`, `windows-x64`, and `windows-x86` packaging (`lib/`, `include/ext/audio/`, `demo/ext/audio/`, `docs/ext/audio/`, `THIRD_PARTY_NOTICES.txt`, `SHA256SUMS.txt`).
- Finalized `README.md` (in English) with build, sanitizer, test, demo, and documentation links.
- Phase 4 progressive demos in `demo/ext/audio/` (`README.md`, `01_play_audio.ex`, `02_threaded_synth.ex`, `03_mic_vu_meter.ex`, `04_parallel_sfx_mixer.ex`), all supporting `--null` headless mode.
- Phase 4 concurrent Euphoria test suite (`tests/t_audio_threads.e`) covering concurrent `audio_init()`, in-memory synthetic WAV decoding, 4-producer SPSC stream writes, concurrent sounds, and repeated shutdown/re-init.
- Unified Bundle docs: `docs/ext/audio/README.md` and `docs/ext/audio/THREADING.md` (alongside generated `docs/ext/audio/API.md`).
- Phase 3 idiomatic Euphoria wrapper (`include/ext/audio/`):
  - `loader.e`: canonical zero-config Bundle loader (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, OS fallback; no `SetDllDirectoryW`), cross-arch `EU_C_SIZE_T` / `EU_C_UINT64` / `EU_C_HANDLE` (`[EINS-011]`), Windows 32-bit `'+'` `cdecl` prefix, and bindings for all 48 C exports.
  - `audio.e`: Layer 1 simple API with transparent auto-init (`audio_play`, `audio_load`, `audio_start`, `audio_volume`, `audio_stop`, `audio_pause`, `audio_free`), engine/device helpers, and re-exports of `sound.e`, `stream.e`, and `capture.e`.
  - `sound.e`: full Layer 2 playback control (file, memory, raw PCM f32/s16, start/stop/pause/seek, volume/pitch/pan/loop/fade, length/cursor).
  - `stream.e`: Layer 2 SPSC streaming output plus `stream_start_worker()` / `stream_stop_worker()` single-producer `std/thread.e` channel helper with backpressure.
  - `capture.e`: Layer 2 SPSC capture input, DSP/VU helpers (`audio_rms`, `audio_peak`, `audio_db`, `audio_vu_level`), and `capture_start_vu_worker()` / `capture_start_pcm_worker()` helpers (ready for `eu-lvgl`).
- `tests/t_audio_api.e` verifying Layer 1, Layer 2, DSP helpers, and `std/thread.e` workers under `AUDIO_FLAG_NULL_BACKEND` in both `eui` and `euc`.
- Auto-generated `docs/ext/audio/API.md` via `gen_ext_docs.py` (70 routines, 70 constants).
- Phase 2 flat, thread-safe C shim (`c_src/euaudio.h`, `c_src/euaudio.c`) exporting 48 `EUAUDIO_API` symbols:
  - Engine lifecycle (`euaudio_init`, `euaudio_shutdown`, `euaudio_is_initialized`, `euaudio_sample_rate`, `euaudio_channels`, `euaudio_set/get_master_volume`, `EUAUDIO_FLAG_NULL_BACKEND`).
  - Flat device enumeration (`euaudio_playback_device_count/name`, `euaudio_capture_device_count/name`, `[RISK-052]`).
  - High-level sound API (`euaudio_play_oneshot`, `euaudio_sound_load`, `euaudio_sound_load_memory`, `euaudio_sound_load_pcm_f32/s16`, `start/stop/pause/seek_seconds/is_playing/at_end`, `volume/pitch/pan/looping/fade`, `get_length_seconds/get_cursor_seconds`, `destroy`) with internal buffer ownership and `stb_vorbis` vtable registered on `ma_resource_manager` / `ma_decoder`.
  - Lock-free SPSC `ma_pcm_rb` streaming output (`euaudio_stream_*`) with producer-side mutex outside the audio callback (`[RISK-050]`).
  - Lock-free SPSC `ma_pcm_rb` capture input (`euaudio_capture_*`) with consumer-side mutex outside the audio callback (`[RISK-050]`).
  - Per-thread `euaudio_last_error()` using native Win32 TLS (`TlsAlloc`/`DllMain`) on Windows (`[EINS-013]`) and `pthread_key_t` on POSIX.
- Phase 2 concurrency test suite (`c_src/test_threads.c`) and expanded `c_src/test_smoke.c` covering the full exported ABI.
- Phase 1 build system (`c_src/CMakeLists.txt`) pinning `miniaudio 0.11.26` (`877ea4a7c2601c7b0f2a44e83dfac42e6470fea6`) and `stb_vorbis.c v1.25` (`033efa1bcb750136ac98e997d53833b758e0089b`) with SHA-256 verification and offline `EUAUDIO_DEPS_DIR` support.
- Single-TU `c_src/euaudio_miniaudio.c` enabling `miniaudio`'s official built-in `g_ma_decoding_backend_vtable_stbvorbis` (`MA_HAS_VORBIS`, `[RISK-051]`) with hidden visibility.
- Phase 1 minimal shim (`c_src/euaudio.h`, `c_src/euaudio.c`) exporting `euaudio_version()`, `euaudio_miniaudio_version()`, and `euaudio_has_vorbis()`.
- Phase 1 C smoke test (`c_src/test_smoke.c`) covering `MA_BACKEND_NULL` context/resource manager/engine, in-memory 440 Hz sine waveform and WAV decoding, `stb_vorbis` vtable rejection of invalid data, and SPSC `ma_pcm_rb` round-trip with wrap-around.
- Updated `THIRD_PARTY_NOTICES.txt` with exact pinned versions, commits, and SHA-256 checksums.
- Initial workspace scaffold matching `SPEC_BUNDLE.md` layout (`c_src/`, `include/ext/audio/`, `demo/ext/audio/`, `docs/ext/audio/`, `tests/`, `.github/workflows/`, `lib/`).
- Project configuration (`eu.cfg`, `LICENSE`, `THIRD_PARTY_NOTICES.txt`, `.gitignore`, `AGENTS.md`, `README.md`).
