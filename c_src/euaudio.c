/*
 * euaudio.c — Phase 1 minimal shim exposing version and codec capability probes.
 * Full flat C ABI (engine, devices, sound, SPSC stream, capture) lands in Phase 2.
 */

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include "miniaudio.h"
#include "euaudio.h"

#define EUAUDIO_VERSION_STRING "0.1.0"

extern ma_decoding_backend_vtable *euaudio_internal_vorbis_vtable(void);
extern int euaudio_internal_has_vorbis(void);

EUAUDIO_API const char *euaudio_version(void)
{
    return EUAUDIO_VERSION_STRING;
}

EUAUDIO_API const char *euaudio_miniaudio_version(void)
{
    return ma_version_string();
}

EUAUDIO_API int euaudio_has_vorbis(void)
{
    return euaudio_internal_has_vorbis() && (euaudio_internal_vorbis_vtable() != NULL);
}
