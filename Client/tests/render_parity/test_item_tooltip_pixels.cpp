#include "Core/PixelSize.h"
#include "support/GuiParity.h"
#include "support/ItemTooltipScenes.h"
#include "support/TooltipDocuments.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <vector>

// The item's, repair's, pets' and sale's tooltips drawn by season1's document are the ported ones, pixel for pixel:
// every recorded state (data/tooltips/items-quads.txt) on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
class ItemTooltipPixelsTest : public TooltipPixels
{
protected:
    void ExpectTheTooltipsOn(Core::PixelSize screen)
    {
        const std::vector<RecordedCase> ported =
            ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / "items-quads.txt");
        ExpectTheSamePixels(screen, ItemTooltipStates(), ported, DrawTheStage);
    }
};

TEST_F(ItemTooltipPixelsTest, TheDocumentDrawsTheItemTooltipsAt1024x768)
{
    ExpectTheTooltipsOn({1024, 768});
}

TEST_F(ItemTooltipPixelsTest, TheDocumentDrawsTheItemTooltipsAt1920x1080)
{
    ExpectTheTooltipsOn({1920, 1080});
}
} // namespace
} // namespace Client::Tests
