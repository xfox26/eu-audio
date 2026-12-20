-- Demo 04: Parallel SFX mixer triggering concurrent panned tones from worker threads.
-- Usage:
--   eui demo/ext/audio/04_parallel_sfx_mixer.ex [--null]

include std/math.e
include std/thread.e
include ext/audio/audio.e

constant TWO_PI = 2.0 * PI
constant RATE   = 48000

function arg_has(sequence flag)
	sequence cmd = command_line()
	for i = 3 to length(cmd) do
		if equal(cmd[i], flag) then
			return 1
		end if
	end for
	return 0
end function

function make_blip(atom freq_hz, atom dur_sec, atom amp)
	integer frames = floor(RATE * dur_sec)
	sequence pcm = repeat(0.0, frames)
	for i = 0 to frames - 1 do
		atom decay = 1.0 - (i / frames)
		pcm[i + 1] = amp * decay * sin(TWO_PI * freq_hz * i / RATE)
	end for
	return pcm
end function

function sfx_worker(integer id, atom freq_hz, atom pan, atom delay_sec, integer play_ms)
	thread_sleep(delay_sec)
	sequence blip = make_blip(freq_hz, 0.15, 0.35)
	atom snd = sound_load_pcm_f32(blip, 1, RATE)
	if snd = 0 then
		return {id, 0}
	end if
	sound_set_pan(snd, pan)
	sound_set_volume(snd, 0.7)
	sound_start(snd)
	thread_sleep(play_ms / 1000.0)
	sound_stop(snd)
	sound_free(snd)
	return {id, 1}
end function

procedure main()
	atom flags = 0
	if arg_has("--null") then
		flags = AUDIO_FLAG_NULL_BACKEND
	end if

	if audio_init(RATE, 2, flags) != AUDIO_OK then
		printf(2, "audio_init failed: %s\n", {audio_last_error()})
		abort(1)
	end if

	-- {freq_hz, pan, delay_sec, play_ms}
	sequence voices = {
		{330.0, -0.8, 0.00, 120},
		{440.0, -0.3, 0.02, 120},
		{554.37, 0.3, 0.04, 120},
		{659.25, 0.8, 0.06, 120}
	}

	sequence tids = repeat(0, length(voices))
	integer rid = routine_id("sfx_worker")
	for i = 1 to length(voices) do
		sequence v = voices[i]
		tids[i] = thread_create(rid, {i, v[1], v[2], v[3], v[4]}, 1)
	end for

	integer ok_count = 0
	for i = 1 to length(tids) do
		sequence res = thread_join(tids[i])
		if res[1] = JOIN_OK and sequence(res[2]) and res[2][2] = 1 then
			ok_count += 1
		end if
	end for

	audio_shutdown()
	printf(1, "Parallel SFX mixer finished: %d/%d voices played.\n", {ok_count, length(voices)})
end procedure

main()
