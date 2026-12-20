# Changelog

All notable changes to **eu-audio** are documented in this file.

## [Unreleased]

### Added
- Phase 1 build system (`c_src/CMakeLists.txt`) pinning `miniaudio 0.11.26` (`877ea4a7c2601c7b0f2a44e83dfac42e6470fea6`) and `stb_vorbis.c v1.25` (`033efa1bcb750136ac98e997d53833b758e0089b`) with SHA-256 verification and offline `EUAUDIO_DEPS_DIR` support.
- Single-TU `c_src/euaudio_miniaudio.c` enabling `miniaudio`'s official built-in `g_ma_decoding_backend_vtable_stbvorbis` (`MA_HAS_VORBIS`, `[RISK-051]`) with hidden visibility.
- Phase 1 minimal shim (`c_src/euaudio.h`, `c_src/euaudio.c`) exporting `euaudio_version()`, `euaudio_miniaudio_version()`, and `euaudio_has_vorbis()`.
- Phase 1 C smoke test (`c_src/test_smoke.c`) covering `MA_BACKEND_NULL` context/resource manager/engine, in-memory 440 Hz sine waveform and WAV decoding, `stb_vorbis` vtable rejection of invalid data, and SPSC `ma_pcm_rb` round-trip with wrap-around.
- Updated `THIRD_PARTY_NOTICES.txt` with exact pinned versions, commits, and SHA-256 checksums.
- Initial workspace scaffold matching `SPEC_BUNDLE.md` layout (`c_src/`, `include/ext/audio/`, `demo/ext/audio/`, `docs/ext/audio/`, `tests/`, `.github/workflows/`, `lib/`).
- Project configuration (`eu.cfg`, `LICENSE`, `THIRD_PARTY_NOTICES.txt`, `.gitignore`, `AGENTS.md`, `README.md`).
