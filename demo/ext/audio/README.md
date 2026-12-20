# eu-audio Demos

Progressive, runnable examples demonstrating **eu-audio**'s 2-layer API and
`std/thread.e` integration. All demos accept `--null` to run headlessly with
`AUDIO_FLAG_NULL_BACKEND` (no audio hardware required).

Run any demo from the repository root (where `eu.cfg` sets `-i include`):

```bash
eui demo/ext/audio/01_play_audio.ex
eui demo/ext/audio/01_play_audio.ex --null
eui demo/ext/audio/01_play_audio.ex path/to/sound.ogg
```

| Demo | Highlights |
| :--- | :--- |
| [`01_play_audio.ex`](01_play_audio.ex) | Simple Layer 1 playback (file path or synthetic in-memory WAV), volume & fade |
| [`02_threaded_synth.ex`](02_threaded_synth.ex) | Real-time sine synthesizer in a `std/thread.e` worker feeding `stream_start_worker()` via `chan` |
| [`03_mic_vu_meter.ex`](03_mic_vu_meter.ex) | Microphone capture with `capture_start_vu_worker()` rendering RMS / dBFS / VU bars |
| [`04_parallel_sfx_mixer.ex`](04_parallel_sfx_mixer.ex) | Concurrent worker threads triggering panned synthetic SFX with clean shutdown |
