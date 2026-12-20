-- Demo 01: Play an audio file (or a synthetic in-memory WAV if no file is given).
-- Usage:
--   eui demo/ext/audio/01_play_audio.ex [--null] [path/to/audio.(wav|mp3|flac|ogg)]

include std/math.e
include std/thread.e
include ext/audio/audio.e

constant TWO_PI = 2.0 * PI

function arg_has(sequence flag)
	sequence cmd = command_line()
	for i = 3 to length(cmd) do
		if equal(cmd[i], flag) then
			return 1
		end if
	end for
	return 0
end function

function first_path_arg()
	sequence cmd = command_line()
	for i = 3 to length(cmd) do
		if length(cmd[i]) > 0 and cmd[i][1] != '-' then
			return cmd[i]
		end if
	end for
	return ""
end function

procedure main()
	integer null_mode = arg_has("--null")
	sequence path = first_path_arg()

	atom flags = 0
	if null_mode then
		flags = AUDIO_FLAG_NULL_BACKEND
	end if

	integer rc = audio_init(48000, 2, flags)
	if rc != AUDIO_OK then
		printf(2, "audio_init failed: %s\n", {audio_last_error()})
		abort(1)
	end if

	printf(1, "eu-audio %s (miniaudio %s, vorbis=%d)\n",
		{audio_version(), audio_miniaudio_version(), audio_has_vorbis()})

	atom snd = 0
	if length(path) > 0 then
		printf(1, "Loading file: %s\n", {path})
		snd = audio_load(path)
	else
		puts(1, "No file specified; generating 0.4s 440 Hz stereo sine tone...\n")
		integer rate = 48000
		integer frames = floor(rate * 0.4)
		sequence pcm = repeat(0.0, frames * 2)
		for i = 0 to frames - 1 do
			atom env = 1.0
			if i < 480 then
				env = i / 480.0
			elsif i > frames - 480 then
				env = (frames - 1 - i) / 480.0
			end if
			atom sample = 0.25 * env * sin(TWO_PI * 440.0 * i / rate)
			pcm[i * 2 + 1] = sample
			pcm[i * 2 + 2] = sample
		end for
		snd = sound_load_pcm_f32(pcm, 2, rate)
	end if

	if snd = 0 then
		printf(2, "Failed to load audio: %s\n", {audio_last_error()})
		audio_shutdown()
		abort(1)
	end if

	audio_volume(snd, 0.8)
	sound_fade(snd, 0.0, 0.8, 40)
	audio_start(snd)

	printf(1, "Playing (length=%.2fs)...\n", {sound_length(snd)})
	while sound_is_playing(snd) and not sound_at_end(snd) do
		thread_sleep(0.05)
	end while

	audio_stop(snd)
	audio_free(snd)
	audio_shutdown()
	puts(1, "Done.\n")
end procedure

main()
