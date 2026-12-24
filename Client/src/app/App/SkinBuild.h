#pragma once

// Whether this build reads the interface's skins from the repository's folder and has the skin tools (MU_SKIN_FOLDER,
// spec 2026-12-12 § 5), or carries them inside the executable (§ 6). Client/CMakeLists.txt defines it on ClientLib.
#ifndef MU_SKIN_FOLDER
#error "MU_SKIN_FOLDER comes from Client/CMakeLists.txt"
#endif

namespace Client::App
{
inline constexpr bool SkinFolderBuild = MU_SKIN_FOLDER != 0;
} // namespace Client::App
