#include "App/GameVersion.h"

#include <cstdint>
#include <format>
#include <string>

namespace Client::App
{
namespace
{
// 0x6c7f84.
constexpr char FirstLetter = 'a';
constexpr std::uint16_t LastLetterBuild = 0x1a;
// 0x4b91f4 and 0x4b91f6.
constexpr std::uint8_t BeyondLettersOffset = 0x26;
constexpr char BeyondLettersMark = '+';
} // namespace

std::string LoginVersionOf(FileVersion version)
{
    std::string text = std::format("{}.{:02}", version.major, version.minor);
    if (version.build == 0)
    {
        return text;
    }
    if (version.build <= LastLetterBuild)
    {
        text.push_back(static_cast<char>(FirstLetter + version.build - 1));
        return text;
    }
    // On AL alone, and the strcat stops at a 0.
    const auto byte = static_cast<std::uint8_t>(static_cast<std::uint8_t>(version.build) + BeyondLettersOffset);
    if (byte != 0)
    {
        text.push_back(static_cast<char>(byte));
        text.push_back(BeyondLettersMark);
    }
    return text;
}
} // namespace Client::App
