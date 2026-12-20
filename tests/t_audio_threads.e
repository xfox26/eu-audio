-- Concurrent stress test for eu-audio under AUDIO_FLAG_NULL_BACKEND.
-- Covers synthetic WAV decoding in memory, multi-producer SPSC stream writes,
-- concurrent sounds, per-thread TLS error isolation, and repeated shutdown.

include std/thread.e
include std/unittest.e
include ext/audio/audio.e

set_test_verbosity(TEST_SHOW_ALL)

-- Avoid `include std/math.e` so tests also translate on `v4.2.0-threaded.3` `euc`.
constant TWO_PI = 6.28318530717958647692

function fabs(atom x)
	if x < 0.0 then
		return -x
	end if
	return x
end function

function u16_le(integer v)
	return {and_bits(v, #FF), and_bits(floor(v / 256), #FF)}
end function

function u32_le(atom v)
	integer b0 = and_bits(v, #FF)
	v = floor(v / 256)
	integer b1 = and_bits(v, #FF)
	v = floor(v / 256)
	integer b2 = and_bits(v, #FF)
	v = floor(v / 256)
	integer b3 = and_bits(v, #FF)
	return {b0, b1, b2, b3}
end function

function make_wav_s16_mono(integer sample_rate, integer frames, atom freq_hz)
	integer data_bytes = frames * 2
	integer total_bytes = 44 + data_bytes
	sequence buf = "RIFF" & u32_le(total_bytes - 8) & "WAVE"
		& "fmt " & u32_le(16) & u16_le(1) & u16_le(1)
		& u32_le(sample_rate) & u32_le(sample_rate * 2)
		& u16_le(2) & u16_le(16)
		& "data" & u32_le(data_bytes)
	for i = 0 to frames - 1 do
		integer s = floor(16000.0 * sin(TWO_PI * freq_hz * i / sample_rate))
		if s < 0 then
			s += 65536
		end if
		buf &= u16_le(s)
	end for
	return buf
end function

function writer_worker(integer id, atom st, integer iters)
	sequence chunk = repeat(0.05 * (id + 1), 128 * 2)
	sequence sfx = repeat(0.1, 64 * 2)
	integer errs = 0
	for i = 1 to iters do
		if stream_write_f32(st, chunk, 2) < 0 then
			errs += 1
		end if
		if remainder(i, 5) = 0 then
			atom snd = sound_load_pcm_f32(sfx, 2, 48000)
			if snd = 0 then
				errs += 1
			else
				sound_set_pan(snd, -0.5 + (id * 0.25))
				sound_start(snd)
				sound_stop(snd)
				sound_free(snd)
			end if
		end if
		if remainder(i, 10) = 0 then
			if sound_load_memory({}) != 0 then
				errs += 1
			end if
		end if
		if remainder(i, 15) = 0 then
			thread_sleep(0.001)
		end if
	end for
	return errs
end function

function init_worker(integer id)
	return audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND)
end function

-- 1) Concurrent idempotent audio_init()
sequence init_tids = {}
for i = 1 to 4 do
	init_tids = append(init_tids, thread_create(routine_id("init_worker"), {i}, 1))
end for
integer init_ok = 1
for i = 1 to length(init_tids) do
	sequence res = thread_join(init_tids[i])
	if res[1] != JOIN_OK or res[2] != AUDIO_OK then
		init_ok = 0
	end if
end for
test_equal("concurrent audio_init OK", 1, init_ok)

-- 2) Synthetic WAV in memory
sequence wav = make_wav_s16_mono(48000, 24000, 440.0)
atom wav_snd = sound_load_memory(wav)
test_true("synthetic WAV loaded from memory", wav_snd != 0)
test_true("synthetic WAV length ~= 0.5s", fabs(sound_length(wav_snd) - 0.5) < 0.02)
test_equal("synthetic WAV start", AUDIO_OK, sound_start(wav_snd))
thread_sleep(0.02)
sound_stop(wav_snd)
sound_free(wav_snd)

-- 3) Multi-producer concurrent writes on shared SPSC stream + sound churn
atom st = stream_create(48000, 2, 4096)
test_true("shared stream created", st != 0)

sequence tids = {}
integer wr_rid = routine_id("writer_worker")
for i = 1 to 4 do
	tids = append(tids, thread_create(wr_rid, {i, st, 60}, 1))
end for
integer total_errs = 0
for i = 1 to length(tids) do
	sequence res = thread_join(tids[i])
	test_equal("worker joined cleanly", JOIN_OK, res[1])
	if res[1] = JOIN_OK then
		total_errs += res[2]
	end if
end for
test_equal("zero errors across concurrent workers", 0, total_errs)

stream_close(st)

-- 4) Clean shutdown + re-init cycle
audio_shutdown()
test_equal("shutdown succeeded", 0, audio_is_initialized())
test_equal("re-init null backend", AUDIO_OK, audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND))
test_equal("re-init active", 1, audio_is_initialized())
audio_shutdown()

test_report()
