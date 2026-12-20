-- Demo 03: Microphone VU meter using background capture worker + `chan`.
-- Usage:
--   eui demo/ext/audio/03_mic_vu_meter.ex [--null]

include std/thread.e
include ext/audio/audio.e

function arg_has(sequence flag)
	sequence cmd = command_line()
	for i = 3 to length(cmd) do
		if equal(cmd[i], flag) then
			return 1
		end if
	end for
	return 0
end function

function make_bar(atom level, integer width)
	integer filled = floor(level * width + 0.5)
	if filled < 0 then
		filled = 0
	elsif filled > width then
		filled = width
	end if
	return repeat('#', filled) & repeat('-', width - filled)
end function

procedure main()
	integer null_mode = arg_has("--null")
	atom flags = 0
	if null_mode then
		flags = AUDIO_FLAG_NULL_BACKEND
	end if

	if audio_init(48000, 2, flags) != AUDIO_OK then
		printf(2, "audio_init failed: %s\n", {audio_last_error()})
		abort(1)
	end if

	sequence devs = audio_capture_devices()
	printf(1, "Capture devices: %d\n", {length(devs)})
	for i = 1 to length(devs) do
		printf(1, "  [%d] %s\n", {i - 1, devs[i]})
	end for

	atom cap = capture_start(48000, 1, 4096, -1)
	if cap = 0 then
		printf(2, "capture_start failed: %s\n", {audio_last_error()})
		audio_shutdown()
		abort(1)
	end if

	atom vu_ch = chan_create(16)
	object worker = capture_start_vu_worker(cap, vu_ch, 512, 1, 0.02)
	if atom(worker) then
		printf(2, "Failed to start capture worker\n")
		chan_destroy(vu_ch)
		capture_stop(cap)
		audio_shutdown()
		abort(1)
	end if

	integer target_packets = 25
	if null_mode then
		target_packets = 3
	end if

	integer received = 0
	integer polls = 0
	while received < target_packets and polls < 200 do
		sequence msg = chan_try_recv(vu_ch)
		if msg[1] = CHAN_OK and sequence(msg[2]) then
			sequence pkt = msg[2]
			atom rms = pkt[1]
			atom db = pkt[2]
			atom peak = pkt[3]
			atom vu = pkt[4]
			printf(1, "[%s] rms=%.4f peak=%.4f db=%.1f\n",
				{make_bar(vu, 30), rms, peak, db})
			received += 1
		else
			thread_sleep(0.015)
		end if
		polls += 1
	end while

	capture_stop_worker(worker)
	chan_close(vu_ch)
	chan_destroy(vu_ch)
	capture_stop(cap)
	audio_shutdown()
	printf(1, "VU meter finished (%d packets).\n", {received})
end procedure

main()
