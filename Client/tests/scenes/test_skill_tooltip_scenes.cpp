#include "Core/PixelSize.h"
#include "Hud/GameHud.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "Tooltips/GameTooltips.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameUiState.h"
#include "Ui/UiCanvas.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SkillTooltipScenes.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The skills', raven orders', siege skill's, status icons' and sets' tooltips, recorded before they move (tooltips Task
// 4): each state's drawing, what each frame of the presses did, and what the pieces get from the frame.
namespace
{
namespace Ui = Client::Ui;
namespace Kernel = Client::Kernel;
using Client::Render::Canvas;
using Client::Tests::RecordedCase;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

constexpr std::string_view QuadsHeader =
    "tooltips Task 4, Step 1: the quads of each state of support/SkillTooltipScenes.h at 1024 x 768 and 1920 x 1080,\n"
    "as today's code draws them with 0x5af090 (no document), with the batch's hand-off after each. For the states of\n"
    "the HUD (estado-*, asedio-*) they are only the vertices the tooltip adds to it, and the hand-off is the HUD's.";

constexpr std::string_view AfterHeader =
    "tooltips Task 4, Step 1: per skill, order, status and set state and size, what the piece left besides its quads\n"
    "(support/TooltipScenes.h, AfterLine): the DC, the flags, the lines' next and halves, the access counts, the\n"
    "rand(), the packets and each drawn text's bytes (hex) in draw order (the whole HUD's for estado-* and asedio-*).";

std::vector<TooltipDrawn> Everywhere()
{
    std::vector<TooltipDrawn> drawn;
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        SCOPED_TRACE(state.name);
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Client::Tests::DrawnSkillTooltip(state, screen));
    }
    return drawn;
}

TEST(SkillTooltipStatesTest, TheRecordedSkillTooltipsAreTodays)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const TooltipDrawn& one : Everywhere())
    {
        quads.push_back(one.quads);
        after.push_back(one.after);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("skills-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("skills-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states draw something different unless one says it repeats the other.
TEST(SkillTooltipStatesTest, NoTwoStatesAreTwins)
{
    const auto states = Client::Tests::SkillTooltipStates();
    const std::vector<TooltipDrawn> drawn = Everywhere();
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    const auto looksAlike = [&drawn, sizes](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < sizes; ++size)
        {
            if (drawn[one * sizes + size].quads.vertices != drawn[other * sizes + size].quads.vertices)
                return false;
        }
        return true;
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        // The two that draw no box draw the same nothing.
        if (drawn[one * sizes].quads.vertices.empty())
            continue;
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            EXPECT_EQ(looksAlike(one, other), states[other].sameAs == states[one].name)
                << states[one].name << " and " << states[other].name;
        }
    }
}

// Every state draws a box, but the ones named for drawing none; and the states' lines use these kinds.
TEST(SkillTooltipStatesTest, TheStatesCoverTheKinds)
{
    const std::set<std::string_view> drawNothing{"conjunto-sin-opciones", "cartel-sin-usar"};
    std::set<std::int32_t> kinds;
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        SCOPED_TRACE(state.name);
        EXPECT_EQ(Client::Tests::DrawnSkillTooltip(state, {1024, 768}).quads.vertices.empty(),
                  drawNothing.contains(state.name));
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        state.draw(scene);
        if (drawNothing.contains(state.name))
            continue;
        const Client::Tooltips::TooltipLines& lines = scene.world.Hud().tooltip;
        for (std::size_t i = 0; i < Client::Tooltips::TooltipLineCount && !lines.text[i].empty(); ++i)
        {
            if (lines.text[i] != "\n" && lines.text[i] != " ")
                kinds.insert(lines.colors[i]);
        }
    }
    EXPECT_EQ(kinds, (std::set<std::int32_t>{0, 1, 2, 3, 5, 7, 9}));
}

// The set states come from the game's recalculation: what the list holds is what the names say.
TEST(SkillTooltipStatesTest, TheSetStatesWearWhatTheySay)
{
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        if (!state.name.starts_with("conjunto-"))
            continue;
        SCOPED_TRACE(state.name);
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        const Client::Player::ItemSetState& sets = scene.world.ItemSets();
        EXPECT_EQ(sets.list.count9348 > 0, state.name != "conjunto-sin-opciones");
        // Two sets worn are two names (ItemSetType.bmd has no piece of the second kind in the golden data).
        EXPECT_EQ(sets.names[1][0] != '\0', state.name == "conjunto-dos");
    }
}
} // namespace
