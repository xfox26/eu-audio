-- Public entry point for eu-audio (Layer 1 simple API + Layer 2 re-exports).
--
-- Quick start:
--   include ext/audio/audio.e
--   audio_play("sfx/chime.wav") -- auto-initializes engine with defaults

namespace euaudio

include std/dll.e
include std/machine.e
include ext/audio/loader.e

public include ext/audio/sound.e
public include ext/audio/stream.e
public include ext/audio/capture.e

-- Re-export public status and initialization flags.
public constant
	-- Operation completed successfully (`0`).
	AUDIO_OK                = EUAUDIO_OK,
	-- Generic / unspecified failure.
	AUDIO_ERR_GENERIC       = EUAUDIO_ERR_GENERIC,
	-- Invalid argument or stale handle.
	AUDIO_ERR_INVALID_ARG   = EUAUDIO_ERR_INVALID_ARG,
	-- Global audio engine is not initialized.
	AUDIO_ERR_NOT_INIT      = EUAUDIO_ERR_NOT_INIT,
	-- Memory allocation failure.
	AUDIO_ERR_NO_MEMORY     = EUAUDIO_ERR_NO_MEMORY,
	-- File I/O or audio decoding failure.
	AUDIO_ERR_IO            = EUAUDIO_ERR_IO,
	-- Audio backend or device failure.
	AUDIO_ERR_BACKEND       = EUAUDIO_ERR_BACKEND,
	-- Use headless `MA_BACKEND_NULL` backend (CI, ASan, and TSan).
	AUDIO_FLAG_NULL_BACKEND = EUAUDIO_FLAG_NULL_BACKEND

-- ---- Engine lifecycle, metadata & device enumeration ----

--**
-- Return the `eu-audio` version string (e.g. `"0.1.0"`).
public function audio_version()
	return ea_c_str(c_func(EA_VERSION, {}))
end function

--**
-- Return the bundled `miniaudio` version string (e.g. `"0.11.26"`).
public function audio_miniaudio_version()
	return ea_c_str(c_func(EA_MINIAUDIO_VERSION, {}))
end function

--**
-- Return `1` if Ogg Vorbis decoding (`stb_vorbis`) is compiled in, `0` otherwise.
public function audio_has_vorbis()
	return c_func(EA_HAS_VORBIS, {})
end function

--**
-- Return the last error message recorded on the calling OS thread (`""` if none).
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
-- `AUDIO_OK` (`0`) on success, or a negative error code.
public function audio_init(integer sample_rate = 0, integer channels = 0, atom flags = 0)
	return c_func(EA_INIT, {sample_rate, channels, flags})
end function

--**
-- Return `1` if the global audio engine is currently initialized, `0` otherwise.
public function audio_is_initialized()
	return c_func(EA_IS_INITIALIZED, {})
end function

--**
-- Shut down the global audio engine and release all open sounds, streams, and captures.
public procedure audio_shutdown()
	c_proc(EA_SHUTDOWN, {})
end procedure

--**
-- Return the active engine sample rate in Hz (`0` if not initialized).
public function audio_sample_rate()
	return c_func(EA_SAMPLE_RATE, {})
end function

--**
-- Return the active engine channel count (`0` if not initialized).
public function audio_channels()
	return c_func(EA_CHANNELS, {})
end function

--**
-- Set the master output volume (`0.0` = silence, `1.0` = unity).
public function audio_set_master_volume(atom volume)
	return c_func(EA_SET_MASTER_VOLUME, {volume})
end function

--**
-- Get the current master output volume.
public function audio_master_volume()
	return c_func(EA_GET_MASTER_VOLUME, {})
end function

--**
-- Return a sequence of available playback device names.
-- Ensures the engine is initialized if not already started.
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
-- Return a sequence of available capture device names.
-- Ensures the engine is initialized if not already started.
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
-- Automatically initializes the engine with default settings on first call.
--
-- Returns:
-- `AUDIO_OK` (`0`) on success, or a negative error code.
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
-- Load an audio file into a controllable sound handle.
-- Automatically initializes the engine with default settings on first call.
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure.
public function audio_load(sequence path)
	if ensure_init() != AUDIO_OK then
		return 0
	end if
	return sound_load(path)
end function

--**
-- Start or resume playback of sound handle `snd`.
public function audio_start(atom snd)
	return sound_start(snd)
end function

--**
-- Set the linear volume of sound handle `snd` (`0.0` = silence, `1.0` = unity).
public function audio_volume(atom snd, atom volume)
	return sound_set_volume(snd, volume)
end function

--**
-- Stop playback of sound handle `snd` and rewind to the beginning.
public function audio_stop(atom snd)
	return sound_stop(snd)
end function

--**
-- Pause playback of sound handle `snd` while keeping its current cursor.
public function audio_pause(atom snd)
	return sound_pause(snd)
end function

--**
-- Release sound handle `snd`. Safe to call twice.
public procedure audio_free(atom snd)
	sound_free(snd)
end procedure
