#include "Assets/ArtSampling.h"

#include "Assets/TextureSets.h"
#include "Core/Ascii.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace Client::Assets
{
namespace
{
using Data::Textures::TextureSetEntry;

char Folded(char letter)
{
    return letter == '\\' ? '/' : Core::ToLowerAscii(letter);
}

// Windows' way: no difference of case or of slash.
bool SamePath(std::string_view left, std::string_view right)
{
    return std::ranges::equal(left, right, [](char one, char other) { return Folded(one) == Folded(other); });
}

std::optional<Data::Textures::Sampling> FindIn(std::span<const TextureSetEntry> set, std::string_view path)
{
    const auto found =
        std::ranges::find_if(set, [&](const TextureSetEntry& entry) { return SamePath(entry.path, path); });
    if (found == set.end())
    {
        return std::nullopt;
    }
    return found->sampling;
}
} // namespace

std::optional<Data::Textures::Sampling> SamplingOfArt(std::string_view dataPath)
{
    const std::array<std::span<const TextureSetEntry>, 15> sets{
        DamageTextureSet,     HudTextureSet,       CrywolfTextureSet,
        GlowTextureSet,       EffectTextureSet,    StartupSelectionTextureSet,
        FaunaJointTextureSet, GameTailTextureSet,  ClothTextureSet,
        LoginTextureSet,      WindowTextureSet,    SandTextureSet,
        LoadingTextureSet,    SelectionTextureSet, WorldLoadingTextureSet};
    for (const std::span<const TextureSetEntry> set : sets)
    {
        if (const auto sampling = FindIn(set, dataPath))
        {
            return sampling;
        }
    }
    for (const auto& pair : CreditIllustrationSets)
    {
        if (const auto sampling = FindIn(pair, dataPath))
        {
            return sampling;
        }
    }
    return std::nullopt;
}
} // namespace Client::Assets
