#include "Render/ModelDrawSwitches.h"

#include "Render/ModelBatch.h"
#include "Render/TextureEnvMode.h"

#include <gtest/gtest.h>

#include <array>
#include <optional>

// What a Draw command sets, with ModelBlend's legacy profile where the state leaves an axis unset.
namespace
{
using Client::Render::ModelBlend;
using Client::Render::ModelDrawCommand;
using Client::Render::ModelDrawSwitches;
using Client::Render::SwitchesOf;
using Client::Render::TextureEnvMode;

struct Profile
{
    ModelBlend blend;
    bool cull;
    bool depthWrite;
    bool alphaTest;
};

constexpr std::array Profiles{Profile{ModelBlend::Opaque, true, true, false},
                              Profile{ModelBlend::Alpha, false, true, true},
                              Profile{ModelBlend::Additive, false, false, false},
                              Profile{ModelBlend::Shadow, true, false, false},
                              Profile{ModelBlend::BlendedShadow, false, false, false},
                              Profile{ModelBlend::Subtractive, false, false, false},
                              Profile{ModelBlend::InverseColorAdditive, false, false, false},
                              Profile{ModelBlend::Multiplicative, false, false, false}};

ModelDrawCommand CommandOf(ModelBlend blend)
{
    ModelDrawCommand command;
    command.state.blend = blend;
    return command;
}
} // namespace

TEST(ModelDrawSwitchesTest, FollowsEachBlendsLegacyProfile)
{
    for (const Profile& profile : Profiles)
    {
        const ModelDrawSwitches switches = SwitchesOf(CommandOf(profile.blend));
        const int blend = static_cast<int>(profile.blend);
        EXPECT_EQ(switches.cull, profile.cull) << blend;
        EXPECT_EQ(switches.depthWrite, profile.depthWrite) << blend;
        EXPECT_EQ(switches.alphaTest, profile.alphaTest) << blend;
        EXPECT_TRUE(switches.depthTest) << blend;
        EXPECT_TRUE(switches.texture2d) << blend;
        EXPECT_FALSE(switches.textureAdd) << blend;
    }
}

TEST(ModelDrawSwitchesTest, TakesTheStatesOwnAxes)
{
    for (const Profile& profile : Profiles)
    {
        ModelDrawCommand command = CommandOf(profile.blend);
        command.state.cullEnabled = !profile.cull;
        command.state.depthWrite = !profile.depthWrite;
        command.state.alphaTest = !profile.alphaTest;
        command.state.texture2d = false;
        command.state.depthTest = false;
        command.textureEnv = TextureEnvMode::Add;
        const ModelDrawSwitches switches = SwitchesOf(command);
        const int blend = static_cast<int>(profile.blend);
        EXPECT_EQ(switches.cull, !profile.cull) << blend;
        EXPECT_EQ(switches.depthWrite, !profile.depthWrite) << blend;
        EXPECT_EQ(switches.alphaTest, !profile.alphaTest) << blend;
        EXPECT_FALSE(switches.texture2d) << blend;
        EXPECT_FALSE(switches.depthTest) << blend;
        EXPECT_TRUE(switches.textureAdd) << blend;
    }
}
