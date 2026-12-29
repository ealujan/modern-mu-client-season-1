#include "Assets/ArtSampling.h"

#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"

#include <gtest/gtest.h>

#include <optional>
#include <span>
#include <vector>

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

// Its model loads them, and not a set: 0x60d5f0 gives them GL_LINEAR and GL_REPEAT.
TEST(ArtSamplingTest, TheLoginsLogoIsLinearAndRepeats)
{
    for (const char* file : {"Logo/logo.jpg", "Logo/logo2.jpg"})
    {
        const std::optional<Sampling> sampling = SamplingOfArt(file);
        ASSERT_TRUE(sampling.has_value()) << file;
        EXPECT_EQ(sampling->filter, Filter::Linear) << file;
        EXPECT_EQ(sampling->wrap, Wrap::Repeat) << file;
    }
}

TEST(ArtSamplingTest, ArtNoSetNamesHasNoSampling)
{
    EXPECT_FALSE(SamplingOfArt("Interface/not_in_any_set.tga").has_value());
    EXPECT_FALSE(SamplingOfArt("").has_value());
}

// The first set that names a file answers for it, so a file two sets name with another sampling would be drawn by one
// of them wrongly: no file of the Interface folder is named twice with different sampling, in any set SamplingOfArt
// consults (the same list), with its paths compared as it compares them.
TEST(ArtSamplingTest, NoInterfaceFileIsNamedWithTwoSamplings)
{
    std::vector<Data::Textures::TextureSetEntry> seen;
    for (const std::span<const Data::Textures::TextureSetEntry> set : ArtSamplingSets())
    {
        for (const Data::Textures::TextureSetEntry& entry : set)
        {
            if (!SameArtPath(entry.path.substr(0, 9), "Interface"))
                continue;
            for (const Data::Textures::TextureSetEntry& before : seen)
            {
                if (SameArtPath(before.path, entry.path))
                {
                    EXPECT_EQ(before.sampling.filter, entry.sampling.filter) << entry.path;
                    EXPECT_EQ(before.sampling.wrap, entry.sampling.wrap) << entry.path;
                }
            }
            seen.push_back(entry);
        }
    }
    EXPECT_GT(seen.size(), 100U);
}
} // namespace
} // namespace Client::Assets
