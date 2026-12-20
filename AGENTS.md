# AGENTS.md — `eu-audio`

## Project Overview
- **Package:** `eu-audio` (official extension for the **Threaded Euphoria Bundle**)
- **Underlying C Libraries:** `mackron/miniaudio` (MIT-0 / Public Domain) + `stb_vorbis.c` (MIT / Public Domain) — zero external build/runtime dependencies
- **Targets:** `linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`, `windows-x64`, `windows-x86`

## Shared Ecosystem Hub (READ FIRST)
Before starting any phase, read `/home/doug/eu-ecosystem/`:
- `SPEC_BUNDLE.md` — package layout (`lib/`, `include/ext/audio/`, `demo/ext/audio/`, `docs/ext/audio/`), archive naming, `linux-arm`
- `SPEC_API_STYLE.md` — mandatory **2-layer API** ("Euphoria style": simple top-level + full submodules)
- `LOADER_TEMPLATE.e` — canonical shared-library loader (no `SetDllDirectoryW`, `object env_eudir = getenv("EUDIR")`)
- `DOCS_TEMPLATE.md` & `gen_ext_docs.py` — `--**` Markdown docstrings → `docs/ext/audio/{README,API,THREADING}.md`
- `CI_MATRIX.md` & `INSIGHTS_SHARED.md` — MinGW `-static-libgcc`, TSan/ASan, WSL2 3.8 GiB RAM limit (`-j2`), `[EINS-011]` (`C_SIZE_T`/`C_ULONGLONG` cross-arch), `[EINS-012]` (`euc` GCC 15 / tarball flags), `[EINS-013]` (native Win32 TLS `TlsAlloc`/`DllMain` instead of `_Thread_local` to avoid `libwinpthread-1.dll` on MinGW `posix` runners)
- `BUGS_AND_RISKS.md` — track `[RISK-050..052]`

## Rules
- Git identity: `Douglas Pereira <xfox26@gmail.com>`.
- Local repo initialized on `main` (configure remote `https://github.com/xfox26/eu-audio` when created on GitHub, then push on every commit).
- Execute one phase at a time following `/home/doug/eu-ecosystem/prompts/06_eu_audio.md`.
- Always pass `-batch </dev/null` when running Windows `.exe` binaries under WSL2 interop (and relative paths only).
- Cap parallel builds at `-j2` (WSL2 has ~3.8 GiB RAM + 1 GiB swap).
- Pin exact tag/commit + SHA-256 checksums for `miniaudio` and `stb_vorbis.c` in Phase 1; integrate `stb_vorbis` via `miniaudio`'s official `ma_decoding_backend_vtable` (`[RISK-051]`).
- Protect the producer side of SPSC `ma_pcm_rb` ring buffers (or enforce single-producer ownership) and never block the OS audio callback with Euphoria callbacks or allocations (`[RISK-050]`).
- Use `count()` + `name(idx)` for device enumeration instead of C string arrays (`[RISK-052]`).
- Use native Win32 TLS (`TlsAlloc`/`DllMain`) if per-thread state is needed in C shim (`[EINS-013]`), and `pthread_once`/`InitOnceExecuteOnce` for global init (`[RISK-044]` lesson from `eu-sqlite`).
- Support `EUAUDIO_NULL_BACKEND` (`MA_BACKEND_NULL`) for headless CI, ASan, and TSan tests.
- Include `docs/ext/audio/` in all 6 release archives per `SPEC_BUNDLE.md`.
- Update `/home/doug/eu-ecosystem/STATUS.md` and `ECOSYSTEM_STATE.json` after each milestone.
