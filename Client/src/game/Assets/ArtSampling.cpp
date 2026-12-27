#include "Assets/ArtSampling.h"

#include "Assets/TextureSets.h"
#include "Core/Ascii.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "Terrain/WorldTerrain.h"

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

std::optional<Data::Textures::Sampling> FindIn(std::span<const TextureSetEntry> set, std::string_view path)
{
    const auto found =
        std::ranges::find_if(set, [&](const TextureSetEntry& entry) { return SameArtPath(entry.path, path); });
    if (found == set.end())
    {
        return std::nullopt;
    }
    return found->sampling;
}
} // namespace

bool SameArtPath(std::string_view left, std::string_view right)
{
    return std::ranges::equal(left, right, [](char one, char other) { return Folded(one) == Folded(other); });
}

std::span<const std::span<const TextureSetEntry>> ArtSamplingSets()
{
    static const std::array<std::span<const TextureSetEntry>, 17 + CreditIllustrationSets.size()> sets = []
    {
        std::array<std::span<const TextureSetEntry>, 17 + CreditIllustrationSets.size()> all{
            DamageTextureSet,
            HudTextureSet,
            CrywolfTextureSet,
            GlowTextureSet,
            EffectTextureSet,
            StartupSelectionTextureSet,
            FaunaJointTextureSet,
            GameTailTextureSet,
            ClothTextureSet,
            LoginTextureSet,
            WindowTextureSet,
            SandTextureSet,
            LoadingTextureSet,
            SelectionTextureSet,
            WorldLoadingTextureSet,
            MapBannerTextureSet,
            Terrain::SiegeMapTextureSet};
        std::ranges::copy(CreditIllustrationSets, all.begin() + 17);
        return all;
    }();
    return sets;
}

std::optional<Data::Textures::Sampling> SamplingOfArt(std::string_view dataPath)
{
    for (const std::span<const TextureSetEntry> set : ArtSamplingSets())
    {
        if (const auto sampling = FindIn(set, dataPath))
        {
            return sampling;
        }
    }
    return std::nullopt;
}
} // namespace Client::Assets
