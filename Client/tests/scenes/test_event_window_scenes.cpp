#include "Core/Expected.h"
#include "Render/SpriteVertex.h"
#include "Render/SpriteBatch.h"
#include "Render/GuiDrawList.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "Session/RuntimeStates.h"
#include "support/ScopedInterfaceScale.h"
#include "support/EventMaps.h"
#include "support/EventScenes.h"

#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/StageSeam.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The event NPC windows and the chips' window, recorded before anything moves (events Task 2): their quads, hand-offs,
// what they leave and their 3D items, and the presses on them with what they send.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::Bytes;
using Client::Tests::DrawnVertex;
using Client::Tests::EventDrawn;
using Client::Tests::EventProbe;
using Client::Tests::EventScene;
using Client::Tests::EventState;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
namespace Packets = Client::Tests::Packets;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "events" / name;
}

constexpr std::string_view HandOffHeader =
    "events Task 2: the batch at stage 18. \"in <state>\" and \"out <state>\" are the drawing's entry and exit in the\n"
    "recording's harness. \"in frame <state>\" and \"out frame <state>\" are a real GuiScene frame's, read at the\n"
    "windows' turn of the panels' table, and \"stage frame <state>\" when stage 18 returns.";
constexpr std::string_view AfterHeader =
    "events Task 2: per state and size, what the drawing leaves: rand(), both corners, the chips' globals, the Devil\n"
    "Square levels, the serial result, the EDIT, the clicks, the DC, the box and each drawn text in hex.";
constexpr std::string_view ItemsHeader =
    "events Task 2: per chips state and size, the origins of the 3D triangles of the two items of stage 27, as bits,\n"
    "and the rand() and the item angles after them.";
constexpr std::string_view NpcPressesHeader =
    "events Task 2: each frame of the presses and replies on the Devil Square and Blood Castle windows at 1920 x 1080\n"
    "on the Right canvas (NpcScript in test_event_window_scenes.cpp): the state after the step, the rand() after the\n"
    "draw with the texts it drew, the packets the GameServer got, the colour of each button's quad in the frame\n"
    "(\"light\") and EventProbe.";
constexpr std::string_view ChipPressesHeader =
    "events Task 2: the same for the chips' window and its serial number entry (ChipScript).";

struct Recording
{
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
    std::vector<std::string> items;
};

// Stands in the event windows' turn of stage 18 in the world's panel table and tells the batch before and after.
class WindowsSeam final : public Client::Ui::IPanel
{
public:
    WindowsSeam(Client::Kernel::WorldState& world, std::function<void()> entered, std::function<void()> left)
        : m_world(world), m_inner(world.PanelTable().WindowOf(Client::Ui::EventNpcPanel)),
          m_entered(std::move(entered)), m_left(std::move(left))
    {
        m_world.PanelTable().RegisterTheWindows(Client::Ui::EventNpcPanel, *this);
    }
    ~WindowsSeam() override
    {
        m_world.PanelTable().RegisterTheWindows(Client::Ui::EventNpcPanel, *m_inner);
    }
    WindowsSeam(const WindowsSeam&) = delete;
    WindowsSeam& operator=(const WindowsSeam&) = delete;
    WindowsSeam(WindowsSeam&&) = delete;
    WindowsSeam& operator=(WindowsSeam&&) = delete;

    [[nodiscard]] Client::Core::Expected<void, std::string>
    Draw(Client::Ui::PanelId window, Client::Ui::GameHudContext& context, Client::Ui::PanelRegistry& panels) override
    {
        m_entered();
        auto drawn = m_inner->Draw(window, context, panels);
        m_left();
        return drawn;
    }

private:
    Client::Kernel::WorldState& m_world;
    Client::Ui::IPanel* m_inner;
    std::function<void()> m_entered;
    std::function<void()> m_left;
};

const EventState& StateNamed(std::string_view name)
{
    for (const EventState& state : Client::Tests::EventStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::EventStates().front();
}

constexpr std::array<std::string_view, 8> FrameStates{
    "plaza-caballero", "castillo-nivel-15", "rena-3-fichas",       "piedra-2-fichas", "muto",
    "tipo-5",          "serie-12-letras",   "serie-resultado-gris"};

class EventRecordingTest : public EventScene
{
protected:
    void PlayTheStates(Recording& recording)
    {
        for (const EventState& state : Client::Tests::EventStates())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                // The state with no title changes the table: each state starts with the client's.
                TheWorld();
                state.open(*this);
                ASSERT_FALSE(HasFailure()) << state.name;
                const BatchHandOff entry = EntryOfTheOpenWindow();
                const EventDrawn drawn = DrawThePiece(screen);
                recording.handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = entry});
                // A window's quads are its document's, compared with quads.txt in test_season1_events.
                EXPECT_TRUE(drawn.vertices.empty()) << state.name;

                recording.handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawn.out});
                const std::string size = std::format("{} {}x{}", state.name, screen.width, screen.height);
                recording.after.push_back(size + " " + drawn.after);
                for (const std::string& line : drawn.items)
                    recording.items.push_back(size + " " + line);
            }
        }
    }

    // One real frame with `name`'s window: the batch when the windows' turn starts and returns, and when stage 18
    // does.
    void PlayTheFrame(std::string_view name, Client::Core::PixelSize screen, Recording& recording)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        TheWorld();
        StateNamed(name).open(*this);
        MutableWorld().Mouse().pendingClick = false;
        const auto canvas = Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
        MoveToPixel(canvas.X(100.0f), canvas.Y(100.0f));
        Run("opened");
        const BatchHandOff entry = EntryOfTheOpenWindow();
        BatchHandOff in{};
        BatchHandOff out{};
        BatchHandOff stage{};
        int seen = 0;
        const auto read = [this, &seen](BatchHandOff& handOff)
        {
            handOff = Client::Tests::HandOffOf(m_target.Sprites());
            ++seen;
        };
        {
            const WindowsSeam seam(MutableWorld(), [&] { read(in); }, [&] { read(out); });
            const Client::Tests::StageSeam end(MutableWorld(), [&] { read(stage); });
            Run("real-frame");
        }
        ASSERT_EQ(seen, 3) << name;
        // Lessons 3 and 17: the recorded states enter as a real frame does.
        EXPECT_EQ(in, entry) << name;
        const std::string label(name);
        recording.handOffs.push_back({.name = "in frame " + label, .screen = screen, .handOff = in});
        recording.handOffs.push_back({.name = "out frame " + label, .screen = screen, .handOff = out});
        recording.handOffs.push_back({.name = "stage frame " + label, .screen = screen, .handOff = stage});
    }
};

// Every state's quads, hand-offs, leftovers and items are the recorded, and so are a real frame's at the windows' turn.
TEST_F(EventRecordingTest, TheRecordedEventWindowsAreTodays)
{
    Recording recording;
    ASSERT_NO_FATAL_FAILURE(PlayTheStates(recording));
    for (const std::string_view name : FrameStates)
    {
        for (const Client::Core::PixelSize screen : Screens)
            ASSERT_NO_FATAL_FAILURE(PlayTheFrame(name, screen, recording));
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("handoff.txt"), recording.handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), recording.after, AfterHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("items.txt"), recording.items, ItemsHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states look and leave the same only if one says it is the other's twin.
TEST_F(EventRecordingTest, EveryStateDiffersFromItsTwin)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    for (const EventState& state : Client::Tests::EventStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            TheWorld();
            state.open(*this);
            const EventDrawn drawn = DrawThePiece(screen);
            const auto ported = std::ranges::find_if(recorded, [&](const RecordedCase& one)
                                                     { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(ported, recorded.end()) << state.name;
            for (const DrawnVertex& vertex : ported->vertices)
                look += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}", vertex.bits[0], vertex.bits[1],
                                    vertex.color[0], vertex.color[1], vertex.color[2], vertex.color[3], vertex.texture);
            for (const std::string& line : drawn.items)
            {
                // The rand() and the angles are not what an item looks like.
                if (line.starts_with("origin "))
                    look += line;
            }
            // The fake letters draw a text by its length only: its bytes tell it apart (ruling R5).
            look += drawn.after.substr(drawn.after.find(" texts="));
        }
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << state.name;
        sameAs.emplace(state.name, state.sameAs);
    }
    const auto rootOf = [&sameAs](const std::string& name)
    {
        std::string root = name;
        while (!sameAs.at(root).empty())
            root = sameAs.at(root);
        return root;
    };
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string root = rootOf(first->first);
        EXPECT_EQ(first->second, looks.at(root)) << first->first << " is not " << root;
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            if (root != rootOf(other->first))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}

// The documents leave the batch as the ported windows left it, for what draws next: white, and opaque after an NPC
// window; with the alpha blend after the chips', without the alpha test after its serial entry.
TEST_F(EventRecordingTest, TheNextPieceGetsTheSameState)
{
    using Client::Render::BlendMode;
    constexpr Client::Render::Color White{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f};
    const BatchHandOff afterNpc{.color = White, .blend = BlendMode::Opaque, .alphaTest = false};
    const BatchHandOff afterChips{.color = White, .blend = BlendMode::Alpha, .alphaTest = true};
    const BatchHandOff afterSerial{.color = White, .blend = BlendMode::Alpha, .alphaTest = false};
    const std::array<std::pair<std::string_view, BatchHandOff>, 6> states{{{"plaza-caballero", afterNpc},
                                                                           {"castillo-nivel-15", afterNpc},
                                                                           {"rena-3-fichas", afterChips},
                                                                           {"muto", afterChips},
                                                                           {"serie-12-letras", afterSerial},
                                                                           {"serie-resultado-gris", afterSerial}}};
    for (const auto& [name, expected] : states)
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            SCOPED_TRACE(std::format("{} {}x{}", name, screen.width, screen.height));
            Recording recording;
            ASSERT_NO_FATAL_FAILURE(PlayTheFrame(name, screen, recording));
            // "out frame" and "stage frame", after "in frame".
            ASSERT_EQ(recording.handOffs.size(), 3u);
            EXPECT_EQ(recording.handOffs[1].handOff, expected) << recording.handOffs[1].name;
            EXPECT_EQ(recording.handOffs[2].handOff, expected) << recording.handOffs[2].name;
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr std::uint16_t Invitation = 0x1c13;
constexpr std::uint16_t Cloak = 0x1a12;
constexpr std::uint16_t Rena = 0x1c15;

// A press, or a packet of the server followed by its frame.
struct Act
{
    std::optional<ScenePress> press{};
    std::vector<std::byte> reply{};
    std::string note{};
};

struct Stretch
{
    std::string name;
    std::function<void(EventScene&)> setUp;
    std::vector<Act> acts;
    // What the GameServer gets, each packet by its start, in order; nothing else but the hero's idle action (0x18).
    std::vector<std::string> sends{};
    // Whether a box shows in some frame.
    bool box = false;
    // What the last frame's probe holds.
    std::string leaves{};
    // The first act presses in the step right after the opener: no frame drawn before it.
    bool atOnce = false;
};

// The .5 lands on its own unit at 2.25 pixels a unit.
Act On(Gesture gesture, int x, int y, std::string note)
{
    return {.press = ScenePress{.gesture = gesture,
                                .canvas = Canvas::Right,
                                .reference = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
                                .note = std::move(note)}};
}

Act Click(int x, int y, std::string note)
{
    return On(Gesture::Left, x, y, std::move(note));
}

Act Away()
{
    return On(Gesture::Hover, 100, 100, "away");
}

Act Press(Key key, std::string note)
{
    return {.press = ScenePress{.gesture = Gesture::Key, .canvas = Canvas::Right, .key = key, .note = std::move(note)}};
}

Act Type(std::string text, std::string note)
{
    return {.press = ScenePress{
                .gesture = Gesture::Text, .canvas = Canvas::Right, .note = std::move(note), .text = std::move(text)}};
}

Act Reply(std::vector<std::byte> packet, std::string note)
{
    return {.reply = std::move(packet), .note = std::move(note)};
}

constexpr std::array<std::uint16_t, 6> SquareLevel{15, 131, 181, 231, 281, 331};
constexpr std::array<std::uint16_t, 7> BridgeLevel{15, 81, 131, 181, 231, 281, 331};
constexpr std::uint8_t DarkKnight = 1;

// The window the talk opens for a Dark Knight of `level`, with an item in the first cell (0: none).
std::function<void(EventScene&)> NpcWindow(std::uint8_t talk, std::uint16_t level, std::uint16_t item,
                                           std::uint32_t itemLevel = 0)
{
    return [=](EventScene& scene)
    {
        scene.TheHero(DarkKnight, level);
        if (item != 0)
            Client::Tests::PutInventoryItem(scene.MutableWorld(), 0, item, 1, 1, 1, itemLevel);
        scene.Packet(Packets::NpcTalk(talk));
    };
}

// One unit inside and outside each edge of a row's button (x 285 to 425, its top and height).
std::vector<Act> Edges(int top, int height)
{
    const int middle = top + height / 2;
    return {Click(285, middle, "left-in"),
            Click(284, middle, "left-out"),
            Click(424, middle, "right-in"),
            Click(425, middle, "right-out"),
            Click(355, top, "top-in"),
            Click(355, top - 1, "top-out"),
            Click(355, top + height - 1, "bottom-in"),
            Click(355, top + height, "bottom-out")};
}

void AddTheSquares(std::vector<Stretch>& stretches)
{
    constexpr std::uint8_t Talk = 4;
    for (std::size_t row = 0; row < SquareLevel.size(); ++row)
    {
        const std::string sent = std::format("c10590{:02x}", row);
        stretches.push_back({.name = std::format("plaza fila-{} bordes", row + 1),
                             .setUp = NpcWindow(Talk, SquareLevel[row], Invitation),
                             .acts = Edges(187 + 40 * static_cast<int>(row), 35),
                             .sends = {sent, sent, sent, sent}});
    }
    const Act first = Click(355, 204, "row-1");
    for (int result = 1; result <= 6; ++result)
    {
        stretches.push_back({.name = std::format("plaza respuesta-{}", result),
                             .setUp = NpcWindow(Talk, 15, Invitation),
                             .acts = {first, Reply(Bytes({0xc1, 4, 0x90, result}), "reply")},
                             // The answer closes the window; only result 6 shows no box.
                             .sends = {"c1059000", "c10331"},
                             .box = result != 6,
                             .leaves = "open=00000000"});
    }
    stretches.push_back({.name = "plaza invitacion-de-la-fila",
                         .setUp = NpcWindow(Talk, 131, Invitation, 2),
                         .acts = {Click(355, 244, "row-2")},
                         .sends = {"c1059001"}});
    for (const auto& [name, level] : {std::pair{"plaza nivel-alto", 400}, std::pair{"plaza nivel-bajo", 14}})
    {
        stretches.push_back({.name = name,
                             .setUp = NpcWindow(Talk, static_cast<std::uint16_t>(level), Invitation),
                             .acts = {first},
                             .sends = {"c10331"},
                             .box = true,
                             .leaves = "open=00000000"});
    }
    stretches.push_back(
        {.name = "plaza sin-invitacion", .setUp = NpcWindow(Talk, 15, 0), .acts = {first}, .box = true});
    stretches.push_back({.name = "plaza a-mano-con-item-en-el-cursor",
                         .setUp =
                             [](EventScene& scene)
                         {
                             NpcWindow(Talk, 15, Invitation)(scene);
                             scene.MutableWorld().Cursor().count = 1;
                         },
                         .acts = {first}});
    stretches.push_back({.name = "plaza esc",
                         .setUp = NpcWindow(Talk, 15, Invitation),
                         .acts = {Press(Key::Escape, "esc"), first},
                         // Then the click walks the hero.
                         .sends = {"c10331", "c107d3"},
                         .leaves = "open=00000000"});
}

void AddTheBridges(std::vector<Stretch>& stretches)
{
    constexpr std::uint8_t Talk = 6;
    for (std::size_t row = 0; row < BridgeLevel.size(); ++row)
    {
        const std::string sent = std::format("c1059a{:02x}", row + 1);
        stretches.push_back({.name = std::format("castillo puente-{} bordes", row + 1),
                             .setUp = NpcWindow(Talk, BridgeLevel[row], Cloak, static_cast<std::uint32_t>(row + 1)),
                             .acts = Edges(170 + 35 * static_cast<int>(row), 30),
                             .sends = {sent, sent, sent, sent}});
    }
    const Act first = Click(355, 185, "row-1");
    for (int result = 1; result <= 2; ++result)
    {
        stretches.push_back({.name = std::format("castillo respuesta-{}", result),
                             .setUp = NpcWindow(Talk, 15, Cloak, 1),
                             .acts = {first, Reply(Bytes({0xc1, 4, 0x9a, result}), "reply")},
                             .sends = {"c1059a01", "c10331"},
                             .box = true,
                             .leaves = "open=00000000"});
    }
    stretches.push_back({.name = "castillo puente-7-con-la-capa-6",
                         .setUp = NpcWindow(Talk, 331, Cloak, 6),
                         .acts = {Click(355, 395, "row-7")},
                         .sends = {"c1059a07"}});
    stretches.push_back({.name = "castillo puente-cerrado", .setUp = NpcWindow(Talk, 400, Cloak, 1), .acts = {first}});
    stretches.push_back({.name = "castillo sin-capa", .setUp = NpcWindow(Talk, 15, 0), .acts = {first}, .box = true});
    stretches.push_back({.name = "castillo a-mano-con-item-en-el-cursor",
                         .setUp =
                             [](EventScene& scene)
                         {
                             NpcWindow(Talk, 15, Cloak, 1)(scene);
                             scene.MutableWorld().Cursor().count = 1;
                         },
                         .acts = {first}});
    stretches.push_back({.name = "castillo esc",
                         .setUp = NpcWindow(Talk, 15, Cloak, 1),
                         .acts = {Press(Key::Escape, "esc"), first},
                         // The inventory stays; the click walks the hero.
                         .sends = {"c10331", "c107d3"},
                         .leaves = "open=04000000"});
}

// Presses before the window's first draw. The Devil Square's step reads the levels the last draw left: none, or
// those of whoever opened it before.
void AddTheFirstSteps(std::vector<Stretch>& stretches)
{
    constexpr std::uint8_t Square = 4;
    constexpr std::uint8_t MagicGladiator = 3;
    const Act row = Click(355, 204, "row-1");
    stretches.push_back({.name = "plaza primer-paso",
                         .setUp = NpcWindow(Square, 15, Invitation),
                         .acts = {row},
                         .sends = {"c10331"},
                         .box = true,
                         .leaves = "open=00000000",
                         .atOnce = true});
    stretches.push_back({.name = "plaza primer-paso-con-los-niveles-de-otro",
                         .setUp =
                             [](EventScene& scene)
                         {
                             scene.TheHero(MagicGladiator, 120);
                             Client::Tests::PutInventoryItem(scene.MutableWorld(), 0, Invitation);
                             scene.Packet(Packets::NpcTalk(Square));
                             scene.Run("drawn");
                             static_cast<void>(scene.Play(*Press(Key::Escape, "esc").press));
                             scene.TheHero(DarkKnight, 120);
                             scene.Packet(Packets::NpcTalk(Square));
                         },
                         .acts = {row},
                         // 120 is inside the Dark Knight's 15 to 130, not the Magic Gladiator's 15 to 110.
                         .sends = {"c10331"},
                         .box = true,
                         .leaves = "open=00000000",
                         .atOnce = true});
    stretches.push_back({.name = "castillo primer-paso",
                         .setUp = NpcWindow(6, 15, Cloak, 1),
                         .acts = {Click(355, 185, "row-1")},
                         // With the mouse not yet on the UI, the held button also walks the hero.
                         .sends = {"c1059a01", "c109d3"},
                         .atOnce = true});
}

std::vector<Stretch> NpcScript()
{
    std::vector<Stretch> stretches;
    AddTheSquares(stretches);
    AddTheBridges(stretches);
    AddTheFirstSteps(stretches);
    return stretches;
}

// A chips' window as 94 opens it, with `items` of the Rena (window 2: of the stone) from the first cell.
std::function<void(EventScene&)> ChipsWindow(std::uint8_t window, int items)
{
    return [=](EventScene& scene)
    {
        scene.TheHero(DarkKnight, 100);
        for (int item = 0; item < items; ++item)
            Client::Tests::PutInventoryItem(scene.MutableWorld(), static_cast<std::size_t>(item), Rena, 1, 1, 1,
                                            window == 2 ? 1u : 0u);
        scene.Packet(Packets::ChipWindow(static_cast<std::uint8_t>(window - 1), 0, {0xffff, 0xffff, 0xffff}));
    };
}

void AddTheChipButtons(std::vector<Stretch>& stretches)
{
    const Act chip = Click(545, 242, "button");
    stretches.push_back({.name = "muto numeros",
                         .setUp = ChipsWindow(4, 0),
                         .acts = {Click(545, 232, "button"), Reply(Packets::MutoNumbers({12, 34, 56}), "reply")},
                         .sends = {"c1049801"},
                         .leaves = "muto=12,34,56"});
    stretches.push_back({.name = "rena registrar",
                         .setUp = ChipsWindow(1, 1),
                         .acts = {chip, Reply(Packets::ChipCount(3), "reply")},
                         .sends = {"c105950000"},
                         .leaves = "chips=1,3"});
    stretches.push_back({.name = "piedra registrar",
                         .setUp = ChipsWindow(2, 1),
                         .acts = {chip, Reply(Packets::ChipCount(4), "reply")},
                         .sends = {"c105950100"},
                         .leaves = "chips=2,4"});
    stretches.push_back({.name = "rena sin-fichas", .setUp = ChipsWindow(1, 0), .acts = {chip}});
    Act held = On(Gesture::Held, 545, 242, "held");
    held.press->frames = 5;
    stretches.push_back(
        {.name = "rena mantenido", .setUp = ChipsWindow(1, 1), .acts = {held}, .sends = {"c105950000"}});
    for (const auto& [name, window] : {std::pair{"rena", 1}, std::pair{"serie", 3}})
    {
        stretches.push_back({.name = std::format("{} cerrar", name),
                             .setUp = ChipsWindow(static_cast<std::uint8_t>(window), 1),
                             .acts = {Click(487, 407, "close"), chip},
                             .sends = {"c10397"},
                             .leaves = "chips=0,"});
    }
}

// One unit inside and outside each edge of a button of the chips' window, its corner and size as the step reads them.
std::vector<Act> ButtonEdges(int left, int top, int width, int height)
{
    const int middle = left + width / 2;
    const int half = top + height / 2;
    return {Click(left, half, "left-in"),
            Click(left - 1, half, "left-out"),
            Click(left + width - 1, half, "right-in"),
            Click(left + width, half, "right-out"),
            Click(middle, top, "top-in"),
            Click(middle, top - 1, "top-out"),
            Click(middle, top + height - 1, "bottom-in"),
            Click(middle, top + height, "bottom-out")};
}

void AddTheChipEdges(std::vector<Stretch>& stretches)
{
    const std::string rena = "c105950000";
    const std::string muto = "c1049801";
    const std::string serial = "c1129d";
    stretches.push_back({.name = "muto bordes",
                         .setUp = ChipsWindow(4, 0),
                         .acts = ButtonEdges(485, 220, 120, 24),
                         .sends = {muto, muto, muto, muto}});
    stretches.push_back({.name = "rena bordes",
                         .setUp = ChipsWindow(1, 1),
                         .acts = ButtonEdges(485, 231, 120, 22),
                         .sends = {rena, rena, rena, rena}});
    stretches.push_back({.name = "serie bordes",
                         .setUp = ChipsWindow(3, 0),
                         .acts = ButtonEdges(485, 290, 120, 22),
                         .sends = {serial, serial, serial, serial}});
    // The close button (475 to 499, 395 to 419) closes on its first press: from outside each edge, then from inside.
    constexpr std::array<std::array<int, 4>, 4> Close{
        {{474, 407, 475, 407}, {499, 407, 498, 407}, {487, 394, 487, 395}, {487, 419, 487, 418}}};
    constexpr std::array<std::string_view, 4> Edge{"izquierdo", "derecho", "arriba", "abajo"};
    for (std::size_t edge = 0; edge < Close.size(); ++edge)
    {
        stretches.push_back(
            {.name = std::format("rena cerrar-borde-{}", Edge[edge]),
             .setUp = ChipsWindow(1, 0),
             .acts = {Click(Close[edge][0], Close[edge][1], "out"), Click(Close[edge][2], Close[edge][3], "in")},
             .sends = {"c10397"},
             .leaves = "chips=0,"});
    }
}

void AddTheSerialPresses(std::vector<Stretch>& stretches)
{
    const Act confirm = Click(545, 301, "confirm");
    const Act letters = Type("ABC123DEF456Z", "type");
    stretches.push_back({.name = "serie confirmar",
                         .setUp = ChipsWindow(3, 0),
                         .acts = {letters, confirm, Reply(Packets::SerialResult("premio 12"), "reply")},
                         .sends = {"c1129d"},
                         .box = true,
                         .leaves = "serial=7072656d696f203132"});
    stretches.push_back({.name = "serie inventario-lleno",
                         .setUp =
                             [](EventScene& scene)
                         {
                             ChipsWindow(3, 0)(scene);
                             for (std::size_t cell = 0; cell < Client::Kernel::InventoryColumns * 8; ++cell)
                                 Client::Tests::PutInventoryItem(scene.MutableWorld(), cell, Rena);
                         },
                         .acts = {letters, confirm},
                         .box = true});
    stretches.push_back({.name = "serie letras-que-el-filtro-no-toma",
                         .setUp = ChipsWindow(3, 0),
                         .acts = {Type("ab-_ !9", "type"), Press(Key::Left, "left"), confirm},
                         .sends = {"c1129d"}});
}

// Before the first draw the close button stands at the old corner (0, 0), not at the window's.
void AddTheFirstChipSteps(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "rena primer-paso-cerrar-en-su-sitio",
                         .setUp = ChipsWindow(1, 0),
                         .acts = {Click(487, 407, "out")},
                         .leaves = "chips=1,",
                         .atOnce = true});
    stretches.push_back({.name = "rena primer-paso-cerrar-en-la-esquina-en-cero",
                         .setUp = ChipsWindow(1, 0),
                         .acts = {Click(37, 407, "in")},
                         .sends = {"c10397"},
                         .leaves = "chips=0,",
                         .atOnce = true});
}

// Opening does not move a window's corner, so a window opened again answers before its first draw where the last one
// drew it.
std::vector<Stretch> SecondOpeningScript()
{
    const auto reopen = [](std::function<void(EventScene&)> opener, const ScenePress& shut)
    {
        return [opener = std::move(opener), shut](EventScene& scene)
        {
            opener(scene);
            scene.Run("drawn");
            static_cast<void>(scene.Play(shut));
            opener(scene);
        };
    };
    std::vector<Stretch> stretches;
    stretches.push_back({.name = "rena segunda-apertura-cerrar-en-su-sitio",
                         .setUp = reopen(ChipsWindow(1, 0), *Click(487, 407, "close").press),
                         .acts = {Click(487, 407, "in")},
                         .sends = {"c10397"},
                         .leaves = "chips=0,",
                         .atOnce = true});
    // The mouse is on the UI from the first step: the click does not walk the hero, as it does the first time.
    stretches.push_back({.name = "castillo segunda-apertura",
                         .setUp = reopen(NpcWindow(6, 15, Cloak, 1), *Press(Key::Escape, "esc").press),
                         .acts = {Click(355, 185, "row-1")},
                         .sends = {"c1059a01"},
                         .atOnce = true});
    return stretches;
}

std::vector<Stretch> ChipScript()
{
    std::vector<Stretch> stretches;
    AddTheChipButtons(stretches);
    AddTheChipEdges(stretches);
    AddTheSerialPresses(stretches);
    AddTheFirstChipSteps(stretches);
    return stretches;
}

// The packets of a frame's line.
std::vector<std::string> SentIn(const std::string& line)
{
    constexpr std::string_view Label = " | sent ";
    std::vector<std::string> packets;
    const std::size_t at = line.find(Label);
    if (at == std::string::npos)
        return packets;
    const std::size_t first = at + Label.size();
    std::string_view rest = std::string_view(line).substr(first, line.find(" | ", first) - first);
    while (!rest.empty())
    {
        const std::size_t space = rest.find(' ');
        const std::string_view word = rest.substr(0, space);
        if (word != "-")
            packets.emplace_back(word);
        rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
    }
    return packets;
}

// A button's place on the Right canvas, in its reference units.
struct ButtonPlace
{
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

// The six squares, the seven bridges and the chips' three.
std::vector<ButtonPlace> ButtonPlaces()
{
    std::vector<ButtonPlace> places;
    for (std::size_t row = 0; row < SquareLevel.size(); ++row)
        places.push_back({285.0f, 187.0f + 40.0f * static_cast<float>(row), 140.0f, 35.0f});
    for (std::size_t row = 0; row < BridgeLevel.size(); ++row)
        places.push_back({285.0f, 170.0f + 35.0f * static_cast<float>(row), 140.0f, 30.0f});
    for (const auto& [top, height] : {std::pair{220.0f, 24.0f}, std::pair{231.0f, 22.0f}, std::pair{290.0f, 22.0f}})
        places.push_back({485.0f, top, 120.0f, height});
    return places;
}

// Six vertices of a quad in screen pixels, y from the top, and the colour of its first.
struct PlacedQuad
{
    std::array<glm::vec2, 6> corners{};
    glm::vec4 color{};
};

// The frame's quads in the order drawn: the sprite batch's and a document's, which reach it as the GUI's commands.
std::vector<PlacedQuad> QuadsOf(const Client::Tests::RecordedFrame& frame, Client::Core::PixelSize screen)
{
    const auto height = static_cast<float>(screen.height);
    std::vector<PlacedQuad> quads;
    for (const Client::Tests::FrameEvent& event : frame.events)
    {
        if (event.kind == Client::Tests::FrameEvent::Kind::Quad)
        {
            const Client::Render::Color& color = event.vertices.front().color;
            PlacedQuad quad{.color = {color.red, color.green, color.blue, color.alpha}};
            for (std::size_t corner = 0; corner < quad.corners.size(); ++corner)
                quad.corners[corner] = {event.vertices[corner].x, height - event.vertices[corner].y};
            quads.push_back(quad);
        }
        for (const Client::Tests::RecordedGuiCommand& drawn : event.guiCommands)
        {
            // A ported blend's vertex is the sprites' with y negated; RmlUi's own is already from the top.
            const float origin = Client::Render::UsesSpriteSpace(drawn.command.blend) ? height : 0.0f;
            for (std::size_t first = 0; first + 6 <= drawn.indices.size(); first += 6)
            {
                PlacedQuad quad{.color = drawn.vertices.at(drawn.indices[first]).color};
                for (std::size_t corner = 0; corner < quad.corners.size(); ++corner)
                {
                    const glm::vec2 at = drawn.vertices.at(drawn.indices[first + corner]).position;
                    quad.corners[corner] = at + drawn.command.translation + glm::vec2{0.0f, origin};
                }
                quads.push_back(quad);
            }
        }
    }
    return quads;
}

bool StandsAt(const PlacedQuad& quad, const ButtonPlace& place, const Client::Render::CanvasTransform& right)
{
    glm::vec2 least = quad.corners.front();
    glm::vec2 most = quad.corners.front();
    for (const glm::vec2 corner : quad.corners)
    {
        least = glm::min(least, corner);
        most = glm::max(most, corner);
    }
    const auto closeTo = [](float one, float other) { return std::abs(one - other) < 0.6f; };
    return closeTo(least.x, right.X(place.left)) && closeTo(least.y, right.Y(place.top)) &&
           closeTo(most.x, right.X(place.left + place.width)) && closeTo(most.y, right.Y(place.top + place.height));
}

// The colours of the frame's quads that stand where a button does, in the order drawn: each button's light (hovered,
// closed or pressed). A quad is told by its place, not by its texture, so that a document's is read too.
std::string LightOfTheButtons(const Client::Tests::RecordedFrame& frame, Client::Core::PixelSize screen)
{
    const auto right = Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
    const std::vector<ButtonPlace> places = ButtonPlaces();
    std::string light;
    for (const PlacedQuad& quad : QuadsOf(frame, screen))
    {
        if (std::ranges::none_of(places, [&](const ButtonPlace& place) { return StandsAt(quad, place, right); }))
            continue;
        light += std::format("{:08x}{:08x}{:08x},", std::bit_cast<std::uint32_t>(quad.color.r),
                             std::bit_cast<std::uint32_t>(quad.color.g), std::bit_cast<std::uint32_t>(quad.color.b));
    }
    return light.empty() ? std::string("-") : light;
}

// The ported EDIT handed its text drawer the whole text for each piece of its drawing (the text, the selection and the
// caret), and a document's texts are read from the letters each piece's quad holds: none for the caret's and the
// selection's past the last letter. The serial entry's two empty pieces read as the recorded ones; their quads are
// compared in test_season1_events.
std::string WithTheEditsPieces(std::string line)
{
    const std::size_t texts = line.find(" texts=");
    const std::size_t pieces = texts == std::string::npos ? std::string::npos : line.find("|||", texts);
    if (pieces == std::string::npos || line.find(" chips=3,") == std::string::npos)
        return line;
    const std::size_t from = line.rfind('|', pieces - 1) + 1;
    const std::string typed = line.substr(from, pieces - from);
    return line.replace(pieces, 3, "|" + typed + "|" + typed + "|");
}

class EventPressesTest : public EventScene
{
protected:
    // The colour of each button's quad in the last frame, and EventProbe.
    [[nodiscard]] std::string LightAndState() const
    {
        return "light=" + LightOfTheButtons(m_target.frames.back(), m_target.Screen()) + " " + EventProbe(*this);
    }

    // The left button down and up with no frame for the mouse alone, so that nothing is drawn before the press.
    std::vector<std::string> PressAtOnce(const ScenePress& press, const Client::Tests::Probe& probe)
    {
        MoveTo(press.reference.x, press.reference.y, press.canvas);
        std::vector<std::string> lines;
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine(press.note + " down", probe));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine(press.note + " up", probe));
        return lines;
    }

    // Lesson 14: a press inside an edge ("-in", "in") sends its packet, one outside ("-out", "out") none.
    static void CheckTheEdge(const std::string& stretch, const ScenePress& press, const std::vector<std::string>& lines)
    {
        const bool inside = press.note == "in" || press.note.ends_with("-in");
        if (!inside && press.note != "out" && !press.note.ends_with("-out"))
            return;
        std::size_t sent = 0;
        for (const std::string& line : lines)
        {
            for (const std::string& packet : SentIn(line))
                sent += packet.starts_with("c10518") ? 0u : 1u;
        }
        EXPECT_EQ(sent, inside ? 1u : 0u) << stretch << " / " << press.note;
    }

    // The stretch from a shut scene: its opener, a frame, its acts, and the mouse away for the step after them.
    std::vector<std::string> Play(const Stretch& stretch)
    {
        const Client::Tests::Probe probe = [this](const Client::Tests::GuiScene& /*scene*/) { return LightAndState(); };
        Clear();
        Run("shut");
        stretch.setUp(*this);
        std::vector<std::string> lines{"== " + stretch.name};
        std::vector<Act> acts;
        if (!stretch.atOnce)
        {
            lines.push_back(FrameLine("opened", probe));
            acts.push_back(Away());
        }
        acts.insert(acts.end(), stretch.acts.begin(), stretch.acts.end());
        acts.push_back(Away());
        bool atOnce = stretch.atOnce;
        for (const Act& act : acts)
        {
            if (!act.press)
            {
                Packet(act.reply);
                lines.push_back(FrameLine(act.note, probe));
                continue;
            }
            std::vector<std::string> played =
                atOnce ? PressAtOnce(*act.press, probe) : EventScene::Play(*act.press, probe);
            atOnce = false;
            CheckTheEdge(stretch.name, *act.press, played);
            for (std::string& line : played)
                lines.push_back(std::move(line));
        }
        return lines;
    }

    // Lesson 14: the stretch did what it is named for.
    static void Check(const Stretch& stretch, const std::vector<std::string>& lines)
    {
        std::vector<std::string> sent;
        bool box = false;
        for (std::size_t line = 1; line < lines.size(); ++line)
        {
            for (std::string& packet : SentIn(lines[line]))
            {
                if (!packet.starts_with("c10518"))
                    sent.push_back(std::move(packet));
            }
            box = box || !lines[line].ends_with(" box=0");
        }
        std::vector<std::string> starts;
        for (std::size_t packet = 0; packet < sent.size(); ++packet)
            starts.push_back(packet < stretch.sends.size() ? sent[packet].substr(0, stretch.sends[packet].size())
                                                           : sent[packet]);
        EXPECT_EQ(starts, stretch.sends) << stretch.name;
        EXPECT_EQ(box, stretch.box) << stretch.name;
        EXPECT_NE(lines.back().find(stretch.leaves), std::string::npos) << stretch.name << ": " << lines.back();
    }

    void PlayTheStretches(const std::vector<Stretch>& stretches, std::string_view file, std::string_view header)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            std::vector<std::string> lines = Play(stretch);
            Check(stretch, lines);
            for (std::string& line : lines)
                played.push_back(WithTheEditsPieces(std::move(line)));
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf(file), played, header))
            ADD_FAILURE() << differ;
    }
};

// A document's quads reach the frame as the GUI's commands, with the sprites' own floats and their y negated for the
// ported blends: the first square's button is read there as in the sprite batch.
TEST_F(EventPressesTest, TheButtonsLightIsReadFromADocumentsQuadsToo)
{
    const Client::Core::PixelSize screen = m_target.Screen();
    const auto right = Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
    const float left = right.X(285.0f);
    const float top = right.Y(187.0f) - static_cast<float>(screen.height);
    const float farX = right.X(425.0f);
    const float bottom = right.Y(222.0f) - static_cast<float>(screen.height);
    const glm::vec4 color{1.0f, 0.5f, 0.25f, 1.0f};
    Client::Render::GuiDrawList list;
    const auto mesh = list.AddMesh(
        {{{left, top}, color, {}}, {{farX, top}, color, {}}, {{farX, bottom}, color, {}}, {{left, bottom}, color, {}}},
        {0, 1, 2, 0, 2, 3});
    list.Draw({.mesh = mesh, .texture = {}, .scissor = {}, .blend = Client::Render::GuiBlend::Alpha});
    Client::Tests::RecordedFrame frame;
    frame.events.push_back(Client::Tests::RecordedGuiFlush(list));
    EXPECT_EQ(LightOfTheButtons(frame, screen), "3f8000003f0000003e800000,");
}

TEST_F(EventPressesTest, TheEventNpcWindowPressesReplay)
{
    PlayTheStretches(NpcScript(), "presses-npc.txt", NpcPressesHeader);
}

TEST_F(EventPressesTest, TheChipWindowPressesReplay)
{
    PlayTheStretches(ChipScript(), "presses-fichas.txt", ChipPressesHeader);
}

TEST_F(EventPressesTest, TheSecondOpeningPressesReplay)
{
    PlayTheStretches(SecondOpeningScript(), "presses-despues.txt",
                     "events Task 2: the same for windows opened again (SecondOpeningScript).");
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------
// The rows are the documents' zones (events Task 4)

namespace
{
using Client::Events::EventWindowLayer;

constexpr std::uint8_t TalkDevilSquare = 4;
constexpr std::uint8_t TalkBloodCastle = 6;

std::size_t RowsOf(EventWindowLayer layer)
{
    return layer == EventWindowLayer::DevilSquare ? 6u : 7u;
}

// The original's button of a row: x 285 to 425, from 187 every 40 (35 high) or from 170 every 35 (30 high).
Client::Ui::Rect Original(EventWindowLayer layer, int row)
{
    const bool square = layer == EventWindowLayer::DevilSquare;
    return {.x = 285, .y = square ? 187 + 40 * row : 170 + 35 * row, .width = 140, .height = square ? 35 : 30};
}

class EventZonesTest : public EventScene
{
protected:
    void Talk(std::uint8_t talk, std::uint16_t level)
    {
        Clear();
        TheHero(DarkKnight, level);
        Packet(Packets::NpcTalk(talk));
    }

    void Escape()
    {
        static_cast<void>(Play({.gesture = Gesture::Key, .canvas = Canvas::Right, .key = Key::Escape, .note = {}}));
    }

    void Resize(Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
    }

    [[nodiscard]] Client::Ui::Rect Row(EventWindowLayer layer, int row)
    {
        return Client::Events::EventRowBox(MutableWorld().States().events.windowZones[static_cast<std::size_t>(layer)],
                                           layer, static_cast<std::size_t>(row));
    }

    // The documents answer (they were drawn), and with the original's boxes and window.
    void ExpectTheOriginals(EventWindowLayer layer)
    {
        const Client::Ui::OpenWindowZones& zones =
            MutableWorld().States().events.windowZones[static_cast<std::size_t>(layer)];
        for (int row = 0; row < static_cast<int>(RowsOf(layer)); ++row)
        {
            ASSERT_TRUE(zones(layer == EventWindowLayer::DevilSquare ? "cuadro" : "puente", row).has_value()) << row;
            EXPECT_EQ(Row(layer, row), Original(layer, row)) << row;
        }
        const Client::Kernel::NpcWindowLayouts& layouts = MutableWorld().GameUi().npcLayouts;
        EXPECT_EQ(layouts, Client::Kernel::NpcWindowLayouts{});
    }

    void ExpectTheOriginalsInBoth()
    {
        for (const auto& [talk, layer] : {std::pair{TalkDevilSquare, EventWindowLayer::DevilSquare},
                                          std::pair{TalkBloodCastle, EventWindowLayer::BloodCastle}})
        {
            Talk(talk, 100);
            Run("drawn");
            ExpectTheOriginals(layer);
            Escape();
        }
    }

    // A click at the Right canvas's (x, y), and whether it sent an entry.
    bool ClickSends(float x, float y)
    {
        std::string sent;
        for (const std::string& line :
             Play({.gesture = Gesture::Left, .canvas = Canvas::Right, .reference = {x, y}, .note = "click"}))
            sent += line;
        return sent.find("c1059") != std::string::npos;
    }

    // Whether the last frame drew a quad of `color` (red, green, blue) where a button at `box` is.
    [[nodiscard]] bool ShowsAQuadAt(const Client::Ui::Rect& box, const glm::vec3& color) const
    {
        const auto right = Client::Render::ScreenLayout::For(m_target.Screen()).Transform(Canvas::Right);
        const ButtonPlace place{static_cast<float>(box.x), static_cast<float>(box.y), static_cast<float>(box.width),
                                static_cast<float>(box.height)};
        return std::ranges::any_of(QuadsOf(m_target.frames.back(), m_target.Screen()), [&](const PlacedQuad& quad)
                                   { return StandsAt(quad, place, right) && glm::vec3(quad.color) == color; });
    }
};

TEST_F(EventZonesTest, TheRowZonesAreTheOriginalsAtEverySize)
{
    for (const Client::Core::PixelSize screen :
         {Client::Core::PixelSize{1024, 768}, Client::Core::PixelSize{1920, 1080}, Client::Core::PixelSize{1600, 900}})
    {
        SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
        Resize(screen);
        ExpectTheOriginalsInBoth();
    }
    const Client::Tests::ScopedInterfaceScale larger(150);
    Resize({1920, 1080});
    ExpectTheOriginalsInBoth();
}

// movida moves the sixth square and the seventh bridge 40 units lower, and their windows 20 to the left.
class MovedEventZonesTest : public EventZonesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    void OpenTheSixthSquare()
    {
        Talk(TalkDevilSquare, 400);
        Client::Tests::PutInventoryItem(MutableWorld(), 0, Invitation);
    }

    void OpenTheSeventhBridge()
    {
        constexpr std::uint32_t CloakLevel = 7;
        Talk(TalkBloodCastle, BridgeLevel[6]);
        Client::Tests::PutInventoryItem(MutableWorld(), 0, Cloak, 1, 1, 1, CloakLevel);
    }

    // The window drawn with movida's place for `row` of the layer: its art lit there, the corner, the area of the
    // window and the click.
    void ExpectTheRowMoved(EventWindowLayer layer, int row, const Client::Ui::Rect& moved)
    {
        const float x = static_cast<float>(moved.x) + 35.0f;
        const float y = static_cast<float>(moved.y) + 15.0f;
        MoveTo(x, y, Canvas::Right);
        Run("drawn");
        Run("lit");
        EXPECT_EQ(Row(layer, row), moved);
        EXPECT_EQ(MutableWorld().GameUi().npcWindowX, 240);
        const Client::Kernel::NpcWindowLayouts& layouts = MutableWorld().GameUi().npcLayouts;
        EXPECT_EQ((layer == EventWindowLayer::DevilSquare ? layouts.devilSquare : layouts.bloodCastle).window,
                  (Client::Kernel::LayoutBox{240, 0, 190, 433}));
        // The art and its light: the button's quad at its new place, white with the mouse over it.
        EXPECT_TRUE(ShowsAQuadAt(moved, glm::vec3{1.0f}));
        // The mouse over the window, left of where the original's began.
        MoveTo(245.0f, 100.0f, Canvas::Right);
        Run("over");
        EXPECT_EQ(MutableWorld().GameUi().mouseOnUi, 1);
        // The click: nothing where the original's button was, the entry where it is now.
        const Client::Ui::Rect original = Original(layer, row);
        EXPECT_FALSE(ClickSends(static_cast<float>(original.x) + 70.0f, static_cast<float>(original.y) + 17.0f));
        EXPECT_TRUE(ClickSends(x, y + 8.0f));
    }

    // The window closed and opened again: the original's boxes until it is drawn.
    void ExpectTheOriginalsUntilDrawn(EventWindowLayer layer, int row, const Client::Ui::Rect& moved,
                                      const std::function<void()>& open)
    {
        open();
        Run("drawn");
        ASSERT_EQ(Row(layer, row), moved);
        ASSERT_NE(MutableWorld().GameUi().npcLayouts, Client::Kernel::NpcWindowLayouts{});
        Escape();
        Resize({1600, 900});
        open();
        EXPECT_EQ(Row(layer, row), Original(layer, row));
        EXPECT_EQ(MutableWorld().GameUi().npcLayouts, Client::Kernel::NpcWindowLayouts{});
        Run("again");
        EXPECT_EQ(Row(layer, row), moved);
    }
};

constexpr Client::Ui::Rect MovedSixthSquare{.x = 265, .y = 427, .width = 140, .height = 35};
constexpr Client::Ui::Rect MovedSeventhBridge{.x = 265, .y = 420, .width = 140, .height = 30};

TEST_F(MovedEventZonesTest, AMovedRowMovesItsClick)
{
    OpenTheSixthSquare();
    ExpectTheRowMoved(EventWindowLayer::DevilSquare, 5, MovedSixthSquare);
}

TEST_F(MovedEventZonesTest, AMovedBridgeMovesItsClick)
{
    OpenTheSeventhBridge();
    ExpectTheRowMoved(EventWindowLayer::BloodCastle, 6, MovedSeventhBridge);
}

TEST_F(MovedEventZonesTest, AJustOpenedWindowUsesTheOriginalsBoxes)
{
    ExpectTheOriginalsUntilDrawn(EventWindowLayer::DevilSquare, 5, MovedSixthSquare, [this] { OpenTheSixthSquare(); });
}

TEST_F(MovedEventZonesTest, AJustOpenedBloodCastleUsesTheOriginalsBoxes)
{
    ExpectTheOriginalsUntilDrawn(EventWindowLayer::BloodCastle, 6, MovedSeventhBridge,
                                 [this] { OpenTheSeventhBridge(); });
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------
// The chips' buttons, its window and its items' places are the document's zones (events Task 5)

namespace
{
constexpr std::uint8_t RenaWindow = 1;
constexpr std::uint8_t SerialWindow = 3;
constexpr std::uint8_t MutoWindow = 4;

// The original's rectangles, on the Right canvas.
constexpr Client::Ui::Rect ChipsWindowPlace{.x = 450, .y = 0, .width = 190, .height = 433};
constexpr Client::Ui::Rect ChipButtonPlace{.x = 485, .y = 231, .width = 120, .height = 22};
constexpr Client::Ui::Rect MutoButtonPlace{.x = 485, .y = 220, .width = 120, .height = 24};
constexpr Client::Ui::Rect ConfirmPlace{.x = 485, .y = 290, .width = 120, .height = 22};
constexpr Client::Ui::Rect ClosePlace{.x = 475, .y = 395, .width = 24, .height = 24};

class EventChipZonesTest : public EventZonesTest
{
protected:
    // The window as 94 opens it, with a Rena in the inventory.
    void OpenTheChips(std::uint8_t window)
    {
        Clear();
        TheHero(DarkKnight, 100);
        Client::Tests::PutInventoryItem(MutableWorld(), 0, Rena);
        Packet(Packets::ChipWindow(static_cast<std::uint8_t>(window - 1), 0, {0xffff, 0xffff, 0xffff}));
    }

    [[nodiscard]] const Client::Ui::OpenWindowZones& Zones()
    {
        return MutableWorld().States().events.windowZones[static_cast<std::size_t>(EventWindowLayer::Chips)];
    }

    void ExpectTheChipOriginals()
    {
        for (const std::uint8_t window : {RenaWindow, SerialWindow, MutoWindow})
        {
            SCOPED_TRACE(static_cast<int>(window));
            OpenTheChips(window);
            Run("drawn");
            ASSERT_TRUE(Zones()("ventana", -1).has_value());
            ASSERT_TRUE(Zones()("cerrar", -1).has_value());
            ASSERT_TRUE(Zones()(window == SerialWindow ? "confirmar" : "boton", -1).has_value());
            EXPECT_EQ(Client::Events::ChipWindowBox(Zones()), ChipsWindowPlace);
            EXPECT_EQ(Client::Events::CloseBox(Zones(), {450, 0}), ClosePlace);
            if (window == SerialWindow)
            {
                EXPECT_EQ(Client::Events::ConfirmBox(Zones(), 0), ConfirmPlace);
            }
            else
            {
                EXPECT_EQ(Client::Events::ChipButtonBox(Zones(), window),
                          window == MutoWindow ? MutoButtonPlace : ChipButtonPlace);
            }
            EXPECT_EQ(Client::Events::ChipItemPlace(Zones(), 0), (Client::Ui::Point{540, 298}));
            EXPECT_EQ(Client::Events::ChipItemPlace(Zones(), 1), (Client::Ui::Point{540, 333}));
        }
    }

    // What a left click at the Right canvas's (x, y) sends.
    std::string ClickSent(float x, float y)
    {
        std::string sent;
        for (const std::string& line :
             Play({.gesture = Gesture::Left, .canvas = Canvas::Right, .reference = {x, y}, .note = "click"}))
        {
            for (const std::string& packet : SentIn(line))
                sent += packet.starts_with("c10518") ? std::string() : packet;
        }
        return sent;
    }
};

TEST_F(EventChipZonesTest, TheChipZonesAreTheOriginalsAtEverySize)
{
    for (const Client::Core::PixelSize screen :
         {Client::Core::PixelSize{1024, 768}, Client::Core::PixelSize{1920, 1080}, Client::Core::PixelSize{1600, 900}})
    {
        SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
        Resize(screen);
        ExpectTheChipOriginals();
    }
    const Client::Tests::ScopedInterfaceScale larger(150);
    Resize({1920, 1080});
    ExpectTheChipOriginals();
}

// movida moves the window 20 units left, the confirm button 30 down, the chip button 20 down and the items 30 up.
class MovedEventChipZonesTest : public EventChipZonesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

constexpr Client::Ui::Rect MovedConfirm{.x = 465, .y = 320, .width = 120, .height = 22};
constexpr Client::Ui::Rect MovedChipButton{.x = 465, .y = 251, .width = 120, .height = 22};
constexpr glm::vec3 PressedGray{0.4f, 0.4f, 0.4f};

TEST_F(MovedEventChipZonesTest, AMovedConfirmMovesItsClickAndItsPress)
{
    OpenTheChips(SerialWindow);
    Run("drawn");
    static_cast<void>(Play({.gesture = Gesture::Text, .canvas = Canvas::Right, .note = {}, .text = "AB12"}));
    ASSERT_EQ(Client::Events::ConfirmBox(Zones(), 0), MovedConfirm);
    // The button shows pressed where it is now.
    MoveTo(525.0f, 331.0f, Canvas::Right);
    Run("over");
    EXPECT_FALSE(ShowsAQuadAt(MovedConfirm, PressedGray));
    Button(Client::Input::MouseButton::Left, true);
    Run("pressed");
    EXPECT_TRUE(ShowsAQuadAt(MovedConfirm, PressedGray));
    Button(Client::Input::MouseButton::Left, false);
    Run("released");
    // The click: nothing where the original's button was, the number where it is now.
    EXPECT_EQ(ClickSent(545.0f, 301.0f), "");
    EXPECT_TRUE(ClickSent(525.0f, 331.0f).starts_with("c1129d"));
    // The fill spends a released press on the button where it is now, not where it was.
    Client::Kernel::MouseState& mouse = MutableWorld().Mouse();
    for (const auto& [place, spent] :
         {std::pair{Client::Ui::Point{545, 301}, false}, std::pair{Client::Ui::Point{525, 331}, true}})
    {
        SCOPED_TRACE(place.x);
        mouse.pendingClick = true;
        mouse.releasedClick = true;
        inputs.mouse = place;
        static_cast<void>(DrawThePiece(m_target.Screen()));
        EXPECT_EQ(mouse.pendingClick, !spent);
    }
}

TEST_F(MovedEventChipZonesTest, AMovedButtonMovesItsClick)
{
    OpenTheChips(RenaWindow);
    Run("drawn");
    ASSERT_EQ(Client::Events::ChipButtonBox(Zones(), RenaWindow), MovedChipButton);
    EXPECT_EQ(Client::Events::ChipWindowBox(Zones()),
              (Client::Ui::Rect{.x = 430, .y = 0, .width = 190, .height = 433}));
    EXPECT_EQ(Client::Events::ChipItemPlace(Zones(), 0), (Client::Ui::Point{520, 268}));
    EXPECT_EQ(Client::Events::ChipItemPlace(Zones(), 1), (Client::Ui::Point{520, 303}));
    // The mouse over the window, left of where the original's began.
    MoveTo(435.0f, 100.0f, Canvas::Right);
    Run("over");
    EXPECT_EQ(MutableWorld().GameUi().mouseOnUi, 1);
    EXPECT_EQ(ClickSent(595.0f, 242.0f), "");
    EXPECT_EQ(ClickSent(525.0f, 262.0f).substr(0, 10), "c105950000");
}

// A button of movida's chips' windows: a point of the original's place outside the new one, and one of the new one.
struct MovedButton
{
    const char* name;
    std::uint8_t window;
    Client::Ui::Point original;
    Client::Ui::Point moved;
};

constexpr std::array<MovedButton, 4> MovedButtons{{{"chip", RenaWindow, {595, 242}, {525, 262}},
                                                   {"muto", MutoWindow, {595, 230}, {525, 255}},
                                                   {"confirm", SerialWindow, {545, 301}, {525, 331}},
                                                   {"close", RenaWindow, {490, 405}, {465, 405}}}};

// Each of the four buttons is pressed and clicked where the skin has it, and not where the original had it.
TEST_F(MovedEventChipZonesTest, EachMovedButtonMovesItsPressAndItsClick)
{
    for (const MovedButton& button : MovedButtons)
    {
        SCOPED_TRACE(button.name);
        const bool closes = std::string_view(button.name) == "close";
        OpenTheChips(button.window);
        Run("drawn");
        if (button.window == SerialWindow)
            static_cast<void>(Play({.gesture = Gesture::Text, .canvas = Canvas::Right, .note = {}, .text = "AB12"}));
        // The fill: it spends a released press on a button, and shows the close button's help, only at the new place.
        for (const auto& [place, there] : {std::pair{button.original, false}, std::pair{button.moved, true}})
        {
            SCOPED_TRACE(place.x);
            Client::Kernel::MouseState& mouse = MutableWorld().Mouse();
            mouse.pendingClick = true;
            mouse.releasedClick = true;
            inputs.mouse = place;
            bool helpShown = false;
            const Client::Events::EventWindowPorts ports{
                .show = [&helpShown](EventWindowLayer, const Client::Events::EventWindowViews& views)
                { helpShown = views.chips->closeHelp.shown; }};
            // The piece drawn alone takes the window's ports away: the game's go back for the next frames.
            const Client::Events::EventWindowPorts* const games = MutableWorld().States().events.windowPorts;
            static_cast<void>(DrawThePiece(m_target.Screen(), &ports));
            MutableWorld().States().events.windowPorts = games;
            EXPECT_EQ(mouse.pendingClick, closes || !there);
            EXPECT_EQ(helpShown, closes && there);
            mouse.pendingClick = false;
            mouse.releasedClick = false;
        }
        // The step, with the zones of the last frame.
        const std::string there =
            ClickSent(static_cast<float>(button.original.x), static_cast<float>(button.original.y));
        EXPECT_EQ(there, "");
        EXPECT_NE(MutableWorld().Panels().field78abb00, 0);
        const std::string sent = ClickSent(static_cast<float>(button.moved.x), static_cast<float>(button.moved.y));
        EXPECT_NE(sent, "");
        EXPECT_EQ(MutableWorld().Panels().field78abb00 == 0, closes);
    }
}

TEST_F(MovedEventChipZonesTest, AJustOpenedChipsWindowUsesTheOriginalsBoxes)
{
    OpenTheChips(RenaWindow);
    Run("drawn");
    ASSERT_EQ(Client::Events::ChipButtonBox(Zones(), RenaWindow), MovedChipButton);
    Resize({1600, 900});
    OpenTheChips(RenaWindow);
    EXPECT_EQ(Client::Events::ChipButtonBox(Zones(), RenaWindow), ChipButtonPlace);
    EXPECT_EQ(Client::Events::ChipWindowBox(Zones()), ChipsWindowPlace);
    Run("again");
    EXPECT_EQ(Client::Events::ChipButtonBox(Zones(), RenaWindow), MovedChipButton);
}

// The window's turn writes the inventory's corner: the next step reads it. (That it writes after the inventory's own
// turn is ChipsScenesTest.AnotherWindowsCornerMovesTheInventorysPlaces.)
TEST_F(EventChipZonesTest, TheChipsWriteTheInventorysCorner)
{
    OpenTheChips(RenaWindow);
    Run("drawn");
    EXPECT_EQ(MutableWorld().Hud().inventoryX, 450);
    EXPECT_EQ(MutableWorld().Hud().inventoryY, 0);
}
} // namespace
