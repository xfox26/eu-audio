-- Phase 3 verification test for eu-audio Euphoria wrapper (headless null backend).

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

function make_sine_f32(integer frames, integer channels, atom freq_hz, integer sample_rate, atom amp)
	sequence out = repeat(0.0, frames * channels)
	for i = 0 to frames - 1 do
		atom s = amp * sin(TWO_PI * freq_hz * i / sample_rate)
		for c = 0 to channels - 1 do
			out[i * channels + c + 1] = s
		end for
	end for
	return out
end function

-- 1) Probes & not-initialized state
test_true("audio_version non-empty", length(audio_version()) > 0)
test_true("audio_miniaudio_version non-empty", length(audio_miniaudio_version()) > 0)
test_equal("audio_has_vorbis", 1, audio_has_vorbis())
test_equal("not initialized initially", 0, audio_is_initialized())
test_equal("set_master_volume before init", AUDIO_ERR_NOT_INIT, audio_set_master_volume(0.5))
test_true("last_error populated", length(audio_last_error()) > 0)

-- 2) Engine init (null backend), master volume, device enum
test_equal("audio_init null backend", AUDIO_OK, audio_init(48000, 2, AUDIO_FLAG_NULL_BACKEND))
test_equal("audio_is_initialized", 1, audio_is_initialized())
test_equal("audio_sample_rate", 48000, audio_sample_rate())
test_equal("audio_channels", 2, audio_channels())
test_equal("set_master_volume 0.6", AUDIO_OK, audio_set_master_volume(0.6))
test_true("get_master_volume ~= 0.6", fabs(audio_master_volume() - 0.6) < 0.01)

sequence pb_devs = audio_playback_devices()
sequence cp_devs = audio_capture_devices()
test_true("playback devices is sequence", sequence(pb_devs))
test_true("capture devices is sequence", sequence(cp_devs))

-- 3) Raw PCM f32 & s16 sound controls (Layer 1 + Layer 2)
sequence sine_f32 = make_sine_f32(24000, 2, 440.0, 48000, 0.5)
atom snd = sound_load_pcm_f32(sine_f32, 2, 48000)
test_true("sound_load_pcm_f32 handle", snd != 0)
test_true("sound_length ~= 0.5s", fabs(sound_length(snd) - 0.5) < 0.02)
test_equal("audio_volume", AUDIO_OK, audio_volume(snd, 0.4))
test_true("sound_get_volume ~= 0.4", fabs(sound_get_volume(snd) - 0.4) < 0.01)
test_equal("sound_set_pitch", AUDIO_OK, sound_set_pitch(snd, 1.5))
test_true("sound_get_pitch ~= 1.5", fabs(sound_get_pitch(snd) - 1.5) < 0.01)
test_equal("sound_set_pan", AUDIO_OK, sound_set_pan(snd, -0.25))
test_true("sound_get_pan ~= -0.25", fabs(sound_get_pan(snd) - (-0.25)) < 0.01)
test_equal("sound_set_looping", AUDIO_OK, sound_set_looping(snd, 1))
test_equal("sound_is_looping", 1, sound_is_looping(snd))
test_equal("sound_fade", AUDIO_OK, sound_fade(snd, 0.0, 0.5, 50))
test_equal("audio_start", AUDIO_OK, audio_start(snd))
test_equal("sound_is_playing", 1, sound_is_playing(snd))
thread_sleep(0.02)
test_equal("audio_pause", AUDIO_OK, audio_pause(snd))
test_equal("not playing after pause", 0, sound_is_playing(snd))
test_equal("sound_seek(0.25)", AUDIO_OK, sound_seek(snd, 0.25))
test_true("cursor ~= 0.25", fabs(sound_cursor(snd) - 0.25) < 0.05)
test_equal("audio_stop", AUDIO_OK, audio_stop(snd))
test_true("cursor rewound", sound_cursor(snd) < 0.05)
audio_free(snd)
audio_free(snd) -- safe double-free

sequence sine_s16 = repeat(0, 4800)
for i = 0 to 4799 do
	sine_s16[i + 1] = floor(16000.0 * sin(TWO_PI * 880.0 * i / 48000))
end for
atom snd_s16 = sound_load_pcm_s16(sine_s16, 1, 48000)
test_true("sound_load_pcm_s16 handle", snd_s16 != 0)
test_true("s16 length ~= 0.1s", fabs(sound_length(snd_s16) - 0.1) < 0.01)
sound_free(snd_s16)

-- Invalid Vorbis bytes fail cleanly with TLS error message
test_equal("invalid memory buffer rejected", 0, sound_load_memory("not-a-valid-ogg-vorbis-stream!!"))
test_true("last_error set for invalid memory", length(audio_last_error()) > 0)

-- 4) DSP helpers
atom rms = audio_rms(sine_f32)
test_true("audio_rms ~= 0.353", fabs(rms - 0.3535) < 0.02)
test_true("audio_peak ~= 0.5", fabs(audio_peak(sine_f32) - 0.5) < 0.01)
test_true("audio_db(0) == -96", audio_db(0.0) = -96.0)
test_true("audio_vu_level in (0.7, 1.0]", audio_vu_level(sine_f32) > 0.7 and audio_vu_level(sine_f32) <= 1.0)
test_equal("audio_vu_level silence == 0", 0.0, audio_vu_level({0.0, 0.0, 0.0, 0.0}))

-- 5) Stream + std/thread.e single-producer worker
atom st = stream_create(48000, 2, 4096)
test_true("stream_create", st != 0)
test_true("stream_available_write >= 4096", stream_available_write(st) >= 4096)
test_equal("stream_set_volume", AUDIO_OK, stream_set_volume(st, 0.35))
test_true("stream_get_volume ~= 0.35", fabs(stream_get_volume(st) - 0.35) < 0.01)

atom tx_ch = chan_create(8)
object sw = stream_start_worker(st, tx_ch, 2, 0.002)
test_true("stream_start_worker", sequence(sw))
sequence chunk = make_sine_f32(256, 2, 440.0, 48000, 0.2)
for i = 1 to 4 do
	test_equal("chan_send pcm chunk", CHAN_OK, chan_send(tx_ch, chunk))
end for
thread_sleep(0.04)
chan_close(tx_ch)
stream_stop_worker(sw)
chan_destroy(tx_ch)
stream_close(st)

-- 6) Capture + std/thread.e VU meter worker (null backend emits silence)
atom cap = capture_start(48000, 1, 4096, -1)
test_true("capture_start", cap != 0)
atom vu_ch = chan_create(8)
object cw = capture_start_vu_worker(cap, vu_ch, 256, 1, 0.01)
test_true("capture_start_vu_worker", sequence(cw))
integer got_vu = 0
for i = 1 to 30 do
	sequence res = chan_try_recv(vu_ch)
	if res[1] = CHAN_OK and sequence(res[2]) and length(res[2]) = 4 then
		got_vu += 1
		exit
	end if
	thread_sleep(0.01)
end for
test_true("received VU packet from capture worker", got_vu > 0)
capture_stop_worker(cw)
chan_close(vu_ch)
chan_destroy(vu_ch)
capture_stop(cap)

-- 7) Shutdown cleans up
audio_shutdown()
test_equal("is_initialized after shutdown", 0, audio_is_initialized())
audio_shutdown()

test_report()
