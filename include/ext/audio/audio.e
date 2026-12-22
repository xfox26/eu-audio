--**
-- **Layer 1 — Simple API ("Euphoria style") & Public Entry Point.**
--
-- Including `ext/audio/audio.e` gives you a single entry point for all 3 API tiers:
-- - **Simple (Layer 1 — `audio.e`):** auto-initializes the engine at `48000 Hz`, stereo
--   on first call (`audio_play`, `audio_load`, `audio_start`, `audio_volume`,
--   `audio_pause`, `audio_stop`, `audio_free`), plus engine lifecycle and device listing.
-- - **Complete (Layer 2 — `sound.e`, `stream.e`, `capture.e`):** fine-grained playback
--   (memory/PCM buffers, seek, pitch, pan, loop, fade, cursor/length), SPSC PCM output
--   streams, SPSC capture streams, and DSP/VU helpers (`audio_rms`, `audio_peak`,
--   `audio_db`, `audio_vu_level`).
-- - **Threaded (`std/thread.e` workers in `stream.e` and `capture.e`):** channel-driven
--   background workers (`stream_start_worker`, `stream_stop_worker`,
--   `capture_start_vu_worker`, `capture_start_pcm_worker`, `capture_stop_worker`).
--
-- Note: `loader.e` is an internal FFI layer used by the modules above.

namespace euaudio

include std/dll.e
include std/machine.e
include ext/audio/loader.e

public include ext/audio/sound.e
public include ext/audio/stream.e
public include ext/audio/capture.e

-- Re-export public status and initialization flags.
public constant
	-- (`0`) Operation completed successfully.
	AUDIO_OK                = EUAUDIO_OK,
	-- (`-1`) Generic / unspecified failure.
	AUDIO_ERR_GENERIC       = EUAUDIO_ERR_GENERIC,
	-- (`-2`) Invalid argument, out-of-range value, or stale handle.
	AUDIO_ERR_INVALID_ARG   = EUAUDIO_ERR_INVALID_ARG,
	-- (`-3`) Global audio engine is not initialized.
	AUDIO_ERR_NOT_INIT      = EUAUDIO_ERR_NOT_INIT,
	-- (`-4`) Memory allocation failure.
	AUDIO_ERR_NO_MEMORY     = EUAUDIO_ERR_NO_MEMORY,
	-- (`-5`) File I/O or audio decoding failure.
	AUDIO_ERR_IO            = EUAUDIO_ERR_IO,
	-- (`-6`) Audio backend or device failure.
	AUDIO_ERR_BACKEND       = EUAUDIO_ERR_BACKEND,
	-- (`1`) Use headless `MA_BACKEND_NULL` backend (for CI, ASan, and TSan).
	AUDIO_FLAG_NULL_BACKEND = EUAUDIO_FLAG_NULL_BACKEND

-- ---- Engine lifecycle, metadata & device enumeration ----

--**
-- Return the `eu-audio` version string.
--
-- Returns:
-- Semantic version string (e.g. `"0.1.0"`).
public function audio_version()
	return ea_c_str(c_func(EA_VERSION, {}))
end function

--**
-- Return the bundled `miniaudio` version string.
--
-- Returns:
-- Upstream version string (e.g. `"0.11.26"`).
public function audio_miniaudio_version()
	return ea_c_str(c_func(EA_MINIAUDIO_VERSION, {}))
end function

--**
-- Query whether Ogg Vorbis decoding (`stb_vorbis`) is compiled into the native library.
--
-- Returns:
-- `1` if Ogg Vorbis support is enabled, `0` otherwise.
public function audio_has_vorbis()
	return c_func(EA_HAS_VORBIS, {})
end function

--**
-- Return the last error message recorded on the calling OS thread.
-- Isolated per thread via native Win32 TLS (`TlsAlloc`/`DllMain`) on Windows and
-- `pthread_key_t` on POSIX.
--
-- Returns:
-- Error message string, or `""` if no error has occurred on this thread.
public function audio_last_error()
	return ea_c_str(c_func(EA_LAST_ERROR, {}))
end function

--**
-- Initialize the global audio engine. Safe to call multiple times (idempotent).
--
-- Parameters:
-- - `sample_rate`: output sample rate in Hz (`0` defaults to `48000`).
-- - `channels`: output channel count (`0` defaults to `2` stereo).
-- - `flags`: bitmask (pass `AUDIO_FLAG_NULL_BACKEND` for headless CI / sanitizers).
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_init(integer sample_rate = 0, integer channels = 0, atom flags = 0)
	return c_func(EA_INIT, {sample_rate, channels, flags})
end function

--**
-- Query whether the global audio engine is currently initialized.
--
-- Returns:
-- `1` if initialized, `0` otherwise.
public function audio_is_initialized()
	return c_func(EA_IS_INITIALIZED, {})
end function

--**
-- Shut down the global audio engine, stop active audio device threads, and release
-- all still-open sounds, streams, and capture handles. Call from the main thread after
-- joining any `std/thread.e` workers. Safe to call multiple times.
public procedure audio_shutdown()
	c_proc(EA_SHUTDOWN, {})
end procedure

--**
-- Return the active engine sample rate in Hz.
--
-- Returns:
-- Sample rate in Hz (e.g. `48000`), or `0` if the engine is not initialized.
public function audio_sample_rate()
	return c_func(EA_SAMPLE_RATE, {})
end function

--**
-- Return the active engine output channel count.
--
-- Returns:
-- Number of output channels (e.g. `2`), or `0` if the engine is not initialized.
public function audio_channels()
	return c_func(EA_CHANNELS, {})
end function

--**
-- Set the global master output volume multiplier.
-- Values below `0.0` are clamped to `0.0`.
--
-- Parameters:
-- - `volume`: linear gain (`0.0` = silence, `1.0` = unity, `> 1.0` = amplification).
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or `AUDIO_ERR_NOT_INIT` / negative error code.
public function audio_set_master_volume(atom volume)
	return c_func(EA_SET_MASTER_VOLUME, {volume})
end function

--**
-- Get the current global master output volume multiplier.
--
-- Returns:
-- Linear gain value (`0.0` if the engine is not initialized).
public function audio_master_volume()
	return c_func(EA_GET_MASTER_VOLUME, {})
end function

--**
-- Enumerate available playback device names using flat C `count()` + `name(idx)` calls.
-- Automatically initializes the engine with defaults if not already started.
--
-- Returns:
-- Sequence of UTF-8 device name strings (empty sequence on failure).
public function audio_playback_devices()
	if not audio_is_initialized() then
		if audio_init() != AUDIO_OK then
			return {}
		end if
	end if
	integer count = c_func(EA_PLAYBACK_DEVICE_COUNT, {})
	sequence names = repeat("", count)
	for i = 1 to count do
		names[i] = ea_c_str(c_func(EA_PLAYBACK_DEVICE_NAME, {i - 1}))
	end for
	return names
end function

--**
-- Enumerate available capture device names using flat C `count()` + `name(idx)` calls.
-- Automatically initializes the engine with defaults if not already started.
--
-- Returns:
-- Sequence of UTF-8 device name strings (empty sequence on failure).
public function audio_capture_devices()
	if not audio_is_initialized() then
		if audio_init() != AUDIO_OK then
			return {}
		end if
	end if
	integer count = c_func(EA_CAPTURE_DEVICE_COUNT, {})
	sequence names = repeat("", count)
	for i = 1 to count do
		names[i] = ea_c_str(c_func(EA_CAPTURE_DEVICE_NAME, {i - 1}))
	end for
	return names
end function

-- ---- Layer 1: Simple "Euphoria style" API (auto-initializes engine) ----

function ensure_init()
	if audio_is_initialized() then
		return AUDIO_OK
	end if
	return audio_init()
end function

--**
-- Play an audio file (WAV, MP3, FLAC, or OGG Vorbis) fire-and-forget.
-- Automatically initializes the engine with default settings (`48000 Hz`, stereo)
-- on first call. Safe to call concurrently from multiple worker threads for SFX.
--
-- Parameters:
-- - `path`: filesystem path to the audio file.
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_play(sequence path)
	integer rc = ensure_init()
	if rc != AUDIO_OK then
		return rc
	end if
	atom cpath = allocate_string(path)
	rc = c_func(EA_PLAY_ONESHOT, {cpath})
	free(cpath)
	return rc
end function

--**
-- Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.
-- Automatically initializes the engine with default settings (`48000 Hz`, stereo)
-- on first call.
--
-- Parameters:
-- - `path`: filesystem path to the audio file.
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).
public function audio_load(sequence path)
	if ensure_init() != AUDIO_OK then
		return 0
	end if
	return sound_load(path)
end function

--**
-- Start or resume playback of sound handle `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_start(atom snd)
	return sound_start(snd)
end function

--**
-- Set the linear volume multiplier of sound handle `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
-- - `volume`: linear gain (`0.0` = silence, `1.0` = unity).
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_volume(atom snd, atom volume)
	return sound_set_volume(snd, volume)
end function

--**
-- Stop playback of sound handle `snd` and rewind its cursor to `0.0` seconds.
--
-- Parameters:
-- - `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_stop(atom snd)
	return sound_stop(snd)
end function

--**
-- Pause playback of sound handle `snd` while preserving its current cursor position.
--
-- Parameters:
-- - `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative `AUDIO_ERR_*` code.
public function audio_pause(atom snd)
	return sound_pause(snd)
end function

--**
-- Release sound handle `snd` and free its native resources. Safe to call twice
-- or with a stale/zero handle.
--
-- Parameters:
-- - `snd`: sound handle returned by `audio_load()` or `sound_load*()`.
public procedure audio_free(atom snd)
	sound_free(snd)
end procedure
