#include "Core/PixelSize.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/SkillTooltipScenes.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <string_view>
#include <vector>

// The skill's, raven order's, siege's, status icon's and sets' documents against their recorded ported quads
// (data/tooltips/skills-quads.txt), in pixels on OpenGL and on SDL GPU (tooltips Task 5). The states come in one batch
// per stage that draws them, so that no case takes too long.
namespace
{
using Client::Tests::TooltipScene;
using Client::Tests::TooltipState;

std::filesystem::path QuadsFile()
{
    return Client::Tests::RecordedDataDir() / "tooltips" / "skills-quads.txt";
}

enum class Stage
{
    Tooltips,
    Hud,
    SetLabel,
};

Stage StageOf(const TooltipState& state)
{
    if (Client::Tests::IsDrawnInTheHud(state))
        return Stage::Hud;
    return state.name.starts_with("cartel-") ? Stage::SetLabel : Stage::Tooltips;
}

void DrawTheStage(Stage stage, TooltipScene& scene)
{
    if (stage == Stage::Tooltips)
        Client::Tests::DrawTheTooltipsStage(scene);
    else if (stage == Stage::SetLabel)
        Client::Tests::DrawTheSetLabelStage(scene);
    else
    {
        // The recording holds only what the tooltip added to the HUD: the HUD's own quads go.
        Client::Tests::DrawTheHudStage(scene);
        scene.sprites.Begin(scene.sprites.PixelScreen());
    }
}

class SkillTooltipPixelsTest : public Client::Tests::TooltipPixels
{
protected:
    void ExpectTheStage(Stage stage, Client::Core::PixelSize screen)
    {
        std::vector<TooltipState> states;
        for (const TooltipState& state : Client::Tests::SkillTooltipStates())
        {
            if (StageOf(state) == stage)
                states.push_back(state);
        }
        ASSERT_FALSE(states.empty());
        ExpectTheSamePixels(screen, states, Client::Tests::ReadRecordedCases(QuadsFile()),
                            [stage](TooltipScene& scene) { DrawTheStage(stage, scene); });
    }
};

TEST_F(SkillTooltipPixelsTest, TheTooltipsStageAtXga)
{
    ExpectTheStage(Stage::Tooltips, {1024, 768});
}

TEST_F(SkillTooltipPixelsTest, TheTooltipsStageAtFullHd)
{
    ExpectTheStage(Stage::Tooltips, {1920, 1080});
}

TEST_F(SkillTooltipPixelsTest, TheHudAtXga)
{
    ExpectTheStage(Stage::Hud, {1024, 768});
}

TEST_F(SkillTooltipPixelsTest, TheHudAtFullHd)
{
    ExpectTheStage(Stage::Hud, {1920, 1080});
}

TEST_F(SkillTooltipPixelsTest, TheSetLabelAtXga)
{
    ExpectTheStage(Stage::SetLabel, {1024, 768});
}

TEST_F(SkillTooltipPixelsTest, TheSetLabelAtFullHd)
{
    ExpectTheStage(Stage::SetLabel, {1920, 1080});
}
} // namespace
