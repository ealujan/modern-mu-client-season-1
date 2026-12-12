// The one translation unit that compiles miniaudio and stb_vorbis (ADR 0037). Both are single-file libraries:
// miniaudio decodes Ogg Vorbis through stb_vorbis, whose declarations go first and its implementation after.
// CMake builds this file without the precompiled header and without warnings, since the code is not ours.

// NOLINTBEGIN
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // IWYU pragma: keep

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h> // IWYU pragma: keep

#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // IWYU pragma: keep
// NOLINTEND
