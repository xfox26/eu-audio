# eu-audio

Lightweight, self-contained, thread-safe audio extension for **Threaded Euphoria**, built on **miniaudio** and **stb_vorbis** with zero external build/runtime dependencies.

> **Status:** Phase 3 complete (idiomatic 2-layer Euphoria wrapper in `include/ext/audio/` with `std/thread.e` workers, verified in `eui` and `euc`, `docs/ext/audio/API.md` generated) — Phase 4 pending.

Planned features:
- Single shared library (`libeuaudio.so` / `euaudio.dll`) with WAV, MP3, FLAC, OGG Vorbis, and raw PCM (f32 / s16) support from disk or memory buffers.
- Headless `EUAUDIO_NULL_BACKEND` (`MA_BACKEND_NULL`) for CI and sanitizer testing.
- Idiomatic 2-layer Euphoria API (`audio_play`, `audio_load`, `audio_volume`, `audio_stop`, `audio_pause` + `sound.e`, `stream.e`, `capture.e` with channel/thread helpers).
- Lock-free `ma_pcm_rb` SPSC ring buffers for streaming synthesis and microphone capture (VU/RMS/dB).
- Multi-platform releases for `linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`, `windows-x64`, and `windows-x86`.
