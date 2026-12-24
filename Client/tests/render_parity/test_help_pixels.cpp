#include "Core/PixelSize.h"
#include "support/GuiParity.h"
#include "support/HelpScenes.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <vector>

// The help overlays drawn by season1's document are the ported boxes, pixel for pixel: every recorded state
// (data/tooltips/helps-quads.txt) on OpenGL and on SDL GPU. A portrait's icon stays in the ported 2D, so it is left out
// of both pictures.
namespace Client::Tests
{
namespace
{
// The recorded boxes: without the quads of art, a portrait's icon.
std::vector<RecordedCase> RecordedHelpBoxes()
{
    std::vector<RecordedCase> cases =
        ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / "helps-quads.txt");
    for (RecordedCase& one : cases)
        std::erase_if(one.vertices, [](const DrawnVertex& vertex)
                      { return !vertex.texture.empty() && !vertex.texture.starts_with("text "); });
    return cases;
}

class HelpPixelsTest : public TooltipPixels
{
protected:
    // All of `states` on one pair of targets. The fixture has one draw for them all, so each state's prepare says which
    // it is; what the state leaves in the batch is not in the recorded boxes and is dropped.
    void ExpectTheHelpsOn(Core::PixelSize screen, std::vector<TooltipState> states)
    {
        std::function<void(TooltipScene&)> current;
        for (TooltipState& state : states)
            state.prepare = [&current, prepare = state.prepare, draw = state.draw](TooltipScene& scene)
            {
                current = draw;
                prepare(scene);
            };
        ExpectTheSamePixels(screen, states, RecordedHelpBoxes(),
                            [&current](TooltipScene& scene)
                            {
                                current(scene);
                                scene.sprites.Begin(scene.sprites.Screen());
                            });
    }
};

TEST_F(HelpPixelsTest, TheFunctionHelpsAt1024x768)
{
    ExpectTheHelpsOn({1024, 768}, FunctionHelpStates());
}

TEST_F(HelpPixelsTest, TheFunctionHelpsAt1920x1080)
{
    ExpectTheHelpsOn({1920, 1080}, FunctionHelpStates());
}

TEST_F(HelpPixelsTest, TheItemHelpsAt1024x768)
{
    ExpectTheHelpsOn({1024, 768}, ItemHelpStates());
}

TEST_F(HelpPixelsTest, TheItemHelpsAt1920x1080)
{
    ExpectTheHelpsOn({1920, 1080}, ItemHelpStates());
}

TEST_F(HelpPixelsTest, TheItemHelpsOnTheOtherScreens)
{
    for (const Core::PixelSize screen : HelpLayoutScreens)
    {
        ExpectTheHelpsOn(screen, HelpLayoutStates());
        if (IsSkipped() || HasFatalFailure())
            return;
    }
}

TEST_F(HelpPixelsTest, ThePortraitsHelpsAt1024x768)
{
    ExpectTheHelpsOn({1024, 768}, PortraitStates());
}

TEST_F(HelpPixelsTest, ThePortraitsHelpsAt1920x1080)
{
    ExpectTheHelpsOn({1920, 1080}, PortraitStates());
}
} // namespace
} // namespace Client::Tests
