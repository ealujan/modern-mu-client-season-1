// The one translation unit that compiles miniaudio, stb_vorbis and the reverb node of miniaudio's extras (ADR 0037).
// They are single-file libraries: miniaudio decodes Ogg Vorbis through stb_vorbis, whose declarations go first and its
// implementation after. CMake builds this file without the precompiled header, and their headers come in as system
// ones, which keeps their warnings out. MSVC still reports what its optimizer finds in their functions (C4701 in
// stb_vorbis), so those warnings are off here: the code is not ours.

// NOLINTBEGIN
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4701 4702 4703)
#endif

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // IWYU pragma: keep

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h> // IWYU pragma: keep

#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // IWYU pragma: keep

// The reverb node of miniaudio's extras, with verblib inside.
#include <extras/nodes/ma_reverb_node/ma_reverb_node.c> // IWYU pragma: keep

#ifdef _MSC_VER
#pragma warning(pop)
#endif
// NOLINTEND
