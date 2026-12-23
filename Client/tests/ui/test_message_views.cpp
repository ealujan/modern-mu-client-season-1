#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Tables/GameData.h"
#include "Ui/MessageArea.h"
#include "Ui/MessageDrawing.h"
#include "Ui/MessageViews.h"
#include "support/ChatScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The message area and the centred notices as views (interface step 6, family 5, chat Task 6): what the scenes' draw
// fills, and that the views drawn as the ported drawing did give what chat Task 1 recorded (data/messages/).
namespace
{
using Client::Tests::ChatState;
using Client::Tests::DrawnChat;
using Client::Tests::RecordedCase;
using Client::Ui::MessageLayer;
using Client::Ui::MessageLine;
using Client::Ui::MessagesView;
using Client::Ui::NoticeLine;

std::filesystem::path MessagesData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "messages" / name;
}

// What the ports were handed, layer by layer, and what the fills wrote.
struct Shown
{
    std::vector<MessageLayer> layers;
    MessagesView notices;
    MessagesView area;
    Client::Ui::MessageFrameState frame;
};

class MessageViewsTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // `state` drawn through ports that keep the views and draw them as the ported drawing did.
    DrawnChat Drawn(const ChatState& state, Client::Core::PixelSize screen, Shown& shown)
    {
        return Client::Tests::DrawnChatState(
            state, screen, m_data,
            [&shown](Client::Tests::ChatScene& scene)
            {
                scene.world.States().chat.messagePorts.show =
                    [&scene, &shown](MessageLayer layer, const MessagesView& view, bool /*inTheGame*/)
                {
                    shown.layers.push_back(layer);
                    (layer == MessageLayer::Notices ? shown.notices : shown.area) = view;
                    shown.frame = scene.world.Hud().messageFrame;
                    Client::Ui::DrawTheMessagesView(layer, view, scene.sprites, scene.text);
                };
            });
    }

    Shown ShownBy(std::string_view name)
    {
        const auto states = Client::Tests::MessageStates();
        const auto state = std::ranges::find(states, name, &ChatState::name);
        EXPECT_NE(state, states.end()) << name;
        Shown shown;
        if (state != states.end())
            static_cast<void>(Drawn(*state, Client::Tests::ChatScreens[1], shown));
        return shown;
    }

    Client::Tables::GameData m_data;
};

TEST_F(MessageViewsTest, TheViewsHoldWhatTheMessagesDraw)
{
    const Shown notices = ShownBy("game-notices-mixed");
    // The area is not shown with the log out of its window.
    ASSERT_EQ(notices.layers, std::vector<MessageLayer>{MessageLayer::Notices});
    ASSERT_EQ(notices.notices.notices.size(), 6u);
    for (std::size_t at = 0; at < 6; ++at)
    {
        const NoticeLine& line = notices.notices.notices[at];
        EXPECT_EQ(line.top, 300 + 13 * static_cast<int>(at));
        EXPECT_EQ(line.text, std::format("Aviso numero {} del servidor", at + 1));
        EXPECT_EQ(line.kind, at < 3 ? "resaltado" : "encendido");
    }
    EXPECT_EQ(ShownBy("game-notices-blink-first-half").notices.notices[0].kind, "apagado");
    EXPECT_EQ(ShownBy("game-notices-in-the-window").notices.notices[0].top, 20);

    const Shown types = ShownBy("game-area-types");
    ASSERT_EQ(types.layers, (std::vector<MessageLayer>{MessageLayer::Notices, MessageLayer::Area}));
    // Both shows hand the same view.
    EXPECT_TRUE(types.notices.areaShown);
    EXPECT_TRUE(types.area.areaShown);
    ASSERT_EQ(types.area.area.size(), 6u);
    const std::vector<std::string> kinds{"susurro", "sistema", "error", "charla", "grupo", "gremio"};
    for (std::size_t at = 0; at < 6; ++at)
    {
        EXPECT_EQ(types.area.area[at].top, 13 * static_cast<int>(at));
        EXPECT_EQ(types.area.area[at].kind, kinds[at]);
        EXPECT_FALSE(types.area.area[at].swapped);
    }
    EXPECT_EQ(types.area.area[0].text, "Zorzal: mensaje 0 del area");

    EXPECT_EQ(ShownBy("game-area-crywolf-3").area.area[1].top, 13 + 0x89);
    const Shown hovered = ShownBy("game-area-hover-first-half");
    EXPECT_EQ(std::ranges::count(hovered.area.area, true, &MessageLine::swapped), 1);
    EXPECT_TRUE(hovered.area.area[2].swapped);

    // A type 6 takes the colours it finds: the notices' last text for the first row (the types are 6, 3, 6, 5, 0, 3),
    // the normal chat's for the third.
    const Shown six = ShownBy("game-area-types-6");
    ASSERT_EQ(six.area.area.size(), 6u);
    EXPECT_EQ(six.area.area[0].kind, "heredado");
    EXPECT_EQ(six.area.area[0].inheritedText, 0x8050c8ffu);
    EXPECT_EQ(six.area.area[0].inheritedBackground, 0x80000000u);
    EXPECT_EQ(six.area.area[2].kind, "heredado");
    EXPECT_EQ(six.area.area[2].inheritedText, 0xffc8dce6u);
    EXPECT_EQ(six.area.area[2].inheritedBackground, 0x96000000u);
}

// The rows the area draws: two of the normal chat, two of type 6 and two whispers, with the mouse on the third.
void TwoInheritedRows(Client::Kernel::WorldState& world)
{
    world.GameUi().chatModes.placement = 1;
    world.GameUi().chatOpen = true;
    world.Hero().safeZone = 1;
    Client::Ui::MessageAreaState& area = world.States().chat.area;
    constexpr std::array<std::int32_t, 6> Types{3, 3, 6, 6, 0, 0};
    for (std::size_t at = 0; at < Types.size(); ++at)
    {
        area.rows[static_cast<std::size_t>(area.firstShown) + at] =
            Client::Ui::MessageAreaRow{.name = "Zorzal", .text = std::format("fila {}", at), .type = Types[at]};
    }
    area.count = 120;
}

// A type 6 row under the mouse swaps the colours it found, which the view holds as they were before; the next type 6
// finds them swapped.
TEST_F(MessageViewsTest, AnInheritedRowTakesTheColoursItFindsHoveredOrAfterASwappedOne)
{
    const ChatState state{.name = "two-inherited",
                          .piece = Client::Tests::ChatPiece::Messages,
                          .setUp = TwoInheritedRows,
                          .mouse = {5, 30}};
    Shown shown;
    static_cast<void>(Drawn(state, Client::Tests::ChatScreens[1], shown));
    ASSERT_EQ(shown.area.area.size(), 6u);
    const MessageLine& hovered = shown.area.area[2];
    EXPECT_EQ(hovered.kind, "heredado");
    EXPECT_TRUE(hovered.swapped);
    EXPECT_EQ(hovered.inheritedText, 0xffc8dce6u);
    EXPECT_EQ(hovered.inheritedBackground, 0x96000000u);
    const MessageLine& after = shown.area.area[3];
    EXPECT_EQ(after.kind, "heredado");
    EXPECT_FALSE(after.swapped);
    EXPECT_EQ(after.inheritedText, 0x96000000u);
    EXPECT_EQ(after.inheritedBackground, 0xffc8dce6u);
}

// Every state of the recording, at both sizes and in the three scenes: the same quads, batch and writes.
TEST_F(MessageViewsTest, TheSplitDrawsTheSameMessages)
{
    std::map<std::string, RecordedCase, std::less<>> quads;
    for (RecordedCase& one : Client::Tests::ReadRecordedCases(MessagesData("quads.txt")))
    {
        std::string key = std::format("{} {}x{}", one.name, one.screen.width, one.screen.height);
        quads.emplace(std::move(key), std::move(one));
    }
    std::map<std::string, std::string> afters;
    for (const std::string& line : Client::Tests::ReadLines(MessagesData("after.txt")))
        afters.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    int drawn = 0;
    for (const ChatState& state : Client::Tests::MessageStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::ChatScreens)
        {
            const std::string key = std::format("{} {}x{}", state.name, screen.width, screen.height);
            SCOPED_TRACE(key);
            Shown shown;
            const DrawnChat one = Drawn(state, screen, shown);
            ASSERT_FALSE(shown.layers.empty());
            const auto recorded = quads.find(key);
            ASSERT_NE(recorded, quads.end());
            Client::Tests::ExpectTheSameVertices(one.drawn.vertices, recorded->second.vertices);
            EXPECT_EQ(one.drawn.handOff, recorded->second.handOff);
            EXPECT_EQ(std::format("{} {}", key, one.after), afters[key]);
            drawn += one.drawn.vertices.empty() ? 0 : 1;
        }
    }
    EXPECT_GT(drawn, 60);
}

// The right click on a row reads the width the fill measured (0x59ff98).
TEST_F(MessageViewsTest, TheWidthsTheRightClickReadsAreWritten)
{
    const Shown shown = ShownBy("login-area-types");
    for (std::size_t at = 0; at < 6; ++at)
    {
        const std::size_t row = static_cast<std::size_t>(Client::Ui::FirstShownRow) + at;
        EXPECT_EQ(shown.frame.widths[row], static_cast<std::int32_t>(shown.area.area[at].text.size()) * 6) << at;
    }
    EXPECT_EQ(shown.frame.widths[0], 0);
}

TEST_F(MessageViewsTest, TextsComeComposedInUtf8)
{
    const Shown area = ShownBy("selection-area-accents");
    ASSERT_GE(area.area.area.size(), 2u);
    EXPECT_EQ(area.area.area[0].text, "\xC3\x91"
                                      "and\xC3\xBA: \xC2\xBF"
                                      "Vamos a Devias ma\xC3\xB1"
                                      "ana?");
    EXPECT_EQ(area.area.area[1].text, "Man\xC3\xA1: hola \xC3\xB1"
                                      "and\xC3\xBA");
    const Shown notices = ShownBy("login-notices-accents");
    ASSERT_GE(notices.notices.notices.size(), 2u);
    EXPECT_EQ(notices.notices.notices[1].text, "\xC3\x91"
                                               "and\xC3\xBA Man\xC3\xA1");
}
} // namespace
