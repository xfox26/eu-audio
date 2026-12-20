#ifndef EUAUDIO_H
#define EUAUDIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(EUAUDIO_EXPORTS)
#    define EUAUDIO_API __declspec(dllexport)
#  else
#    define EUAUDIO_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define EUAUDIO_API __attribute__((visibility("default")))
#else
#  define EUAUDIO_API
#endif

/* Returns the eu-audio library version string (e.g. "0.1.0"). */
EUAUDIO_API const char *euaudio_version(void);

/* Returns the underlying miniaudio version string (e.g. "0.11.26"). */
EUAUDIO_API const char *euaudio_miniaudio_version(void);

/* Returns 1 if Ogg Vorbis decoding via stb_vorbis is compiled in, 0 otherwise. */
EUAUDIO_API int euaudio_has_vorbis(void);

#ifdef __cplusplus
}
#endif

#endif /* EUAUDIO_H */
