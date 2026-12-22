--**
-- **Layer 2 (Complete) + Threaded (`std/thread.e`) — Audio Capture & DSP/VU**
-- (re-exported by `ext/audio/audio.e`).
--
-- Captures microphone/input audio through a lock-free SPSC `ma_pcm_rb` ring buffer
-- (`[RISK-050]`). Overruns drop excess samples silently in the audio callback instead
-- of blocking. Includes pure-Euphoria DSP helpers (`audio_rms`, `audio_peak`,
-- `audio_db`, `audio_vu_level`) and non-blocking background workers ready for UI
-- consumers such as `eu-lvgl`.

namespace euaudio_capture

include std/dll.e
include std/machine.e
include std/thread.e
include ext/audio/loader.e

--**
-- Open and start an audio capture device backed by a lock-free SPSC ring buffer.
-- Under `AUDIO_FLAG_NULL_BACKEND`, captures silent frames headlessly for CI tests.
--
-- Parameters:
-- - `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
-- - `channels`: channel count (default `1` mono).
-- - `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).
-- - `device_index`: zero-based index from `audio_capture_devices()`, or `-1` for default.
--
-- Returns:
-- Non-zero capture handle on success, or `0` on failure (check `audio_last_error()`).
public function capture_start(integer sample_rate = 0, integer channels = 1, integer buffer_frames = 0, integer device_index = -1)
	return c_func(EA_CAPTURE_START, {sample_rate, channels, buffer_frames, device_index})
end function

--**
-- Read up to `max_frames` interleaved 32-bit float PCM frames from capture handle `cap`.
-- Consumer side is mutex-protected outside the audio callback (`[RISK-050]`).
--
-- Parameters:
-- - `cap`: capture handle returned by `capture_start()`.
-- - `max_frames`: maximum number of PCM frames to read.
-- - `channels`: channel count matching `capture_start()` (default `1`).
--
-- Returns:
-- Sequence of interleaved float samples (`length = frames_read * channels`), or `{}`
-- if no frames are currently available.
public function capture_read_f32(atom cap, integer max_frames, integer channels = 1)
	if max_frames <= 0 or channels <= 0 then
		return {}
	end if
	atom buf = allocate(max_frames * channels * 4)
	integer frames = c_func(EA_CAPTURE_READ_F32, {cap, buf, max_frames})
	sequence out = {}
	if frames > 0 then
		out = ea_peek_f32(buf, frames * channels)
	end if
	free(buf)
	return out
end function

--**
-- Query the number of PCM frames currently readable from `cap` without blocking.
--
-- Parameters:
-- - `cap`: capture handle returned by `capture_start()`.
--
-- Returns:
-- Available readable frames (`>= 0`), or a negative error code on invalid handle.
public function capture_available_read(atom cap)
	return c_func(EA_CAPTURE_AVAILABLE_READ, {cap})
end function

--**
-- Stop and destroy a capture handle, releasing its device and ring buffer.
-- Always stop any associated `capture_start_*_worker()` thread before calling this.
-- Safe to call twice or with a stale/zero handle.
--
-- Parameters:
-- - `cap`: capture handle returned by `capture_start()`.
public procedure capture_stop(atom cap)
	c_proc(EA_CAPTURE_STOP, {cap})
end procedure

--**
-- Compute the Root Mean Square (RMS) amplitude of a sequence of float PCM samples.
--
-- Parameters:
-- - `samples`: sequence of floating-point PCM samples.
--
-- Returns:
-- RMS amplitude (`>= 0.0`), or `0.0` when `samples` is empty.
public function audio_rms(sequence samples)
	integer n = length(samples)
	if n = 0 then
		return 0.0
	end if
	atom sum_sq = 0.0
	for i = 1 to n do
		atom s = samples[i]
		sum_sq += s * s
	end for
	return sqrt(sum_sq / n)
end function

--**
-- Compute the peak absolute amplitude of a sequence of float PCM samples.
--
-- Parameters:
-- - `samples`: sequence of floating-point PCM samples.
--
-- Returns:
-- Maximum `|sample|` value (`>= 0.0`), or `0.0` when `samples` is empty.
public function audio_peak(sequence samples)
	integer n = length(samples)
	atom peak = 0.0
	for i = 1 to n do
		atom s = samples[i]
		if s < 0.0 then
			s = -s
		end if
		if s > peak then
			peak = s
		end if
	end for
	return peak
end function

--**
-- Convert a linear RMS amplitude (`>= 0.0`) to decibels relative to full scale (dBFS).
--
-- Parameters:
-- - `rms`: linear RMS amplitude (e.g. from `audio_rms()`).
-- - `floor_db`: minimum dB floor returned for silence or quiet signals (default `-96.0`).
--
-- Returns:
-- Level in dBFS, clamped to at least `floor_db`.
public function audio_db(atom rms, atom floor_db = -96.0)
	if rms <= 0.0 then
		return floor_db
	end if
	atom db = 20.0 * (log(rms) / log(10.0))
	if db < floor_db then
		return floor_db
	end if
	return db
end function

--**
-- Compute a normalized VU meter level in `[0.0, 1.0]` from float PCM samples.
-- Maps `floor_db .. 0.0 dBFS` linearly onto `0.0 .. 1.0`.
--
-- Parameters:
-- - `samples`: sequence of floating-point PCM samples.
-- - `floor_db`: negative dBFS value corresponding to meter level `0.0` (default `-60.0`).
--
-- Returns:
-- Normalized level in `[0.0, 1.0]`.
public function audio_vu_level(sequence samples, atom floor_db = -60.0)
	if floor_db >= 0.0 then
		floor_db = -60.0
	end if
	atom db = audio_db(audio_rms(samples), floor_db)
	atom level = (db - floor_db) / (-floor_db)
	if level < 0.0 then
		return 0.0
	elsif level > 1.0 then
		return 1.0
	end if
	return level
end function

function capture_vu_worker_proc(atom cap, atom out_ch, atom stop_sv, integer block_frames, integer channels, atom interval_sec)
	while shared_get(stop_sv) = 0 do
		if capture_available_read(cap) >= block_frames then
			sequence samples = capture_read_f32(cap, block_frames, channels)
			if length(samples) > 0 then
				atom rms = audio_rms(samples)
				atom peak = audio_peak(samples)
				atom db = audio_db(rms)
				atom vu = audio_vu_level(samples)
				integer rc = chan_try_send(out_ch, {rms, db, peak, vu})
				if rc = CHAN_CLOSED then
					exit
				end if
			end if
		end if
		thread_sleep(interval_sec)
	end while
	return 0
end function

function capture_pcm_worker_proc(atom cap, atom out_ch, atom stop_sv, integer block_frames, integer channels, atom interval_sec)
	while shared_get(stop_sv) = 0 do
		if capture_available_read(cap) >= block_frames then
			sequence samples = capture_read_f32(cap, block_frames, channels)
			if length(samples) > 0 then
				integer rc = chan_try_send(out_ch, samples)
				if rc = CHAN_CLOSED then
					exit
				end if
			end if
		end if
		thread_sleep(interval_sec)
	end while
	return 0
end function

--**
-- **Threaded (`std/thread.e`)** — Start a background OS worker thread that reads
-- blocks from `cap` and publishes `{rms, db, peak, vu}` tuples to `out_ch` using
-- non-blocking `chan_try_send()` (ready for UI consumers such as `eu-lvgl`).
--
-- Parameters:
-- - `cap`: capture handle returned by `capture_start()`.
-- - `out_ch`: `std/thread.e` channel receiving `{rms, db, peak, vu}` sequences.
-- - `block_frames`: frames per analysis block (default `512`).
-- - `channels`: channel count matching `capture_start()` (default `1`).
-- - `interval_sec`: polling sleep interval between reads (default `0.03` s).
--
-- Returns:
-- A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`, or `0` on failure.
public function capture_start_vu_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.03)
	atom stop_sv = shared_create(0)
	atom tid = thread_create(routine_id("capture_vu_worker_proc"), {cap, out_ch, stop_sv, block_frames, channels, interval_sec}, 0)
	if thread_start(tid) = 0 then
		shared_destroy(stop_sv)
		return 0
	end if
	return {tid, stop_sv}
end function

--**
-- **Threaded (`std/thread.e`)** — Start a background OS worker thread that reads
-- float PCM blocks from `cap` and publishes them to `out_ch` using non-blocking
-- `chan_try_send()`.
--
-- Parameters:
-- - `cap`: capture handle returned by `capture_start()`.
-- - `out_ch`: `std/thread.e` channel receiving flat float PCM sequences.
-- - `block_frames`: frames per published block (default `512`).
-- - `channels`: channel count matching `capture_start()` (default `1`).
-- - `interval_sec`: polling sleep interval between reads (default `0.01` s).
--
-- Returns:
-- A worker handle `{tid, stop_sv}` to pass to `capture_stop_worker()`, or `0` on failure.
public function capture_start_pcm_worker(atom cap, atom out_ch, integer block_frames = 512, integer channels = 1, atom interval_sec = 0.01)
	atom stop_sv = shared_create(0)
	atom tid = thread_create(routine_id("capture_pcm_worker_proc"), {cap, out_ch, stop_sv, block_frames, channels, interval_sec}, 0)
	if thread_start(tid) = 0 then
		shared_destroy(stop_sv)
		return 0
	end if
	return {tid, stop_sv}
end function

--**
-- **Threaded (`std/thread.e`)** — Signal a capture worker thread to stop, join it,
-- and destroy its stop flag.
--
-- Parameters:
-- - `worker`: `{tid, stop_sv}` handle returned by `capture_start_vu_worker()` or
--   `capture_start_pcm_worker()`.
public procedure capture_stop_worker(object worker)
	if atom(worker) or length(worker) < 2 then
		return
	end if
	atom tid = worker[1]
	atom stop_sv = worker[2]
	shared_set(stop_sv, 1)
	object ignored = thread_join(tid)
	shared_destroy(stop_sv)
end procedure
