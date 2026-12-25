#include "Core/Expected.h"
#include "Render/SpriteVertex.h"
#include "support/CastleScenes.h"

#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/OwnInventory.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/GuildScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingFrameTarget.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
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
#include <tuple>
#include <utility>
#include <vector>

// The castle's windows (registration, Senior and the hunting ground), recorded before anything moves (events Task 6):
// their quads, hand-offs and what they leave, and the presses on them with what they send.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::CastleDrawn;
using Client::Tests::CastleProbe;
using Client::Tests::CastleScene;
using Client::Tests::CastleState;
using Client::Tests::DrawnVertex;
using Client::Tests::Gesture;
using Client::Tests::MasterStatus;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
namespace Packets = Client::Tests::Packets;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "castle" / name;
}

constexpr std::string_view QuadsHeader =
    "events Task 6: per state of the castle's windows and size, the quads their ported drawing of stage 18 draws (the\n"
    "texts are quads of the fake letters, named by their pixels) and the batch they leave.";
constexpr std::string_view HandOffHeader =
    "events Task 6: the batch at stage 18. \"in <state>\" and \"out <state>\" are the drawing's entry and exit in the\n"
    "recording's harness. \"in frame <state>\" and \"out frame <state>\" are a real GuiScene frame's, read when the\n"
    "castle windows' turn of the panels' table starts and when it returns.";
constexpr std::string_view AfterHeader =
    "events Task 6: per state and size, what the drawing leaves: rand(), the three windows (boxes, buttons, taxes,\n"
    "lists, fee), the panels' dialog, the clicks, the NPC corner, the DC, and each measured and drawn text in hex.\n"
    "The \"next\" lines are a real frame's: the first quad it draws after the windows (its corners as bits, its\n"
    "texture, blend and alpha test) and the texts from there to the batch's next flush.";
constexpr std::string_view PressesHeader =
    "events Task 6: each frame of the presses and replies at 1920 x 1080 (test_castle_scenes.cpp): the state after\n"
    "the step, the rand() after the draw with the texts it drew, the packets the GameServer got, and CastleProbe.";

struct Recording
{
    std::vector<RecordedCase> quads;
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
};

// Stands in the castle windows' turn of stage 18 in the world's panel table and tells the batch before and after.
class CastleSeam final : public Client::Ui::IPanel
{
public:
    CastleSeam(Client::Kernel::WorldState& world, std::function<void()> entered, std::function<void()> left)
        : m_world(world), m_inner(world.PanelTable().WindowOf(Client::Ui::CastleSiegePanel)),
          m_entered(std::move(entered)), m_left(std::move(left))
    {
        m_world.PanelTable().RegisterTheWindows(Client::Ui::CastleSiegePanel, *this);
    }
    ~CastleSeam() override
    {
        m_world.PanelTable().RegisterTheWindows(Client::Ui::CastleSiegePanel, *m_inner);
    }
    CastleSeam(const CastleSeam&) = delete;
    CastleSeam& operator=(const CastleSeam&) = delete;
    CastleSeam(CastleSeam&&) = delete;
    CastleSeam& operator=(CastleSeam&&) = delete;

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

const CastleState& StateNamed(std::string_view name)
{
    for (const CastleState& state : Client::Tests::CastleStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::CastleStates().front();
}

// A real frame's states: each window, and each with the panels' dialog open, which is what draws next.
constexpr std::array<std::string_view, 11> FrameStates{
    "registro-1-registrar", "registro-5-lista-40",
    "senior-puerta-1",      "senior-impuestos-1",
    "senior-mezcla",        "caza-3",
    "caza-1-con-zen",       "registro-dialogo-de-rendirse",
    "senior-dialogo",       "caza-dialogo",
    "registro-5-estado",
};

class CastleRecordingTest : public CastleScene
{
protected:
    void PlayTheStates(Recording& recording)
    {
        for (const CastleState& state : Client::Tests::CastleStates())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                state.open(*this);
                ASSERT_FALSE(HasFailure()) << state.name;
                const BatchHandOff entry = Entry();
                const CastleDrawn drawn = DrawThePiece(screen);
                recording.handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = entry});
                recording.quads.push_back(
                    {.name = state.name, .screen = screen, .vertices = drawn.vertices, .handOff = drawn.out});
                recording.handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawn.out});
                recording.after.push_back(
                    std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawn.after));
            }
        }
    }

    // One real frame with `name`'s window: its hand-offs at the seam, and what the frame draws after it.
    void PlayTheFrame(std::string_view name, Client::Core::PixelSize screen, Recording& recording)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        StateNamed(name).open(*this);
        MutableWorld().Mouse().pendingClick = false;
        // With nothing else open the cursor is what comes next: the same point in every frame.
        MoveTo(100.0f, 100.0f, Canvas::Right);
        Run("opened");
        const BatchHandOff entry = Entry();
        BatchHandOff in{};
        BatchHandOff out{};
        std::array<Client::Render::SpriteVertex, 6> last{};
        bool seen = false;
        {
            const CastleSeam seam(
                MutableWorld(),
                [&]
                {
                    in = Client::Tests::HandOffOf(m_target.Sprites());
                    seen = true;
                },
                [&]
                {
                    out = Client::Tests::HandOffOf(m_target.Sprites());
                    const auto vertices = m_target.Sprites().Vertices();
                    if (vertices.size() >= last.size())
                        std::copy(vertices.end() - 6, vertices.end(), last.begin());
                });
            Run("real-frame");
        }
        ASSERT_TRUE(seen) << name;
        // Lessons 3 and 17: the recorded states enter as a real frame does.
        EXPECT_EQ(in, entry) << name;
        const std::string label(name);
        recording.handOffs.push_back({.name = "in frame " + label, .screen = screen, .handOff = in});
        recording.handOffs.push_back({.name = "out frame " + label, .screen = screen, .handOff = out});
        recording.after.push_back(
            std::format("next {} {}x{} {}", label, screen.width, screen.height, NextAfter(last, name)));
    }

    // The first quad the last frame draws after `last` (the windows' last one), and the texts up to the next flush.
    std::string NextAfter(const std::array<Client::Render::SpriteVertex, 6>& last, std::string_view name) const
    {
        const auto& events = m_target.frames.back().events;
        const auto sameQuad = [&last](const Client::Tests::FrameEvent& event)
        {
            return std::ranges::equal(
                event.vertices, last,
                [](const Client::Render::SpriteVertex& left, const Client::Render::SpriteVertex& right)
                { return left.x == right.x && left.y == right.y && left.u == right.u && left.v == right.v; });
        };
        auto found = std::ranges::find_if(events, sameQuad);
        if (found == events.end())
        {
            ADD_FAILURE() << name << ": the window's last quad is not in the frame";
            return "-";
        }
        std::string next = "quad=none";
        std::string texts;
        for (++found; found != events.end(); ++found)
        {
            using Kind = Client::Tests::FrameEvent::Kind;
            if (found->kind == Kind::Flush && next != "quad=none")
                break;
            if (found->kind == Kind::Text)
                texts += Client::Tests::Escaped(found->text.text) + "|";
            if ((found->kind == Kind::Quad || found->kind == Kind::Text) && next == "quad=none")
            {
                next = "quad=";
                for (const Client::Render::SpriteVertex& vertex : found->vertices)
                    next += std::format("{:08x}.{:08x}.{:08x}.{:08x},", std::bit_cast<std::uint32_t>(vertex.x),
                                        std::bit_cast<std::uint32_t>(vertex.y), std::bit_cast<std::uint32_t>(vertex.u),
                                        std::bit_cast<std::uint32_t>(vertex.v));
                next += std::format(" slot={} blend={} alphaTest={}",
                                    found->texture ? std::to_string(found->texture->value) : std::string("-"),
                                    static_cast<int>(found->blend), found->alphaTest);
            }
        }
        EXPECT_NE(next, "quad=none") << name << ": nothing drawn after the windows";
        return next + " texts=" + (texts.empty() ? std::string("-") : texts);
    }
};

// Every state's quads, hand-offs and leftovers are the recorded, and so are a real frame's at the windows' turn.
TEST_F(CastleRecordingTest, TheRecordedCastleWindowsAreTodays)
{
    Recording recording;
    ASSERT_NO_FATAL_FAILURE(PlayTheStates(recording));
    for (const std::string_view name : FrameStates)
    {
        for (const Client::Core::PixelSize screen : Screens)
            ASSERT_NO_FATAL_FAILURE(PlayTheFrame(name, screen, recording));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), recording.quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("handoff.txt"), recording.handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), recording.after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states look and leave the same only if one says it is the other's twin.
TEST_F(CastleRecordingTest, EveryStateDiffersFromItsTwin)
{
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    for (const CastleState& state : Client::Tests::CastleStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            state.open(*this);
            const CastleDrawn drawn = DrawThePiece(screen);
            for (const DrawnVertex& vertex : drawn.vertices)
                look += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{}", vertex.bits[0],
                                    vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                    vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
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
// ------------------------------------------------------------------------------------------------------------------
// The presses

// A press, a click on one of the panels' dialog's buttons, or a packet of the server followed by its frame.
struct Act
{
    std::optional<ScenePress> press{};
    std::optional<std::size_t> dialogButton{};
    std::vector<std::byte> reply{};
    std::string note{};
    // What the last line of the act holds: the change the act is named for.
    std::string then{};
};

struct Stretch
{
    std::string name;
    // The recorded state it starts from; empty, the cleared scene.
    std::string_view from;
    std::vector<Act> acts;
    // What the GameServer gets, each packet by its start, in order; nothing else but the hero's idle action (0x18).
    std::vector<std::string> sends{};
    std::function<void(CastleScene&)> extra{};
};

// The .5 lands on its own unit at 2.25 pixels a unit.
glm::vec2 At(int x, int y)
{
    return {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
}

Act On(Gesture gesture, int x, int y, std::string note, std::string then = {})
{
    return {.press = ScenePress{.gesture = gesture, .canvas = Canvas::Right, .reference = At(x, y), .note = note},
            .note = note,
            .then = std::move(then)};
}

Act Click(int x, int y, std::string note, std::string then = {})
{
    return On(Gesture::Left, x, y, std::move(note), std::move(then));
}

Act Away()
{
    return On(Gesture::Hover, 100, 100, "away");
}

Act Press(Key key, std::string note, std::string then = {})
{
    return {.press = ScenePress{.gesture = Gesture::Key, .canvas = Canvas::Right, .key = key, .note = note},
            .note = note,
            .then = std::move(then)};
}

Act Type(std::string text, std::string note, std::string then = {})
{
    return {.press = ScenePress{.gesture = Gesture::Text, .canvas = Canvas::Right, .note = note, .text = text},
            .note = note,
            .then = std::move(then)};
}

// Two notches of the wheel towards the user over the middle of the list, or its bar dragged from a row to another.
Act Wheel(float notches, std::string note, std::string then)
{
    Act act = On(Gesture::Wheel, 540, 250, std::move(note), std::move(then));
    act.press->notches = notches;
    return act;
}

Act Drag(int fromY, int toY, std::string note, std::string then)
{
    Act act = On(Gesture::Drag, 620, fromY, std::move(note), std::move(then));
    act.press->to = At(620, toY);
    return act;
}

Act OnDialog(std::size_t button, std::string note, std::string then = {})
{
    return {.dialogButton = button, .note = std::move(note), .then = std::move(then)};
}

Act Reply(std::vector<std::byte> packet, std::string note, std::string then = {})
{
    return {.reply = std::move(packet), .note = std::move(note), .then = std::move(then)};
}

std::vector<std::byte> Answer(std::uint8_t subcode, std::uint8_t result)
{
    return Client::Tests::Bytes({0xc1, 5, 0xb2, subcode, result});
}

// The registration's tabs are 54 wide from x 465, at y 91 to 106; its list is asked for when the third is pressed.
void AddTheRegistrationTabs(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "registro abrir",
                         .from = "",
                         .acts = {Reply(Packets::CastleState({}), "reply", "tab=0 state=1")},
                         .sends = {"c104b203"},
                         .extra = [](CastleScene& scene) { scene.TheGuild(MasterStatus, ""); }});
    stretches.push_back(
        {.name = "registro solapas-estado-1",
         .from = "registro-1-estado",
         .acts = {Click(546, 90, "top-out", "tab=0 state=1"), Click(546, 107, "bottom-out", "tab=0 state=1"),
                  Click(546, 91, "second", "tab=1 state=1"), Click(492, 106, "first", "tab=0 state=1"),
                  Click(600, 99, "third", "tab=2 state=1"), Click(546, 99, "second", "tab=1 state=1")},
         .sends = {"c103b4"}});
    stretches.push_back({.name = "registro solapa-lista-estado-3",
                         .from = "registro-3-estado",
                         .acts = {Click(600, 99, "third", "tab=2 state=3")},
                         .sends = {"c103b4"}});
    stretches.push_back({.name = "registro solapa-lista-estado-5",
                         .from = "registro-5-estado",
                         .acts = {Click(600, 99, "third", "tab=2 state=5")},
                         .sends = {"c103b5"}});
    stretches.push_back({.name = "registro solapa-lista-estado-2",
                         .from = "registro-2-estado",
                         .acts = {Click(600, 99, "third", "tab=2 state=2")}});
}

void AddTheRegistrationActions(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "registro registrar-nivel-bajo",
                         .from = "registro-1-registrar",
                         .acts = {Click(545, 124, "button", "flags=1 ")}});
    stretches.push_back({.name = "registro registrar",
                         .from = "registro-1-registrar",
                         .acts = {Click(545, 124, "button"), Reply(Answer(0x01, 1), "reply", "registered=1")},
                         .sends = {"c104b201"},
                         // By hand: the hero's level, 200, which registering asks for.
                         .extra = [](CastleScene& scene) { scene.MutableWorld().OwnCharacter().level = 200; }});
    stretches.push_back({.name = "registro marca",
                         .from = "registro-3-1-marcas",
                         .acts = {Click(545, 208, "button"), Reply(Packets::CastleMarks(38), "reply", "marks=38")},
                         .sends = {"c105b204"}});
    const Act giveUp = Click(545, 376, "give-up", "owner=7 ");
    stretches.push_back({.name = "registro rendirse",
                         .from = "registro-1-lista-registrado",
                         .acts = {giveUp, OnDialog(Client::Ui::PanelConfirmButton, "yes", "dialog=0 "),
                                  Reply(Answer(0x02, 1), "reply", "registered=0")},
                         .sends = {"c105b20201", "c104b203", "c103b4"}});
    stretches.push_back({.name = "registro rendirse-no",
                         .from = "registro-1-lista-registrado",
                         .acts = {giveUp, OnDialog(Client::Ui::PanelCancelButton, "no", "dialog=0 ")}});
    stretches.push_back({.name = "registro solapa-con-popup",
                         .from = "registro-dialogo-de-rendirse",
                         .acts = {Click(492, 99, "first", "owner=7 ")}});
}

// PageUp and PageDown leave the lists where they are: their step asks for keys the old windows do not read.
void AddTheRegistrationLists(std::vector<Stretch>& stretches)
{
    stretches.push_back(
        {.name = "registro lista-registrados",
         .from = "registro-5-lista-40",
         .acts = {Click(540, 181, "row", "listed[36/40"), Wheel(-2.0f, "wheel", "scroll=16"),
                  Press(Key::PageDown, "page-down", "scroll=16"), Press(Key::PageUp, "page-up", "scroll=16"),
                  Drag(180, 330, "drag", "listed[36/40 scroll=0 ")}});
    stretches.push_back(
        {.name = "registro lista-inscripciones",
         .from = "registro-1-lista-40",
         .acts = {Click(540, 345, "row", "siege[24/40"), Wheel(-2.0f, "wheel", "scroll=16"),
                  Press(Key::PageDown, "page-down", "scroll=16"), Press(Key::PageUp, "page-up", "scroll=16"),
                  Drag(180, 330, "drag", "siege[24/40 scroll=0 ")}});
    stretches.push_back({.name = "registro cerrar",
                         .from = "registro-1-estado",
                         .acts = {Click(487, 407, "close", "open=00000000")},
                         .sends = {"c10331"}});
    stretches.push_back({.name = "registro escape",
                         .from = "registro-1-estado",
                         .acts = {Press(Key::Escape, "esc", "open=00000000")},
                         .sends = {"c10331"}});
}

std::vector<Stretch> RegistrationScript()
{
    std::vector<Stretch> stretches;
    AddTheRegistrationTabs(stretches);
    AddTheRegistrationActions(stretches);
    AddTheRegistrationLists(stretches);
    return stretches;
}

// Each button's popup, its yes and the server's answer; the two records are the first gate and the first statue.
void AddTheSeniorUpgrades(std::vector<Stretch>& stretches)
{
    using Client::CastleSiege::GateType;
    using Client::CastleSiege::StatueType;
    const auto add = [&stretches](std::string name, std::string_view from, int x, int y, std::string owner,
                                  std::string sent, std::vector<std::byte> answer, std::string after)
    {
        stretches.push_back({.name = std::move(name),
                             .from = from,
                             .acts = {Click(x, y, "button", std::move(owner)),
                                      OnDialog(Client::Ui::PanelConfirmButton, "yes", "dialog=0 "),
                                      Reply(std::move(answer), "reply", std::move(after))},
                             .sends = {std::move(sent)}});
    };
    add("senior comprar", "senior-puerta-1-muerta", 544, 261, "owner=8 ", "c10cb205",
        Packets::CastleBought(GateType, 1), "alive=1] statue");
    add("senior reparar", "senior-puerta-1", 544, 289, "owner=8 ", "c10cb206",
        Packets::CastleRepaired(GateType, 1, 500000, 500000), "max=500000 life=500000 alive=1] statue");
    add("senior vida", "senior-puerta-1", 589, 353, "owner=9 ", "c114b207",
        Packets::CastleUpgraded(GateType, 1, 3, 800000), "max=800000");
    add("senior defensa", "senior-puerta-1", 589, 371, "owner=10 ", "c114b207",
        Packets::CastleUpgraded(GateType, 1, 1, 1), "gate[def=1 ");
    add("senior estatua-recuperacion", "senior-estatua-1", 589, 389, "owner=14 ", "c114b207",
        Packets::CastleUpgraded(StatueType, 1, 2, 1), "rec=1 max=400000");
    stretches.push_back(
        {.name = "senior comprar-no",
         .from = "senior-puerta-1-muerta",
         .acts = {Click(544, 261, "button", "owner=8 "), OnDialog(Client::Ui::PanelCancelButton, "no", "dialog=0 ")}});
    stretches.push_back({.name = "senior solapa-con-popup",
                         .from = "senior-dialogo",
                         .acts = {Click(525, 58, "second", "tab=0 buttons")}});
}

// The icons are drawn 4 units above the square that takes the click.
void AddTheSeniorChoices(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "senior puerta-filas",
                         .from = "senior-puerta-1",
                         .acts = {Click(526, 169, "drawn-above", "chosen=0,0"), Click(526, 170, "top", "chosen=1,0"),
                                  Click(562, 193, "bottom", "chosen=2,0"), Click(510, 246, "below", "chosen=2,0"),
                                  Click(510, 245, "bottom", "chosen=3,0")}});
    stretches.push_back({.name = "senior estatua-filas",
                         .from = "senior-estatua-1",
                         .acts = {Click(544, 151, "drawn-above", "chosen=0,0"), Click(544, 152, "top", "chosen=0,1"),
                                  Click(526, 220, "bottom", "chosen=0,2"), Click(562, 221, "below", "chosen=0,2"),
                                  Click(562, 197, "top", "chosen=0,3")}});
    stretches.push_back({.name = "senior solapas",
                         .from = "senior-puerta-1",
                         .acts = {Click(525, 58, "second", "tab=1 buttons"), Click(565, 58, "third", "tab=2 buttons"),
                                  Click(605, 58, "fourth", "senior=257,0"), Click(292, 58, "first", "open=00000000")},
                         .sends = {"c10387"}});
    stretches.push_back(
        {.name = "senior solapa-sin-maestro",
         .from = "senior-sin-maestro",
         .acts = {Click(565, 58, "third", "tab=0 buttons"), Click(605, 58, "fourth", "tab=3 buttons")}});
}

void AddTheSeniorTaxAndMoney(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "senior impuestos",
                         .from = "senior-impuestos-1",
                         .acts = {Click(613, 93, "chaos-up", "taxes=2,1"), Click(613, 105, "chaos-down", "taxes=1,1"),
                                  Click(613, 118, "store-up", "taxes=1,2"), Click(613, 130, "store-down", "taxes=1,1"),
                                  Click(613, 93, "chaos-up", "taxes=2,1"), Click(544, 189, "apply", "owner=15 "),
                                  OnDialog(Client::Ui::PanelConfirmButton, "yes", "dialog=0 "),
                                  Reply(Packets::CastleTaxRate(1, 2), "chaos", "server=2,1"),
                                  Reply(Packets::CastleTaxRate(2, 1), "store", "server=2,1")},
                         .sends = {"c109b20901", "c109b20902"}});
    stretches.push_back({.name = "senior retirar",
                         .from = "senior-impuestos-1",
                         .acts = {Click(544, 329, "withdraw", "owner=16 "), Type("500", "type", "edit=353030"),
                                  OnDialog(Client::Ui::PanelOkButton, "ok", "dialog=0 "),
                                  Reply(Packets::CastleMoneyOut(122956), "reply", "money=122956")},
                         .sends = {"c108b210"}});
}

void AddTheSeniorCraftAndClose(std::vector<Stretch>& stretches)
{
    stretches.push_back(
        {.name = "senior mezclar", .from = "senior-mezcla", .acts = {Click(351, 289, "craft")}, .sends = {"c1048612"}});
    stretches.push_back({.name = "senior mezclar-sin-lugar",
                         .from = "senior-mezcla",
                         .acts = {Click(351, 289, "craft", "texts=Requer 4x5")},
                         .extra = [](CastleScene& scene)
                         {
                             for (std::size_t cell = 0; cell < Client::Kernel::InventoryCellCount; ++cell)
                                 Client::Tests::PutInventoryItem(scene.MutableWorld(), cell, 0x1c15);
                         }});
    for (const auto& [name, from, x, sent] :
         {std::tuple{"senior", "senior-puerta-1", 487, "c10387"}, {"senior mezcla", "senior-mezcla", 294, "c10387"}})
    {
        stretches.push_back({.name = std::string(name) + " cerrar",
                             .from = from,
                             .acts = {Click(x, 407, "close", "open=00000000")},
                             .sends = {sent}});
        stretches.push_back({.name = std::string(name) + " escape",
                             .from = from,
                             .acts = {Press(Key::Escape, "esc", "open=00000000")},
                             .sends = {sent}});
    }
}

std::vector<Stretch> SeniorScript()
{
    std::vector<Stretch> stretches;
    AddTheSeniorUpgrades(stretches);
    AddTheSeniorChoices(stretches);
    AddTheSeniorTaxAndMoney(stretches);
    AddTheSeniorCraftAndClose(stretches);
    return stretches;
}

void AddTheHuntEntries(std::vector<Stretch>& stretches)
{
    stretches.push_back(
        {.name = "caza entrar", .from = "caza-1-con-zen", .acts = {Click(545, 104, "enter")}, .sends = {"c108b905"}});
    for (const std::string_view from : {"caza-1-sin-zen", "caza-1-zen-justo"})
    {
        stretches.push_back(
            {.name = "caza popup " + std::string(from),
             .from = from,
             .acts = {Click(545, 104, "enter", "flags=1 "), OnDialog(Client::Ui::PanelOkButton, "ok", "dialog=0 ")}});
    }
    stretches.push_back(
        {.name = "caza cerrada", .from = "caza-1-cerrada", .acts = {Click(545, 104, "enter", "dialog=0 ")}});
    stretches.push_back({.name = "caza entrar-modo-2",
                         .from = "caza-2",
                         .acts = {Click(545, 114, "enter", "open=00000000")},
                         .sends = {"c108b905", "c10331"}});
}

void AddTheHuntMaster(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "caza precio",
                         .from = "caza-3",
                         .acts = {Click(480, 127, "label"), Reply(Packets::CastleHuntGate(false), "gate", "allowed=0"),
                                  Click(578, 191, "plus", "edited=60000"), Click(578, 211, "minus", "edited=50000"),
                                  Click(578, 191, "plus", "edited=60000"), Click(545, 237, "apply"),
                                  Reply(Packets::CastleTaxRate(3, 60000), "rate", "fee=60000")},
                         .sends = {"c105b21f00", "c109b20903"}});
    stretches.push_back({.name = "caza entrar-modo-3",
                         .from = "caza-3",
                         .acts = {Click(545, 338, "enter", "open=00000000")},
                         .sends = {"c108b905", "c10331"}});
    stretches.push_back({.name = "caza cerrar",
                         .from = "caza-1-con-zen",
                         .acts = {Click(487, 407, "close", "open=00000000")},
                         .sends = {"c10331"}});
    stretches.push_back({.name = "caza escape",
                         .from = "caza-1-con-zen",
                         .acts = {Press(Key::Escape, "esc", "open=00000000")},
                         .sends = {"c10331"}});
    stretches.push_back({.name = "caza cerrar-con-popup",
                         .from = "caza-dialogo",
                         .acts = {Click(487, 407, "close", "open=00000000")},
                         .sends = {"c10331"}});
}

std::vector<Stretch> HuntScript()
{
    std::vector<Stretch> stretches;
    AddTheHuntEntries(stretches);
    AddTheHuntMaster(stretches);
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

class CastlePressesTest : public CastleScene
{
protected:
    // The frames of one act: a press's, or the packet's one.
    std::vector<std::string> Frames(const Act& act, const Client::Tests::Probe& probe)
    {
        if (act.press)
            return CastleScene::Play(*act.press, probe);
        if (!act.dialogButton)
        {
            Packet(act.reply);
            return {FrameLine(act.note, probe)};
        }
        const auto& button = World().Panels().delegated.panelDialog.buttons.at(*act.dialogButton);
        return CastleScene::Play({.gesture = Gesture::Left,
                                  .canvas = Canvas::Hud,
                                  .reference = At(button.base.x + 25, button.base.y + 9),
                                  .note = act.note},
                                 probe);
    }

    // The stretch from its state: a frame, its acts, and the mouse away for the step after them.
    std::vector<std::string> Play(const Stretch& stretch)
    {
        const auto probe = [](const Client::Tests::GuiScene& scene) { return CastleProbe(scene); };
        if (stretch.from.empty())
            Clear();
        else
            StateNamed(stretch.from).open(*this);
        if (stretch.extra)
            stretch.extra(*this);
        std::vector<std::string> lines{"== " + stretch.name};
        // What the opener sent goes in this line, and is not the stretch's.
        lines.push_back(FrameLine("opened", probe));
        std::vector<Act> acts{Away()};
        acts.insert(acts.end(), stretch.acts.begin(), stretch.acts.end());
        acts.push_back(Away());
        for (const Act& act : acts)
        {
            for (std::string& line : Frames(act, probe))
                lines.push_back(std::move(line));
            // Lesson 14: the act did what it is named for.
            EXPECT_NE(lines.back().find(act.then), std::string::npos)
                << stretch.name << " / " << act.note << " lacks " << act.then << ": " << lines.back();
        }
        return lines;
    }

    static void CheckWhatItSent(const Stretch& stretch, const std::vector<std::string>& lines)
    {
        std::vector<std::string> sent;
        for (std::size_t line = 2; line < lines.size(); ++line)
        {
            for (std::string& packet : SentIn(lines[line]))
            {
                if (!packet.starts_with("c10518"))
                    sent.push_back(std::move(packet));
            }
        }
        std::vector<std::string> starts;
        for (std::size_t packet = 0; packet < sent.size(); ++packet)
            starts.push_back(packet < stretch.sends.size() ? sent[packet].substr(0, stretch.sends[packet].size())
                                                           : sent[packet]);
        EXPECT_EQ(starts, stretch.sends) << stretch.name;
    }

    void PlayTheStretches(const std::vector<Stretch>& stretches, std::string_view file)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            std::vector<std::string> lines = Play(stretch);
            CheckWhatItSent(stretch, lines);
            for (std::string& line : lines)
                played.push_back(std::move(line));
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf(file), played, PressesHeader))
            ADD_FAILURE() << differ;
    }
};

TEST_F(CastlePressesTest, TheCastlePressesReplay)
{
    PlayTheStretches(RegistrationScript(), "presses-registro.txt");
    PlayTheStretches(SeniorScript(), "presses-senior.txt");
    PlayTheStretches(HuntScript(), "presses-caza.txt");
}
} // namespace
