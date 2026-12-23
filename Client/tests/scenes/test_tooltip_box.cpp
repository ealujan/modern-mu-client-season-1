#include "Core/PixelSize.h"
#include "support/GuiParity.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// The box of every tooltip (0x5af090), recorded before its view (tooltips Task 1) and drawn again from the view.
namespace
{
using Client::Tests::RecordedCase;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

constexpr std::string_view QuadsHeader =
    "tooltips Task 1, Step 1: the quads of each box state of support/TooltipScenes.h at 1024 x 768 and 1920 x 1080,\n"
    "as 0x5af090 drew them before it had a view (Tooltips/GameTooltips.cpp), with the batch's hand-off after each.";

constexpr std::string_view AfterHeader =
    "tooltips Task 1, Step 1: per box state and size, what 0x5af090 left besides its quads: the DC's font and colors,\n"
    "0x77f31b8's pair, the flags, the lines' next and halves, the access counts, the rand(), the packets and each\n"
    "drawn text's bytes (hex) in draw order.";

// Every state at both sizes, drawn by `draw` (the state's own without one).
std::vector<TooltipDrawn> Everywhere(const std::function<void(Client::Tests::TooltipScene&)>& draw = {})
{
    std::vector<TooltipDrawn> drawn;
    for (const TooltipState& state : Client::Tests::BoxStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Client::Tests::DrawnTooltip(state, screen, draw ? draw : state.draw));
    }
    return drawn;
}

void ExpectTheRecording(const std::vector<TooltipDrawn>& drawn)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const TooltipDrawn& one : drawn)
    {
        quads.push_back(one.quads);
        after.push_back(one.after);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("box-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("box-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

TEST(TooltipBoxTest, TodaysBoxDrawsTheRecording)
{
    ExpectTheRecording(Everywhere());
}

// Lesson 13: two states draw or leave something different unless one says it repeats the other.
TEST(TooltipBoxTest, NoTwoStatesAreTwins)
{
    const std::vector<TooltipState> states = Client::Tests::BoxStates();
    const std::vector<TooltipDrawn> drawn = Everywhere();
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    const auto looksAlike = [&drawn](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < sizes; ++size)
        {
            const TooltipDrawn& a = drawn[one * sizes + size];
            const TooltipDrawn& b = drawn[other * sizes + size];
            if (a.quads.vertices != b.quads.vertices ||
                a.after.substr(a.after.find(" font=")) != b.after.substr(b.after.find(" font=")))
                return false;
        }
        return true;
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            if (states[other].sameAs != states[one].name)
            {
                EXPECT_FALSE(looksAlike(one, other)) << states[one].name << " and " << states[other].name;
            }
        }
    }
}
} // namespace
