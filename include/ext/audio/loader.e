-- Shared-library loader and C ABI bindings for eu-audio.
-- Adapted from /home/doug/eu-ecosystem/LOADER_TEMPLATE.e.
-- Search order:
--   1. <eu_root>/lib/<name>   (Bundle zero-config, relative to executable)
--   2. $EUDIR/lib/<name>      (if EUDIR is set)
--   3. ./lib/<name>           (local repo / development checkout)
--   4. <name>                 (OS standard library search path)
--
-- Thread-safety note: never calls SetDllDirectoryW (global mutable state).

namespace euaudio_loader

include std/convert.e
include std/dll.e
include std/filesys.e
include std/machine.e
include std/os.e

-- Portable exact-width `size_t`, `uint64_t`, and `uintptr_t` across all 6 target
-- architectures and both Euphoria 4.1 / 4.2 `std/dll.e` versions ([EINS-011]).
ifdef BITS64 then
	public constant
		-- Exact 64-bit unsigned `size_t` (`std/dll.e`'s `C_SIZE_T` is 32-bit on Windows x64).
		EU_C_SIZE_T = C_POINTER,
		-- Exact 64-bit unsigned integer (avoids missing `C_ULONGLONG` on older 4.2 installs).
		EU_C_UINT64 = C_POINTER,
		-- Exact pointer-width opaque handle (`uintptr_t`).
		EU_C_HANDLE = C_POINTER
elsedef
	public constant
		-- Exact 32-bit unsigned `size_t`.
		EU_C_SIZE_T = C_UINT,
		-- Exact 64-bit integer on 32-bit platforms.
		EU_C_UINT64 = C_LONGLONG,
		-- Exact pointer-width opaque handle (`uintptr_t`).
		EU_C_HANDLE = C_UINT
end ifdef

-- Status and initialization constants matching `c_src/euaudio.h`.
public constant
	-- Operation completed successfully.
	EUAUDIO_OK               =  0,
	-- Generic / unspecified failure.
	EUAUDIO_ERR_GENERIC      = -1,
	-- Invalid argument or stale handle.
	EUAUDIO_ERR_INVALID_ARG  = -2,
	-- Global audio engine is not initialized.
	EUAUDIO_ERR_NOT_INIT     = -3,
	-- Memory allocation failure.
	EUAUDIO_ERR_NO_MEMORY    = -4,
	-- File I/O or audio decoding failure.
	EUAUDIO_ERR_IO           = -5,
	-- Audio backend / device initialization or operation failure.
	EUAUDIO_ERR_BACKEND      = -6,
	-- Use the headless `MA_BACKEND_NULL` backend (for CI, ASan, and TSan).
	EUAUDIO_FLAG_NULL_BACKEND = 1

function parent_dir(sequence path)
	integer n = length(path)
	while n > 0 and path[n] != '/' and path[n] != '\\' do
		n -= 1
	end while
	if n <= 1 then
		return ""
	end if
	return path[1 .. n - 1]
end function

function exe_eu_root()
	sequence cmd = command_line()
	if length(cmd) < 1 or length(cmd[1]) = 0 then
		return ""
	end if
	sequence bin_dir = parent_dir(cmd[1])
	if length(bin_dir) = 0 then
		return ""
	end if
	return parent_dir(bin_dir)
end function

function join_lib_path(sequence base, sequence lib_name)
	if length(base) = 0 then
		return lib_name
	end if
	if base[$] = '/' or base[$] = '\\' then
		return base & "lib" & SLASH & lib_name
	end if
	return base & SLASH & "lib" & SLASH & lib_name
end function

--**
-- Locate and open a shared library using the canonical zero-config Bundle search order
-- (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, then OS loader fallback).
-- Never calls `SetDllDirectoryW`.
public function load_ext_library(sequence candidates, sequence display_name)
	sequence roots = {}
	sequence eu_root = exe_eu_root()
	object env_eudir = getenv("EUDIR")

	if length(eu_root) > 0 then
		roots = append(roots, eu_root)
	end if
	if atom(env_eudir) = 0 and length(env_eudir) > 0 then
		roots = append(roots, env_eudir)
	end if
	roots = append(roots, ".")

	-- 1) Explicit <root>/lib/<candidate> paths
	for r = 1 to length(roots) do
		for i = 1 to length(candidates) do
			sequence full_path = join_lib_path(roots[r], candidates[i])
			if file_exists(full_path) then
				atom lib = open_dll(full_path)
				if lib != 0 then
					return lib
				end if
			end if
		end for
	end for

	-- 2) OS standard loader fallback
	for i = 1 to length(candidates) do
		atom lib = open_dll(candidates[i])
		if lib != 0 then
			return lib
		end if
	end for

	return 0
end function

--**
-- Apply the `'+'` `cdecl` prefix automatically on Windows 32-bit builds.
public function c_sym(sequence name)
	ifdef WINDOWS then
		ifdef BITS32 then
			return "+" & name
		end ifdef
	end ifdef
	return name
end function

-- Cached native library handle (`libeuaudio.so` / `euaudio.dll`).
public atom euaudio_dll = 0

--**
-- Lazily load and return the native `eu-audio` shared library handle.
-- Aborts with a clear diagnostic message if the library cannot be found.
public function get_euaudio_dll()
	if euaudio_dll != 0 then
		return euaudio_dll
	end if
	sequence candidates
	ifdef WINDOWS then
		candidates = {"euaudio.dll"}
	elsedef
		candidates = {"libeuaudio.so", "libeuaudio.so.0"}
	end ifdef
	euaudio_dll = load_ext_library(candidates, "eu-audio")
	if euaudio_dll = 0 then
		puts(2, "ERROR [eu-audio]: could not load shared library (expected lib/libeuaudio.so or lib/euaudio.dll).\n")
		abort(1)
	end if
	return euaudio_dll
end function

-- Bind a C function exported by `euaudio` using portable `cdecl` naming.
public function ea_bind_func(sequence name, sequence args, atom ret)
	atom lib = get_euaudio_dll()
	integer rid = define_c_func(lib, c_sym(name), args, ret)
	if rid = -1 then
		puts(2, "ERROR [eu-audio]: missing exported C function '" & name & "'.\n")
		abort(1)
	end if
	return rid
end function

-- Bind a C procedure exported by `euaudio` using portable `cdecl` naming.
public function ea_bind_proc(sequence name, sequence args)
	atom lib = get_euaudio_dll()
	integer rid = define_c_proc(lib, c_sym(name), args)
	if rid = -1 then
		puts(2, "ERROR [eu-audio]: missing exported C procedure '" & name & "'.\n")
		abort(1)
	end if
	return rid
end function

-- Safe C string read helper.
public function ea_c_str(atom ptr)
	if ptr = 0 then
		return ""
	end if
	return peek_string(ptr)
end function

-- Marshal a sequence of floats into a newly allocated C `float*` buffer.
public function ea_alloc_f32(sequence samples)
	integer n = length(samples)
	if n = 0 then
		return 0
	end if
	atom buf = allocate(n * 4)
	for i = 1 to n do
		poke(buf + (i - 1) * 4, atom_to_float32(samples[i]))
	end for
	return buf
end function

-- Read `count` IEEE-754 `float` values from `ptr` into a Euphoria sequence.
public function ea_peek_f32(atom ptr, integer count)
	if ptr = 0 or count <= 0 then
		return {}
	end if
	sequence out = repeat(0.0, count)
	for i = 1 to count do
		out[i] = float32_to_atom(peek({ptr + (i - 1) * 4, 4}))
	end for
	return out
end function

-- Marshal a sequence of signed 16-bit integers into a newly allocated C `int16_t*` buffer.
public function ea_alloc_s16(sequence samples)
	integer n = length(samples)
	if n = 0 then
		return 0
	end if
	atom buf = allocate(n * 2)
	for i = 1 to n do
		integer v = floor(samples[i])
		if v < -32768 then
			v = -32768
		elsif v > 32767 then
			v = 32767
		end if
		poke2(buf + (i - 1) * 2, v)
	end for
	return buf
end function

-- ---- C routine IDs (bound lazily on first module import) ----

public constant
	-- Metadata & diagnostics
	EA_VERSION                 = ea_bind_func("euaudio_version", {}, C_POINTER),
	EA_MINIAUDIO_VERSION       = ea_bind_func("euaudio_miniaudio_version", {}, C_POINTER),
	EA_HAS_VORBIS              = ea_bind_func("euaudio_has_vorbis", {}, C_INT),
	EA_LAST_ERROR              = ea_bind_func("euaudio_last_error", {}, C_POINTER),

	-- Engine lifecycle & devices
	EA_INIT                    = ea_bind_func("euaudio_init", {C_INT, C_INT, C_UINT}, C_INT),
	EA_IS_INITIALIZED          = ea_bind_func("euaudio_is_initialized", {}, C_INT),
	EA_SAMPLE_RATE             = ea_bind_func("euaudio_sample_rate", {}, C_INT),
	EA_CHANNELS                = ea_bind_func("euaudio_channels", {}, C_INT),
	EA_SHUTDOWN                = ea_bind_proc("euaudio_shutdown", {}),
	EA_SET_MASTER_VOLUME       = ea_bind_func("euaudio_set_master_volume", {C_FLOAT}, C_INT),
	EA_GET_MASTER_VOLUME       = ea_bind_func("euaudio_get_master_volume", {}, C_FLOAT),
	EA_PLAYBACK_DEVICE_COUNT   = ea_bind_func("euaudio_playback_device_count", {}, C_INT),
	EA_PLAYBACK_DEVICE_NAME    = ea_bind_func("euaudio_playback_device_name", {C_INT}, C_POINTER),
	EA_CAPTURE_DEVICE_COUNT    = ea_bind_func("euaudio_capture_device_count", {}, C_INT),
	EA_CAPTURE_DEVICE_NAME     = ea_bind_func("euaudio_capture_device_name", {C_INT}, C_POINTER),

	-- High-level sounds
	EA_PLAY_ONESHOT            = ea_bind_func("euaudio_play_oneshot", {C_POINTER}, C_INT),
	EA_SOUND_LOAD              = ea_bind_func("euaudio_sound_load", {C_POINTER}, EU_C_HANDLE),
	EA_SOUND_LOAD_MEMORY       = ea_bind_func("euaudio_sound_load_memory", {C_POINTER, EU_C_SIZE_T}, EU_C_HANDLE),
	EA_SOUND_LOAD_PCM_F32      = ea_bind_func("euaudio_sound_load_pcm_f32", {C_POINTER, EU_C_SIZE_T, C_INT, C_INT}, EU_C_HANDLE),
	EA_SOUND_LOAD_PCM_S16      = ea_bind_func("euaudio_sound_load_pcm_s16", {C_POINTER, EU_C_SIZE_T, C_INT, C_INT}, EU_C_HANDLE),
	EA_SOUND_START             = ea_bind_func("euaudio_sound_start", {EU_C_HANDLE}, C_INT),
	EA_SOUND_STOP              = ea_bind_func("euaudio_sound_stop", {EU_C_HANDLE}, C_INT),
	EA_SOUND_PAUSE             = ea_bind_func("euaudio_sound_pause", {EU_C_HANDLE}, C_INT),
	EA_SOUND_SEEK_SECONDS      = ea_bind_func("euaudio_sound_seek_seconds", {EU_C_HANDLE, C_DOUBLE}, C_INT),
	EA_SOUND_IS_PLAYING        = ea_bind_func("euaudio_sound_is_playing", {EU_C_HANDLE}, C_INT),
	EA_SOUND_AT_END            = ea_bind_func("euaudio_sound_at_end", {EU_C_HANDLE}, C_INT),
	EA_SOUND_SET_VOLUME        = ea_bind_func("euaudio_sound_set_volume", {EU_C_HANDLE, C_FLOAT}, C_INT),
	EA_SOUND_GET_VOLUME        = ea_bind_func("euaudio_sound_get_volume", {EU_C_HANDLE}, C_FLOAT),
	EA_SOUND_SET_PITCH         = ea_bind_func("euaudio_sound_set_pitch", {EU_C_HANDLE, C_FLOAT}, C_INT),
	EA_SOUND_GET_PITCH         = ea_bind_func("euaudio_sound_get_pitch", {EU_C_HANDLE}, C_FLOAT),
	EA_SOUND_SET_PAN           = ea_bind_func("euaudio_sound_set_pan", {EU_C_HANDLE, C_FLOAT}, C_INT),
	EA_SOUND_GET_PAN           = ea_bind_func("euaudio_sound_get_pan", {EU_C_HANDLE}, C_FLOAT),
	EA_SOUND_SET_LOOPING       = ea_bind_func("euaudio_sound_set_looping", {EU_C_HANDLE, C_INT}, C_INT),
	EA_SOUND_IS_LOOPING        = ea_bind_func("euaudio_sound_is_looping", {EU_C_HANDLE}, C_INT),
	EA_SOUND_FADE              = ea_bind_func("euaudio_sound_fade", {EU_C_HANDLE, C_FLOAT, C_FLOAT, EU_C_UINT64}, C_INT),
	EA_SOUND_GET_LEN_SECONDS   = ea_bind_func("euaudio_sound_get_length_seconds", {EU_C_HANDLE}, C_DOUBLE),
	EA_SOUND_GET_CUR_SECONDS   = ea_bind_func("euaudio_sound_get_cursor_seconds", {EU_C_HANDLE}, C_DOUBLE),
	EA_SOUND_DESTROY           = ea_bind_proc("euaudio_sound_destroy", {EU_C_HANDLE}),

	-- SPSC streaming
	EA_STREAM_CREATE           = ea_bind_func("euaudio_stream_create", {C_INT, C_INT, C_UINT}, EU_C_HANDLE),
	EA_STREAM_WRITE_F32        = ea_bind_func("euaudio_stream_write_f32", {EU_C_HANDLE, C_POINTER, C_UINT}, C_INT),
	EA_STREAM_AVAILABLE_WRITE  = ea_bind_func("euaudio_stream_available_write", {EU_C_HANDLE}, C_INT),
	EA_STREAM_SET_VOLUME       = ea_bind_func("euaudio_stream_set_volume", {EU_C_HANDLE, C_FLOAT}, C_INT),
	EA_STREAM_GET_VOLUME       = ea_bind_func("euaudio_stream_get_volume", {EU_C_HANDLE}, C_FLOAT),
	EA_STREAM_DESTROY          = ea_bind_proc("euaudio_stream_destroy", {EU_C_HANDLE}),

	-- SPSC capture
	EA_CAPTURE_START           = ea_bind_func("euaudio_capture_start", {C_INT, C_INT, C_UINT, C_INT}, EU_C_HANDLE),
	EA_CAPTURE_READ_F32        = ea_bind_func("euaudio_capture_read_f32", {EU_C_HANDLE, C_POINTER, C_UINT}, C_INT),
	EA_CAPTURE_AVAILABLE_READ  = ea_bind_func("euaudio_capture_available_read", {EU_C_HANDLE}, C_INT),
	EA_CAPTURE_STOP            = ea_bind_proc("euaudio_capture_stop", {EU_C_HANDLE})
