-- Layer 2 high-level sound playback API for eu-audio.

namespace euaudio_sound

include std/dll.e
include std/machine.e
include ext/audio/loader.e

--**
-- Load an audio file (WAV, MP3, FLAC, or OGG Vorbis) into a controllable sound handle.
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
-- Non-zero sound handle on success, or `0` on failure.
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
--
-- Parameters:
-- - `samples`: flat interleaved float samples in `[-1.0, 1.0]`.
-- - `channels`: channel count (e.g. `1` mono, `2` stereo).
-- - `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure.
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
--
-- Parameters:
-- - `samples`: flat interleaved integers in `[-32768, 32767]`.
-- - `channels`: channel count (e.g. `1` mono, `2` stereo).
-- - `sample_rate`: sample rate in Hz (`0` defaults to the active engine sample rate).
--
-- Returns:
-- Non-zero sound handle on success, or `0` on failure.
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
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_start(atom snd)
	return c_func(EA_SOUND_START, {snd})
end function

--**
-- Stop playback of `snd` and rewind its cursor back to the beginning.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_stop(atom snd)
	return c_func(EA_SOUND_STOP, {snd})
end function

--**
-- Pause playback of `snd` while preserving its current cursor position.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_pause(atom snd)
	return c_func(EA_SOUND_PAUSE, {snd})
end function

--**
-- Seek `snd` to the given timestamp in seconds.
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function sound_seek(atom snd, atom seconds)
	return c_func(EA_SOUND_SEEK_SECONDS, {snd, seconds})
end function

--**
-- Return `1` if `snd` is currently playing, `0` otherwise.
public function sound_is_playing(atom snd)
	return c_func(EA_SOUND_IS_PLAYING, {snd})
end function

--**
-- Return `1` if `snd` has reached the end of its audio data, `0` otherwise.
public function sound_at_end(atom snd)
	return c_func(EA_SOUND_AT_END, {snd})
end function

--**
-- Set the linear volume multiplier of `snd` (`0.0` = silence, `1.0` = unity).
public function sound_set_volume(atom snd, atom volume)
	return c_func(EA_SOUND_SET_VOLUME, {snd, volume})
end function

--**
-- Get the current linear volume multiplier of `snd`.
public function sound_get_volume(atom snd)
	return c_func(EA_SOUND_GET_VOLUME, {snd})
end function

--**
-- Set the pitch multiplier of `snd` (`1.0` = normal, `> 1.0` = higher/faster).
public function sound_set_pitch(atom snd, atom pitch)
	return c_func(EA_SOUND_SET_PITCH, {snd, pitch})
end function

--**
-- Get the current pitch multiplier of `snd`.
public function sound_get_pitch(atom snd)
	return c_func(EA_SOUND_GET_PITCH, {snd})
end function

--**
-- Set the stereo pan of `snd` (`-1.0` = left, `0.0` = center, `1.0` = right).
public function sound_set_pan(atom snd, atom pan)
	return c_func(EA_SOUND_SET_PAN, {snd, pan})
end function

--**
-- Get the current stereo pan of `snd`.
public function sound_get_pan(atom snd)
	return c_func(EA_SOUND_GET_PAN, {snd})
end function

--**
-- Enable (`1`) or disable (`0`) continuous looping on `snd`.
public function sound_set_looping(atom snd, integer looping)
	return c_func(EA_SOUND_SET_LOOPING, {snd, looping != 0})
end function

--**
-- Return `1` if looping is enabled on `snd`, `0` otherwise.
public function sound_is_looping(atom snd)
	return c_func(EA_SOUND_IS_LOOPING, {snd})
end function

--**
-- Smoothly fade `snd` from `vol_beg` (`-1.0` to start from current volume) to `vol_end`
-- over `duration_ms` milliseconds.
public function sound_fade(atom snd, atom vol_beg, atom vol_end, atom duration_ms)
	return c_func(EA_SOUND_FADE, {snd, vol_beg, vol_end, duration_ms})
end function

--**
-- Return the total length of `snd` in seconds (`0.0` if unknown or invalid).
public function sound_length(atom snd)
	return c_func(EA_SOUND_GET_LEN_SECONDS, {snd})
end function

--**
-- Return the current playback cursor of `snd` in seconds.
public function sound_cursor(atom snd)
	return c_func(EA_SOUND_GET_CUR_SECONDS, {snd})
end function

--**
-- Destroy a sound handle and release its native resources. Safe to call twice.
public procedure sound_free(atom snd)
	c_proc(EA_SOUND_DESTROY, {snd})
end procedure
