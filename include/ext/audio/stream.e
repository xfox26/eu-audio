--**
-- **Layer 2 (Complete) + Threaded (`std/thread.e`) — Real-Time PCM Streaming**
-- (re-exported by `ext/audio/audio.e`).
--
-- Backed by a lock-free SPSC `ma_pcm_rb` ring buffer (`[RISK-050]`). The audio
-- callback drains the buffer without locks or allocations (emitting silence on
-- underrun), while `stream_write_f32()` protects the producer side with an internal
-- mutex outside the audio thread.
--
-- For cleanest real-time synthesis, use `stream_start_worker()` to dedicate a single
-- producer OS thread fed by a `std/thread.e` channel.

namespace euaudio_stream

include std/dll.e
include std/machine.e
include std/thread.e
include ext/audio/loader.e

--**
-- Create a streaming 32-bit float PCM output backed by a lock-free SPSC ring buffer.
-- The stream starts playing immediately (emitting silence until samples are written).
--
-- Parameters:
-- - `sample_rate`: sample rate in Hz (`0` matches the active engine sample rate).
-- - `channels`: channel count (`0` matches the active engine channel count).
-- - `buffer_frames`: ring buffer capacity in PCM frames (`0` uses ~100 ms default).
--
-- Returns:
-- Non-zero stream handle on success, or `0` on failure (check `audio_last_error()`).
public function stream_create(integer sample_rate = 0, integer channels = 0, integer buffer_frames = 0)
	return c_func(EA_STREAM_CREATE, {sample_rate, channels, buffer_frames})
end function

--**
-- Write interleaved 32-bit float PCM samples into the stream ring buffer.
-- Multiple OS threads may call this concurrently because the producer side is
-- mutex-protected outside the real-time audio callback (`[RISK-050]`).
--
-- Parameters:
-- - `st`: stream handle returned by `stream_create()`.
-- - `samples`: flat sequence of interleaved float samples in `[-1.0, 1.0]`.
-- - `channels`: channel count (`0` matches the active engine channel count).
--
-- Returns:
-- Number of PCM frames actually written (`>= 0`), or a negative error code.
public function stream_write_f32(atom st, sequence samples, integer channels = 0)
	if channels <= 0 then
		channels = c_func(EA_CHANNELS, {})
	end if
	if channels <= 0 or length(samples) < channels then
		return 0
	end if
	integer frames = floor(length(samples) / channels)
	if frames <= 0 then
		return 0
	end if
	atom buf = ea_alloc_f32(samples[1 .. frames * channels])
	integer written = c_func(EA_STREAM_WRITE_F32, {st, buf, frames})
	free(buf)
	return written
end function

--**
-- Query the number of PCM frames currently writable into `st` without blocking.
--
-- Parameters:
-- - `st`: stream handle returned by `stream_create()`.
--
-- Returns:
-- Available write space in PCM frames (`>= 0`), or a negative error code on invalid handle.
public function stream_available_write(atom st)
	return c_func(EA_STREAM_AVAILABLE_WRITE, {st})
end function

--**
-- Set the linear volume multiplier of stream `st`. Values below `0.0` are clamped to `0.0`.
--
-- Parameters:
-- - `st`: stream handle returned by `stream_create()`.
-- - `volume`: linear gain (`0.0` = silence, `1.0` = unity).
--
-- Returns:
-- `EUAUDIO_OK` (`0`) on success, or a negative error code.
public function stream_set_volume(atom st, atom volume)
	return c_func(EA_STREAM_SET_VOLUME, {st, volume})
end function

--**
-- Get the current linear volume multiplier of stream `st`.
--
-- Parameters:
-- - `st`: stream handle returned by `stream_create()`.
--
-- Returns:
-- Linear gain value (`0.0` for invalid/stale handles).
public function stream_get_volume(atom st)
	return c_func(EA_STREAM_GET_VOLUME, {st})
end function

--**
-- Stop and destroy a stream handle, releasing its ring buffer and native resources.
-- Always stop any associated `stream_start_worker()` thread before calling this.
-- Safe to call twice or with a stale/zero handle.
--
-- Parameters:
-- - `st`: stream handle returned by `stream_create()`.
public procedure stream_close(atom st)
	c_proc(EA_STREAM_DESTROY, {st})
end procedure

function stream_worker_proc(atom st, atom ch, atom stop_sv, integer channels, atom poll_sec)
	while shared_get(stop_sv) = 0 do
		sequence msg = chan_recv(ch)
		if msg[1] = CHAN_CLOSED then
			exit
		elsif msg[1] = CHAN_OK and sequence(msg[2]) then
			sequence chunk = msg[2]
			integer ch_count = channels
			if ch_count <= 0 then
				ch_count = c_func(EA_CHANNELS, {})
			end if
			if ch_count > 0 and length(chunk) >= ch_count then
				integer total_frames = floor(length(chunk) / ch_count)
				integer pos = 1
				while pos <= total_frames and shared_get(stop_sv) = 0 do
					sequence slice = chunk[(pos - 1) * ch_count + 1 .. total_frames * ch_count]
					integer w = stream_write_f32(st, slice, ch_count)
					if w < 0 then
						exit
					elsif w = 0 then
						thread_sleep(poll_sec)
					else
						pos += w
					end if
				end while
			end if
		end if
	end while
	return 0
end function

--**
-- **Threaded (`std/thread.e`)** — Start a dedicated single-producer OS worker thread
-- that reads float PCM chunks from channel `ch` and feeds them into stream `st` with
-- automatic backpressure when the ring buffer is full.
--
-- Parameters:
-- - `st`: stream handle created with `stream_create()`.
-- - `ch`: `std/thread.e` channel carrying flat interleaved float PCM sequences.
-- - `channels`: channel count (`0` matches the active engine channel count).
-- - `poll_sec`: sleep interval when the stream ring buffer is full (default `0.005` s).
--
-- Returns:
-- A worker handle `{tid, stop_sv}` to pass to `stream_stop_worker()`, or `0` on failure.
public function stream_start_worker(atom st, atom ch, integer channels = 0, atom poll_sec = 0.005)
	atom stop_sv = shared_create(0)
	atom tid = thread_create(routine_id("stream_worker_proc"), {st, ch, stop_sv, channels, poll_sec}, 0)
	if thread_start(tid) = 0 then
		shared_destroy(stop_sv)
		return 0
	end if
	return {tid, stop_sv}
end function

--**
-- **Threaded (`std/thread.e`)** — Signal a worker created by `stream_start_worker()`
-- to stop, join its OS thread, and destroy its stop flag. Close the input channel
-- first if the worker may be blocked in `chan_recv()`.
--
-- Parameters:
-- - `worker`: `{tid, stop_sv}` handle returned by `stream_start_worker()`.
public procedure stream_stop_worker(object worker)
	if atom(worker) or length(worker) < 2 then
		return
	end if
	atom tid = worker[1]
	atom stop_sv = worker[2]
	shared_set(stop_sv, 1)
	object ignored = thread_join(tid)
	shared_destroy(stop_sv)
end procedure
