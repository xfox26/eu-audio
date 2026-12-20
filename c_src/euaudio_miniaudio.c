/*
 * euaudio_miniaudio.c — Single translation unit for miniaudio + stb_vorbis integration.
 *
 * Defining STB_VORBIS_HEADER_ONLY and including stb_vorbis.c before
 * MINIAUDIO_IMPLEMENTATION enables miniaudio's official built-in
 * ma_decoding_backend_vtable for stb_vorbis (MA_HAS_VORBIS / ma_stbvorbis_*),
 * automatically wired into ma_decoder, ma_resource_manager, and ma_engine
 * (see [RISK-051]). The stb_vorbis implementation is compiled once as a
 * sibling object in euaudio_deps.
 */

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

/*
 * Expose miniaudio's built-in stb_vorbis ma_decoding_backend_vtable directly
 * so callers (ma_resource_manager / ma_decoder) reuse the official vtable
 * without reimplementing it (see [RISK-051]).
 */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
ma_decoding_backend_vtable *euaudio_internal_vorbis_vtable(void)
{
#ifdef MA_HAS_VORBIS
    return &g_ma_decoding_backend_vtable_stbvorbis;
#else
    return NULL;
#endif
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
int euaudio_internal_has_vorbis(void)
{
#ifdef MA_HAS_VORBIS
    return 1;
#else
    return 0;
#endif
}
