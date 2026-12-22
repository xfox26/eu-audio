--**
-- **Layer 2 — Complete Playback API** (re-exported by `ext/audio/audio.e`).
--
-- Provides full control over `ma_sound` handles loaded from disk files, in-memory
-- encoded buffers (ideal for audio fetched via `EULibCurl`), or raw interleaved
-- PCM (`f32` / `s16`), including seek, pitch, pan, looping, fades, cursor, and length.

namespace euaudio_sound

include std/dll.e
include std/machine.e
include ext/audio/loader.e

--**
-- Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.
-- Requires the engine to be initialized (`audio_init()` or `audio_load()`).
--
-- Parameters:
-- - `path`: filesystem path to the audio file.
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).
public function sound_load(sequence path)
	atom cpath = allocate_string(path)
	atom snd = c_func(EA_SOUND_LOAD, {cpath})
	free(cpath)
	return snd
end function

--**
-- Load an encoded audio file (WAV, MP3, FLAC, or OGG Vorbis) from an in-memory byte sequence.
-- The native library copies the buffer internally, so `data` does not need to remain alive.
--
-- Parameters:
-- - `data`: raw encoded bytes (sequence of integers `0..255`).
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).
public function sound_load_memory(sequence data)
	integer n = length(data)
	if n = 0 then
		return 0
	end if
	atom buf = allocate(n)
	poke(buf, data)
	atom snd = c_func(EA_SOUND_LOAD_MEMORY, {buf, n})
	free(buf)
	return snd
end function

--**
-- Load raw interleaved 32-bit float PCM samples into a controllable sound handle.
-- Samples are copied internally.
--
-- Parameters:
-- - `samples`: flat interleaved float samples in `[-1.0, 1.0]`.
-- - `channels`: channel count (e.g. `1` mono, `2` stereo).
-- - `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).
public function sound_load_pcm_f32(sequence samples, integer channels, integer sample_rate = 0)
	if channels <= 0 or length(samples) < channels then
		return 0
	end if
	if sample_rate <= 0 then
		sample_rate = c_func(EA_SAMPLE_RATE, {})
	end if
	integer frames = floor(length(samples) / channels)
	if frames <= 0 or sample_rate <= 0 then
		return 0
	end if
	atom buf = ea_alloc_f32(samples[1 .. frames * channels])
	atom snd = c_func(EA_SOUND_LOAD_PCM_F32, {buf, frames, channels, sample_rate})
	free(buf)
	return snd
end function

--**
-- Load raw interleaved signed 16-bit PCM samples into a controllable sound handle.
-- Samples are clamped to `[-32768, 32767]` and copied internally.
--
-- Parameters:
-- - `samples`: flat interleaved integers in `[-32768, 32767]`.
-- - `channels`: channel count (e.g. `1` mono, `2` stereo).
-- - `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure (check `audio_last_error()`).
public function sound_load_pcm_s16(sequence samples, integer channels, integer sample_rate = 0)
	if channels <= 0 or length(samples) < channels then
		return 0
	end if
	if sample_rate <= 0 then
		sample_rate = c_func(EA_SAMPLE_RATE, {})
	end if
	integer frames = floor(length(samples) / channels)
	if frames <= 0 or sample_rate <= 0 then
		return 0
	end if
	atom buf = ea_alloc_s16(samples[1 .. frames * channels])
	atom snd = c_func(EA_SOUND_LOAD_PCM_S16, {buf, frames, channels, sample_rate})
	free(buf)
	return snd
end function

--**
-- Start or resume playback of sound handle `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_start(atom snd)
	return c_func(EA_SOUND_START, {snd})
end function

--**
-- Stop playback of `snd` and rewind its cursor back to `0.0` seconds.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_stop(atom snd)
	return c_func(EA_SOUND_STOP, {snd})
end function

--**
-- Pause playback of `snd` while preserving its current cursor position.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_pause(atom snd)
	return c_func(EA_SOUND_PAUSE, {snd})
end function

--**
-- Seek `snd` to the given timestamp in seconds.
-- Negative timestamps are clamped to `0.0`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `seconds`: target position in seconds (`>= 0.0`).
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_seek(atom snd, atom seconds)
	return c_func(EA_SOUND_SEEK_SECONDS, {snd, seconds})
end function

--**
-- Query whether sound handle `snd` is currently playing.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `1` if playing, `0` otherwise (including invalid/stale handles).
public function sound_is_playing(atom snd)
	return c_func(EA_SOUND_IS_PLAYING, {snd})
end function

--**
-- Query whether sound handle `snd` has reached the end of its audio data.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `1` if at end, `0` otherwise (including invalid/stale handles).
public function sound_at_end(atom snd)
	return c_func(EA_SOUND_AT_END, {snd})
end function

--**
-- Set the linear volume multiplier of `snd`. Values below `0.0` are clamped to `0.0`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `volume`: linear gain (`0.0` = silence, `1.0` = unity).
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_set_volume(atom snd, atom volume)
	return c_func(EA_SOUND_SET_VOLUME, {snd, volume})
end function

--**
-- Get the current linear volume multiplier of `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- Linear gain value (`0.0` for invalid/stale handles).
public function sound_get_volume(atom snd)
	return c_func(EA_SOUND_GET_VOLUME, {snd})
end function

--**
-- Set the pitch/speed multiplier of `snd`. Must be strictly positive (`> 0.0`).
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `pitch`: pitch multiplier (`1.0` = normal, `> 1.0` = higher/faster, `< 1.0` = lower/slower).
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or `EUAUDIO_ERR_INVALID_ARG` (`-2`) if `pitch <= 0.0`.
public function sound_set_pitch(atom snd, atom pitch)
	return c_func(EA_SOUND_SET_PITCH, {snd, pitch})
end function

--**
-- Get the current pitch/speed multiplier of `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- Pitch multiplier (`0.0` for invalid/stale handles).
public function sound_get_pitch(atom snd)
	return c_func(EA_SOUND_GET_PITCH, {snd})
end function

--**
-- Set the stereo pan position of `snd`. Values are clamped to `[-1.0, 1.0]`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `pan`: `-1.0` = full left, `0.0` = center, `1.0` = full right.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_set_pan(atom snd, atom pan)
	return c_func(EA_SOUND_SET_PAN, {snd, pan})
end function

--**
-- Get the current stereo pan position of `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- Pan value in `[-1.0, 1.0]` (`0.0` for invalid/stale handles).
public function sound_get_pan(atom snd)
	return c_func(EA_SOUND_GET_PAN, {snd})
end function

--**
-- Enable or disable continuous looping on `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `looping`: non-zero (`1`) to loop continuously, `0` to play once.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_set_looping(atom snd, integer looping)
	return c_func(EA_SOUND_SET_LOOPING, {snd, looping != 0})
end function

--**
-- Query whether continuous looping is enabled on `snd`.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- `1` if looping is enabled, `0` otherwise.
public function sound_is_looping(atom snd)
	return c_func(EA_SOUND_IS_LOOPING, {snd})
end function

--**
-- Smoothly ramp the volume of `snd` over `duration_ms` milliseconds.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
-- - `vol_beg`: starting linear gain, or `-1.0` to begin from the current volume.
-- - `vol_end`: target linear gain (`0.0` = silence, `1.0` = unity).
-- - `duration_ms`: fade duration in milliseconds.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_fade(atom snd, atom vol_beg, atom vol_end, atom duration_ms)
	return c_func(EA_SOUND_FADE, {snd, vol_beg, vol_end, duration_ms})
end function

--**
-- Return the total duration of `snd` in seconds.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- Duration in seconds (`0.0` if unknown, streaming, or invalid handle).
public function sound_length(atom snd)
	return c_func(EA_SOUND_GET_LEN_SECONDS, {snd})
end function

--**
-- Return the current playback cursor position of `snd` in seconds.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
--
-- Returns:
-- Current cursor in seconds (`0.0` for invalid/stale handles).
public function sound_cursor(atom snd)
	return c_func(EA_SOUND_GET_CUR_SECONDS, {snd})
end function

--**
-- Destroy a sound handle and release its native resources. Safe to call twice
-- or with a stale/zero handle.
--
-- Parameters:
-- - `snd`: sound handle returned by `sound_load*()` or `audio_load()`.
public procedure sound_free(atom snd)
	c_proc(EA_SOUND_DESTROY, {snd})
end procedure
