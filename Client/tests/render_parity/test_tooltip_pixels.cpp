#include "Core/PixelSize.h"
#include "Ui/TooltipView.h"
#include "support/GuiParity.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <vector>

// The tooltips' box drawn by season1's documents is the ported one, pixel for pixel: every recorded box state
// (data/tooltips/box-quads.txt) on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
class TooltipBoxPixelsTest : public TooltipPixels
{
protected:
    void ExpectTheBoxesOn(Core::PixelSize screen)
    {
        const std::vector<TooltipState> states = BoxStates();
        const std::vector<RecordedCase> ported =
            ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / "box-quads.txt");
        ExpectTheSamePixels(screen, states, ported, PutTheBoxOf(Ui::TooltipSource::Item));
    }
};

TEST_F(TooltipBoxPixelsTest, TheDocumentsDrawTheBoxesAt1024x768)
{
    ExpectTheBoxesOn({1024, 768});
}

TEST_F(TooltipBoxPixelsTest, TheDocumentsDrawTheBoxesAt1920x1080)
{
    ExpectTheBoxesOn({1920, 1080});
}
} // namespace
} // namespace Client::Tests
