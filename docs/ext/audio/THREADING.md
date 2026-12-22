# eu-audio — Threading & Concurrency Guide

## API Layers & Concurrency Rules

| Layer | Module(s) | Thread-Safety & Usage |
| :--- | :--- | :--- |
| **Simple (Layer 1)** | [`audio.e`](./API.md#audioe) | `audio_init()` is idempotent and mutex-protected. `audio_play()` is safe to call concurrently from multiple workers for one-shot SFX. Call `audio_shutdown()` only from the main thread after joining workers. |
| **Complete (Layer 2)** | [`sound.e`](./API.md#sounde), [`stream.e`](./API.md#streame), [`capture.e`](./API.md#capturee) | Separate `sound_*()` handles may be played concurrently across threads. `stream_write_f32()` and `capture_read_f32()` protect the non-audio side of their SPSC `ma_pcm_rb` ring buffers with internal mutexes (`[RISK-050]`). |
| **Threaded (`std/thread.e`)** | [`stream.e`](./API.md#streame), [`capture.e`](./API.md#capturee) | Built-in channel workers (`stream_start_worker`, `capture_start_vu_worker`, `capture_start_pcm_worker`) enforce clean single-producer/single-consumer ownership with backpressure or non-blocking UI publishing. |
| **Internal (FFI)** | [`loader.e`](./API.md#loadere) | Routine IDs (`EA_*`) and `euaudio_dll` are initialized on module import before worker threads are spawned. |

## Thread-Safety Contract

- **Real-time audio callbacks (playback & capture):** run on OS audio threads, are strictly **lock-free and allocation-free**, and never invoke Euphoria callbacks.
- **SPSC ring buffers (`ma_pcm_rb`, `[RISK-050]`):**
  - The audio thread owns the single consumer side of output streams (`stream_*`) and the single producer side of capture streams (`capture_*`).
  - The Euphoria-facing sides (`euaudio_stream_write_f32` and `euaudio_capture_read_f32`) are protected by internal mutexes outside the audio callback, so concurrent calls from multiple OS threads are safe without data races.
  - For cleanest real-time behavior, prefer **one dedicated producer thread per stream** (e.g., `stream_start_worker()`).
- **Concurrent sound effects:** use `audio_play()` (one-shot) or separate `sound_load*()` handles from worker threads.
- **Lifecycle & global init:** `audio_init()` is idempotent and protected by a global mutex; call `audio_shutdown()` only from the main thread after joining all worker threads.
- **Per-thread errors:** `audio_last_error()` is isolated per OS thread using native Win32 TLS (`TlsAlloc` / `DllMain(DLL_THREAD_DETACH)`) on Windows (`[EINS-013]`) and `pthread_key_t` with automatic destructor on POSIX.

## Recommended Patterns with `std/thread.e`

### 1. Real-Time Streaming Synthesis (Single Producer)

```euphoria
include std/thread.e
include ext/audio/audio.e

audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND)
atom st = stream_create(48000, 2, 4096)
atom ch = chan_create(16)
object worker = stream_start_worker(st, ch, 2)

-- Send flat interleaved f32 PCM chunks from any thread
chan_send(ch, repeat(0.0, 512 * 2))

chan_close(ch)
stream_stop_worker(worker)
chan_destroy(ch)
stream_close(st)
audio_shutdown()
```

### 2. Background Capture & VU Meter (UI-Ready for `eu-lvgl`)

```euphoria
include std/thread.e
include ext/audio/audio.e

audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND)
atom cap = capture_start(48000, 1, 4096, -1)
atom vu_ch = chan_create(16)
object worker = capture_start_vu_worker(cap, vu_ch, 512, 1, 0.03)

sequence msg = chan_try_recv(vu_ch)
if msg[1] = CHAN_OK then
    -- msg[2] is {rms, db, peak, vu}
end if

capture_stop_worker(worker)
chan_close(vu_ch)
chan_destroy(vu_ch)
capture_stop(cap)
audio_shutdown()
```

### 3. Parallel One-Shot SFX from Worker Threads

```euphoria
include std/thread.e
include ext/audio/audio.e

audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND)

function play_fx(sequence samples, atom pan)
    atom snd = sound_load_pcm_f32(samples, 1, 48000)
    if snd != 0 then
        sound_set_pan(snd, pan)
        sound_start(snd)
        thread_sleep(0.05)
        sound_stop(snd)
        sound_free(snd)
    end if
    return 1
end function
```

## Platform Notes

- **Linux (`linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`):** `miniaudio` loads PulseAudio/ALSA/JACK dynamically at runtime via `dlopen`. No `-dev` audio packages are required at build time.
- **Windows (`windows-x64`, `windows-x86`):** linked with `-static-libgcc`; `loader.e` automatically prepends `'+'` for 32-bit `cdecl` exports (`[EINS-002]`). Never calls `SetDllDirectoryW`. Native Win32 TLS ensures zero dependency on `libwinpthread-1.dll` across MinGW `win32` and `posix` toolchains.
- **Headless CI / Sanitizers:** pass `AUDIO_FLAG_NULL_BACKEND` (`EUAUDIO_FLAG_NULL_BACKEND`) to `audio_init()` to exercise the full playback, streaming, and capture pipeline without sound hardware.
