#pragma once

#include <cstdint>
#include <string>

// The version the login draws in its text 456 (0x57630ac, 02 § Del launcher al juego). WinMain's options reader
// (0x4b90a0) builds it from the VERSIONINFO of the game's own executable (0x4aece0). MuRet builds it from that of the
// main.exe it ports, so its login says what the original's says; MuRet's own version is the one of --version.
namespace Client::App
{
// A VS_FIXEDFILEINFO's file version as 0x4aece0 gives it: the high and low words of dwFileVersionMS and then those of
// dwFileVersionLS.
struct FileVersion
{
    std::uint16_t major = 0;
    std::uint16_t minor = 0;
    std::uint16_t build = 0;
    std::uint16_t revision = 0;
};

// main.exe c32bbd5f's.
inline constexpr FileVersion MainExeFileVersion{.major = 1, .minor = 2, .build = 9, .revision = 0};

// 0x4b91ad..0x4b9271: "%d.%02d" with the first two and, with the third above 0, a letter: 'a' plus the third less 1
// up to 26 and, above, the byte of the third plus 0x26 followed by a '+'. The fourth is not read.
[[nodiscard]] std::string LoginVersionOf(FileVersion version);
} // namespace Client::App
