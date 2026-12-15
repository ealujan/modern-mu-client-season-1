#include "Assets/ArtSampling.h"

#include "Assets/TextureSets.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"

#include <gtest/gtest.h>

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>

// How the GUI samples the art a document draws as the ported 2D did: the game's texture sets say it by file.
namespace Client::Assets
{
namespace
{
using Data::Textures::Filter;
using Data::Textures::Sampling;
using Data::Textures::Wrap;

TEST(ArtSamplingTest, TheCreditsIllustrationsAndLogoAreLinearAndClamped)
{
    const std::optional<Sampling> illustration = SamplingOfArt("Interface/im1_1.jpg");
    const std::optional<Sampling> logo = SamplingOfArt("Interface/cr_mu_lo.tga");

    ASSERT_TRUE(illustration.has_value());
    ASSERT_TRUE(logo.has_value());
    EXPECT_EQ(illustration->filter, Filter::Linear);
    EXPECT_EQ(illustration->wrap, Wrap::Clamp);
    EXPECT_EQ(logo->filter, Filter::Linear);
    EXPECT_EQ(logo->wrap, Wrap::Clamp);
}

TEST(ArtSamplingTest, TheEscapeWindowsAndTheListsRepeatedArtRepeats)
{
    for (const char* file : {"Interface/op1_stone.jpg", "Interface/op1_back3.jpg", "Interface/op1_back4.jpg",
                             "Interface/server_ex02.jpg", "Interface/server_ex03.tga"})
    {
        const std::optional<Sampling> sampling = SamplingOfArt(file);
        ASSERT_TRUE(sampling.has_value()) << file;
        EXPECT_EQ(sampling->filter, Filter::Nearest) << file;
        EXPECT_EQ(sampling->wrap, Wrap::Repeat) << file;
    }
}

TEST(ArtSamplingTest, ASlashOrACaseDoesNotChangeTheFile)
{
    const std::optional<Sampling> sampling = SamplingOfArt("interface\\IM1_1.JPG");

    ASSERT_TRUE(sampling.has_value());
    EXPECT_EQ(sampling->filter, Filter::Linear);
}

TEST(ArtSamplingTest, ArtNoSetNamesHasNoSampling)
{
    EXPECT_FALSE(SamplingOfArt("Interface/not_in_any_set.tga").has_value());
    EXPECT_FALSE(SamplingOfArt("").has_value());
}

// The first set that names a file answers for it, so a file two sets name with another sampling would be drawn by one
// of them wrongly: no file of the Interface folder is named twice with different sampling.
TEST(ArtSamplingTest, NoInterfaceFileIsNamedWithTwoSamplings)
{
    std::map<std::string, Sampling> seen;
    const auto note = [&](std::span<const Data::Textures::TextureSetEntry> set)
    {
        for (const Data::Textures::TextureSetEntry& entry : set)
        {
            const std::string path(entry.path);
            if (!path.starts_with("Interface"))
                continue;
            const auto [at, added] = seen.emplace(path, entry.sampling);
            if (!added)
            {
                EXPECT_EQ(at->second.filter, entry.sampling.filter) << path;
                EXPECT_EQ(at->second.wrap, entry.sampling.wrap) << path;
            }
        }
    };
    note(DamageTextureSet);
    note(HudTextureSet);
    note(StartupSelectionTextureSet);
    note(GameTailTextureSet);
    note(LoginTextureSet);
    note(WindowTextureSet);
    note(LoadingTextureSet);
    note(SelectionTextureSet);
    note(WorldLoadingTextureSet);
    for (const auto& pair : CreditIllustrationSets)
        note(pair);
    EXPECT_GT(seen.size(), 100U);
}
} // namespace
} // namespace Client::Assets
