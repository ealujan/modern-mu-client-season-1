#include "Events/Crywolf/CrywolfFill.h"
#include "Events/EventsState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Ui/Widget.h"
#include "support/GuiScenes.h"
#include "support/NoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

// Crywolf's clicks follow their documents' zones (events Task 18): movida moves the results' button and the contract's
// No and Yes, and each answers in its new place and not in the old one.
namespace
{
using Client::Tests::Gesture;
using Client::Tests::ScenePress;
using Client::Ui::Point;

// C1 06 BD 03 with the altar's key 0x13c, big endian.
constexpr std::string_view SignsTheAltar = "c106bd03013c";

class MovedCrywolfZonesTest : public Client::Tests::NoticeScene
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    // The recorded state `name`, drawn once so that the game reads its document's zones.
    void Open(std::string_view name)
    {
        const auto states = Client::Tests::NoticeStates();
        const auto found =
            std::ranges::find_if(states, [name](const Client::Tests::NoticeState& one) { return one.name == name; });
        ASSERT_NE(found, states.end()) << name;
        found->open(*this);
        Run("drawn");
    }
    // A press at `point` of the Hud canvas: its frames' lines, joined.
    std::string Press(Point point)
    {
        const std::vector<std::string> lines =
            Play(ScenePress{.gesture = Gesture::Left,
                            .canvas = Client::Render::Canvas::Hud,
                            .reference = {static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f},
                            .note = "press"});
        std::string all;
        for (const std::string& line : lines)
            all += line + '\n';
        return all;
    }
    [[nodiscard]] int Window()
    {
        return MutableWorld().Crywolf().ui.byte723a44;
    }
};

TEST_F(MovedCrywolfZonesTest, AMovedYesMovesItsClickAndSendsTheSameAltar)
{
    ASSERT_NO_FATAL_FAILURE(Open("contrato-pregunta"));
    EXPECT_EQ(Press({277, 265}).find(SignsTheAltar), std::string::npos);
    EXPECT_EQ(Window(), 1);
    EXPECT_NE(Press({177, 265}).find(SignsTheAltar), std::string::npos);
    EXPECT_EQ(Window(), 0);
}

TEST_F(MovedCrywolfZonesTest, AMovedNoRefusesWhereTheDocumentPutsIt)
{
    ASSERT_NO_FATAL_FAILURE(Open("contrato-pregunta"));
    static_cast<void>(Press({357, 265}));
    EXPECT_EQ(Window(), 1);
    static_cast<void>(Press({457, 265}));
    EXPECT_EQ(Window(), 2);
}

TEST_F(MovedCrywolfZonesTest, AMovedResultsButtonClosesWhereTheDocumentPutsIt)
{
    ASSERT_NO_FATAL_FAILURE(Open("crywolf-resultado-ganado-5"));
    static_cast<void>(Press({327, 315}));
    EXPECT_EQ(MutableWorld().Crywolf().ui.byte723bf9, 1);
    static_cast<void>(Press({427, 355}));
    EXPECT_EQ(MutableWorld().Crywolf().ui.byte723bf9, 0);
}

// The original's boxes again until the window is drawn, though the last one was drawn moved.
TEST_F(MovedCrywolfZonesTest, AJustOpenedContractUsesTheOriginalsBoxes)
{
    ASSERT_NO_FATAL_FAILURE(Open("contrato-pregunta"));
    static_cast<void>(Press({177, 265}));
    ASSERT_EQ(Window(), 0);
    ClickTheAltar(0);
    ASSERT_EQ(Window(), 1);
    PressTheContract({177, 265});
    EXPECT_EQ(MutableWorld().Crywolf().ui.dwords723bdc[0], 0);
    PressTheContract({277, 265});
    EXPECT_EQ(MutableWorld().Crywolf().ui.dwords723bdc[0], 2);
}

TEST_F(MovedCrywolfZonesTest, AMovedOkClosesWhereTheDocumentPutsIt)
{
    ASSERT_NO_FATAL_FAILURE(Open("contrato-pregunta"));
    static_cast<void>(Press({457, 265}));
    ASSERT_EQ(Window(), 2);
    static_cast<void>(Press({317, 265}));
    EXPECT_EQ(Window(), 2);
    static_cast<void>(Press({417, 265}));
    EXPECT_EQ(Window(), 0);
}

// Closed and opened again: the original's button until the results' document draws them.
TEST_F(MovedCrywolfZonesTest, ResultsOpenedAgainUseTheOriginalsButton)
{
    ASSERT_NO_FATAL_FAILURE(Open("crywolf-resultado-ganado-5"));
    static_cast<void>(Press({427, 355}));
    ASSERT_EQ(MutableWorld().Crywolf().ui.byte723bf9, 0);
    const std::array<Client::Tests::Packets::Ranked, 1> places{
        {{.place = 0, .name = "Ombu", .score = 1, .classByte = 0}}};
    Packet(Client::Tests::Packets::CrywolfRanking(places));
    const auto& ui = MutableWorld().Crywolf().ui;
    const auto& events = MutableWorld().States().events;
    EXPECT_TRUE(Client::Events::Crywolf::OverTheResultsButton(ui, events, 327, 315));
    EXPECT_FALSE(Client::Events::Crywolf::OverTheResultsButton(ui, events, 427, 355));
}

// A No put where the original's Yes is refuses and signs nothing: the Yes is read where the document had it, not where
// the original puts it for the window the No has just opened.
class SwappedCrywolfZonesTest : public MovedCrywolfZonesTest
{
protected:
    std::string SkinName() const override
    {
        return "cambiada";
    }
};

TEST_F(SwappedCrywolfZonesTest, ANoWhereTheYesWasSignsNothing)
{
    ASSERT_NO_FATAL_FAILURE(Open("contrato-pregunta"));
    EXPECT_EQ(Press({277, 265}).find(SignsTheAltar), std::string::npos);
    EXPECT_EQ(Window(), 2);
    EXPECT_EQ(MutableWorld().Crywolf().ui.dwords723bdc[0], 1);
}
} // namespace
