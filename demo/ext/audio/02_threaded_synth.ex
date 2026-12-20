-- Demo 02: Threaded real-time sine synthesizer feeding a lock-free SPSC stream.
-- Demonstrates single-producer ownership via `std/thread.e` channels.
-- Usage:
--   eui demo/ext/audio/02_threaded_synth.ex [--null]

include std/math.e
include std/thread.e
include ext/audio/audio.e

constant TWO_PI = 2.0 * PI
constant RATE   = 48000
constant CH     = 2
constant BLOCK  = 512

function arg_has(sequence flag)
	sequence cmd = command_line()
	for i = 3 to length(cmd) do
		if equal(cmd[i], flag) then
			return 1
		end if
	end for
	return 0
end function

procedure main()
	atom flags = 0
	if arg_has("--null") then
		flags = AUDIO_FLAG_NULL_BACKEND
	end if

	if audio_init(RATE, CH, flags) != AUDIO_OK then
		printf(2, "audio_init failed: %s\n", {audio_last_error()})
		abort(1)
	end if

	atom st = stream_create(RATE, CH, 4096)
	if st = 0 then
		printf(2, "stream_create failed: %s\n", {audio_last_error()})
		audio_shutdown()
		abort(1)
	end if
	stream_set_volume(st, 0.35)

	atom ch = chan_create(16)
	object worker = stream_start_worker(st, ch, CH, 0.004)
	if atom(worker) then
		printf(2, "Failed to start stream worker\n")
		chan_destroy(ch)
		stream_close(st)
		audio_shutdown()
		abort(1)
	end if

	-- Simple arpeggio: C4, E4, G4, C5
	sequence notes = {261.63, 329.63, 392.00, 523.25}
	integer blocks_per_note = 12
	if arg_has("--null") then
		blocks_per_note = 3
	end if

	atom phase = 0.0
	for n = 1 to length(notes) do
		atom freq = notes[n]
		printf(1, "Playing note %.2f Hz...\n", {freq})
		atom phase_inc = TWO_PI * freq / RATE
		for b = 1 to blocks_per_note do
			sequence buf = repeat(0.0, BLOCK * CH)
			for i = 1 to BLOCK do
				atom sample = 0.5 * sin(phase)
				phase += phase_inc
				if phase >= TWO_PI then
					phase -= TWO_PI
				end if
				buf[(i - 1) * CH + 1] = sample
				buf[(i - 1) * CH + 2] = sample
			end for
			chan_send(ch, buf)
		end for
	end for

	chan_close(ch)
	stream_stop_worker(worker)
	chan_destroy(ch)
	stream_close(st)
	audio_shutdown()
	puts(1, "Synth finished cleanly.\n")
end procedure

main()
