#include "Core/Expected.h"
#include "support/CastleScenes.h"
#include "support/EventMaps.h"

#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/OwnInventory.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiParity.h"
#include "support/LinesInPieces.h"
#include "support/GuiScenes.h"
#include "support/GuildScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/StageSeam.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

#include <array>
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
    "castle windows' turn of the panels' table starts and when it returns, and \"stage frame <state>\" when stage 18\n"
    "returns.";
constexpr std::string_view AfterHeader =
    "events Task 6: per state and size, what the drawing leaves: rand(), the three windows (boxes, buttons, taxes,\n"
    "lists, fee), the panels' dialog, the clicks, the NPC corner, the DC, and each measured and drawn text in hex.";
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

// A real frame's states: each window, and each with the panels' dialog open.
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

    // One real frame with `name`'s window: the batch when the windows' turn starts and returns, and when stage 18
    // does.
    void PlayTheFrame(std::string_view name, Client::Core::PixelSize screen, Recording& recording)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        StateNamed(name).open(*this);
        MutableWorld().Mouse().pendingClick = false;
        const auto canvas = Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
        MoveToPixel(canvas.X(100.0f), canvas.Y(100.0f));
        Run("opened");
        const BatchHandOff entry = Entry();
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
            const CastleSeam seam(MutableWorld(), [&] { read(in); }, [&] { read(out); });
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
    // The windows' quads are their documents' (test_season1_castle): here they draw none.
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    ASSERT_EQ(recording.quads.size(), recorded.size());
    for (std::size_t at = 0; at < recorded.size(); ++at)
    {
        RecordedCase& played = recording.quads[at];
        EXPECT_TRUE(played.vertices.empty()) << played.name;
        played.vertices = recorded[at].vertices;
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
    // What the windows look like is their recorded quads.
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    for (const CastleState& state : Client::Tests::CastleStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            state.open(*this);
            const CastleDrawn drawn = DrawThePiece(screen);
            std::vector<DrawnVertex> vertices = drawn.vertices;
            for (const RecordedCase& one : recorded)
            {
                if (one.name == state.name && one.screen == screen)
                    vertices = one.vertices;
            }
            for (const DrawnVertex& vertex : vertices)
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
    // The first act presses in the step right after the opener: no frame drawn before it.
    bool atOnce = false;
    // The size the presses are made at; the state is opened at 1920 x 1080.
    Client::Core::PixelSize screen{1920, 1080};
    // Played and not recorded: what it did is not what the game does, and the frames after keep their rand().
    bool unrecorded = false;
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

Act Drag(int fromY, int toY, std::string note, std::string then, int x = 620)
{
    Act act = On(Gesture::Drag, x, fromY, std::move(note), std::move(then));
    act.press->to = At(x, toY);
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

// PageUp and PageDown move a list by the 18 rows it shows (0x64d090).
void AddTheRegistrationLists(std::vector<Stretch>& stretches)
{
    stretches.push_back({.name = "registro lista-registrados",
                         .from = "registro-5-lista-40",
                         .acts = {Click(540, 181, "row", "listed[36/40"), Wheel(-2.0f, "wheel", "scroll=16"),
                                  Press(Key::PageDown, "page-down", "] listed[36/40 scroll=0 "),
                                  Press(Key::PageUp, "page-up", "listed[36/40 scroll=18 "),
                                  Drag(180, 330, "drag", "listed[36/40 scroll=0 ")}});
    stretches.push_back({.name = "registro lista-inscripciones",
                         .from = "registro-1-lista-40",
                         .acts = {Click(540, 345, "row", "siege[24/40"), Wheel(-2.0f, "wheel", "scroll=16"),
                                  Press(Key::PageDown, "page-down", "siege[24/40 scroll=0 "),
                                  Press(Key::PageUp, "page-up", "siege[24/40 scroll=18 "),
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

// The tabs' left and right edges (x 465 + 54 per tab, 54 wide); their top and bottom are in the stretches above.
void AddTheRegistrationTabEdges(std::vector<Stretch>& stretches)
{
    const auto at = [](int x, std::string_view tab) { return Click(x, 99, std::to_string(x), std::string(tab)); };
    stretches.push_back(
        {.name = "registro solapa-bordes",
         .from = "registro-1-estado",
         .acts = {at(519, "tab=1 state"), at(518, "tab=0 state"), at(519, "tab=1 state"), at(464, "tab=1 state"),
                  at(465, "tab=0 state"), at(572, "tab=1 state"), at(573, "tab=2 state"), at(465, "tab=0 state"),
                  at(627, "tab=0 state"), at(626, "tab=2 state")},
         .sends = {"c103b4", "c103b4"}});
}

// The registered list's rows are 13 high and reach x 614. Its bar takes the mouse 13 units wide from x 616, to the edge
// of the list's own box (470 to 626): 626 drags, 627 does not.
void AddTheListEdges(std::vector<Stretch>& stretches)
{
    const auto row = [](int x, int y, std::string_view selected)
    { return Click(x, y, std::format("{},{}", x, y), std::string(selected)); };
    stretches.push_back(
        {.name = "registro lista-filas-bordes",
         .from = "registro-5-lista-40",
         .acts = {row(540, 177, "listed[36/40"), row(540, 176, "listed[37/40"), row(540, 189, "listed[36/40"),
                  row(540, 190, "listed[35/40"), row(470, 181, "listed[36/40"), row(469, 190, "listed[36/40"),
                  row(614, 190, "listed[35/40"), row(615, 181, "listed[35/40")}});
    stretches.push_back({.name = "registro lista-barra-fuera",
                         .from = "registro-5-lista-40",
                         .acts = {Drag(140, 330, "left-of", "listed[40/40 scroll=22", 615),
                                  Drag(140, 330, "right-of", "listed[40/40 scroll=22", 627)}});
    for (const auto& [name, x] : {std::pair{"izquierdo", 616}, std::pair{"derecho", 626}})
    {
        stretches.push_back({.name = std::format("registro lista-barra-borde-{}", name),
                             .from = "registro-5-lista-40",
                             .acts = {Drag(140, 330, "drag", "listed[40/40 scroll=4", x)}});
    }
}

// One unit outside each edge of a close box (24 square at y 395), then its first and its last unit, which close.
void AddTheCloseEdges(std::vector<Stretch>& stretches, const std::string& name, std::string_view from, int x,
                      const std::string& sent)
{
    stretches.push_back(
        {.name = name + " cerrar-bordes",
         .from = from,
         .acts = {Click(x - 1, 407, "left-out"), Click(x + 24, 407, "right-out"), Click(x + 12, 394, "top-out"),
                  Click(x + 12, 419, "bottom-out"), Click(x, 395, "first-in", "open=00000000")},
         .sends = {sent}});
    stretches.push_back({.name = name + " cerrar-ultima-esquina",
                         .from = from,
                         .acts = {Click(x + 23, 418, "last-in", "open=00000000")},
                         .sends = {sent}});
}

std::vector<Stretch> RegistrationScript()
{
    std::vector<Stretch> stretches;
    AddTheRegistrationTabs(stretches);
    AddTheRegistrationActions(stretches);
    AddTheRegistrationLists(stretches);
    AddTheRegistrationTabEdges(stretches);
    AddTheListEdges(stretches);
    AddTheCloseEdges(stretches, "registro", "registro-1-estado", 475, "c10331");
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
        Packets::CastleUpgraded(GateType, 1, 1, 2), "gate[def=2 ");
    add("senior estatua-recuperacion", "senior-estatua-1", 589, 389, "owner=14 ", "c114b207",
        Packets::CastleUpgraded(StatueType, 1, 2, 2), "rec=2 max=400000");
    add("senior estatua-comprar", "senior-estatua-1-muerta", 544, 261, "owner=11 ", "c10cb205",
        Packets::CastleBought(StatueType, 1), "alive=1] | hunt");
    add("senior estatua-reparar", "senior-estatua-1", 544, 304, "owner=11 ", "c10cb206",
        Packets::CastleRepaired(StatueType, 1, 400000, 400000), "max=400000 life=400000 alive=1] | hunt");
    add("senior estatua-vida", "senior-estatua-1", 589, 353, "owner=12 ", "c114b207",
        Packets::CastleUpgraded(StatueType, 1, 3, 750000), "max=750000");
    add("senior estatua-defensa", "senior-estatua-1", 589, 371, "owner=13 ", "c114b207",
        Packets::CastleUpgraded(StatueType, 1, 1, 2), "def=2 rec=1");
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
                                  Reply(Packets::CastleTaxRate(2, 3), "store", "server=2,3")},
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

// The tabs' edges: x 465 + 40 per tab, y 50 to 65. The draw's art starts two units higher and is taller.
void AddTheSeniorTabEdges(std::vector<Stretch>& stretches)
{
    const auto at = [](int x, int y, std::string_view tab)
    { return Click(x, y, std::format("{},{}", x, y), std::string(tab)); };
    stretches.push_back(
        {.name = "senior solapa-bordes",
         .from = "senior-puerta-1",
         .acts = {at(525, 49, "tab=0 buttons"), at(525, 66, "tab=0 buttons"), at(525, 50, "tab=1 buttons"),
                  at(485, 58, "tab=0 buttons"), at(525, 65, "tab=1 buttons"), at(464, 58, "tab=1 buttons"),
                  at(465, 58, "tab=0 buttons"), at(505, 58, "tab=1 buttons"), at(504, 58, "tab=0 buttons"),
                  at(544, 58, "tab=1 buttons"), at(545, 58, "tab=2 buttons"), at(584, 58, "tab=2 buttons")}});
    stretches.push_back(
        {.name = "senior cuarta-solapa-izquierda", .from = "senior-puerta-1", .acts = {at(585, 58, "tab=3 buttons")}});
    stretches.push_back({.name = "senior cuarta-solapa-derecha",
                         .from = "senior-puerta-1",
                         .acts = {at(625, 58, "tab=0 buttons"), at(624, 58, "tab=3 buttons")}});
}

// Unrecorded, and played only so that the later rand() stays: the inventory is open only beside the craft tab, so on
// the first tab there is no item on the cursor or in the chaos box (AddTheSeniorCraftRefusals records the refusal
// where the game reaches it).
void AddTheSeniorBusyTabs(std::vector<Stretch>& stretches)
{
    const std::vector<Act> tabs{Click(525, 58, "second", "tab=0 buttons"), Click(565, 58, "third", "tab=0 buttons"),
                                Click(605, 58, "fourth", "tab=3 buttons")};
    stretches.push_back({.name = "senior a-mano-item-en-el-cursor",
                         .from = "senior-puerta-1",
                         .acts = tabs,
                         .extra = [](CastleScene& scene) { scene.MutableWorld().Cursor().count = 1; },
                         .unrecorded = true});
    stretches.push_back({.name = "senior a-mano-item-en-la-mezcla",
                         .from = "senior-puerta-1",
                         .acts = tabs,
                         .extra = [](CastleScene& scene) { scene.MutableWorld().NpcGrids().chaosBox[0].id = 0x1c15; },
                         .unrecorded = true});
    stretches.push_back({.name = "senior dejar-la-mezcla-sin-maestro",
                         .from = "senior-mezcla-sin-maestro",
                         .acts = {Click(292, 58, "first", "tab=0 buttons")}});
}

// With an item in the chaos box the craft tab's other three tabs, at x 272 + 40 each with the window at 257, refuse.
// With one on the cursor they do not: the click first puts it back in the inventory, and then the tab is taken, which
// closes the inventory and the window with it. The item goes to the box with the server's answer: grid 3, place 0 and
// the bytes the client sent.
void AddTheSeniorCraftRefusals(std::vector<Stretch>& stretches)
{
    const std::vector<Act> tabs{Click(277, 58, "first", "tab=3 buttons"), Click(317, 58, "second", "tab=3 buttons"),
                                Click(357, 58, "third", "tab=3 buttons")};
    const auto item = [](CastleScene& scene) { Client::Tests::PutInventoryItem(scene.MutableWorld(), 0, 0x1c15); };
    for (const auto& [name, x] : {std::pair{"first", 277}, std::pair{"second", 317}, std::pair{"third", 357}})
    {
        stretches.push_back({.name = std::format("senior item-en-el-cursor-en-la-mezcla {}", name),
                             .from = "senior-mezcla",
                             .acts = {Click(475, 210, "pick", "cursor=1 "), Click(x, 58, name, "open=00000000")},
                             .sends = {"c10387"},
                             .extra = item});
    }
    std::vector<Act> inTheBox{
        Click(475, 210, "pick", "cursor=1 "), Click(282, 122, "drop"),
        Reply(Client::Tests::Bytes({0xc1, 12, 0x24, 3, 0, 0x15, 0, 0, 0, 0, 0xe0, 0}), "moved", "chaos=0:1c15,"),
        On(Gesture::Hover, 282, 122, "over", "chaos=0:1c15,")};
    inTheBox.insert(inTheBox.end(), tabs.begin(), tabs.end());
    stretches.push_back({.name = "senior item-en-la-mezcla",
                         .from = "senior-mezcla",
                         .acts = inTheBox,
                         .sends = {"c10e24"},
                         .extra = item});
}

// The craft tab's grid, cells of 20 from (272, 112), beside the inventory's from (465, 200): the items' numbers and
// models are drawn three units off, from (275, 110).
void AddTheSeniorCraftItems(std::vector<Stretch>& stretches)
{
    stretches.push_back(
        {.name = "senior mezcla-poner-item",
         .from = "senior-mezcla",
         .acts = {Click(475, 210, "pick", "cursor=1 "), Click(282, 122, "drop"), On(Gesture::Hover, 282, 122, "over")},
         .sends = {"c10e24"},
         .extra = [](CastleScene& scene) { Client::Tests::PutInventoryItem(scene.MutableWorld(), 0, 0x1c15); }});
    stretches.push_back({.name = "senior a-mano-mezcla-encima-de-un-item",
                         .from = "a-mano-senior-mezcla-con-items",
                         .acts = {On(Gesture::Hover, 282, 122, "over", "chaos=0:1c15,")}});
}

// The arrows, 13 square from x 607 at y 87, 99, 112 and 124: each pair shares a row, which the upper one takes.
void AddTheTaxArrowEdges(std::vector<Stretch>& stretches)
{
    const auto at = [](int x, int y, std::string_view taxes)
    { return Click(x, y, std::format("{},{}", x, y), std::string(taxes)); };
    stretches.push_back({.name = "senior impuestos-bordes",
                         .from = "senior-impuestos-1",
                         .acts = {at(613, 86, "taxes=1,1"), at(613, 87, "taxes=2,1"), at(613, 99, "taxes=3,1"),
                                  at(613, 100, "taxes=2,1"), at(613, 111, "taxes=1,1"), at(606, 93, "taxes=1,1"),
                                  at(607, 93, "taxes=2,1"), at(619, 93, "taxes=3,1"), at(620, 105, "taxes=3,1"),
                                  at(613, 112, "taxes=3,2"), at(613, 124, "taxes=3,3"), at(613, 125, "taxes=3,2"),
                                  at(613, 136, "taxes=3,1"), at(613, 137, "taxes=3,1")}});
}

std::vector<Stretch> SeniorScript()
{
    std::vector<Stretch> stretches;
    AddTheSeniorUpgrades(stretches);
    AddTheSeniorChoices(stretches);
    AddTheSeniorTaxAndMoney(stretches);
    AddTheSeniorCraftAndClose(stretches);
    AddTheSeniorTabEdges(stretches);
    AddTheSeniorBusyTabs(stretches);
    AddTheTaxArrowEdges(stretches);
    AddTheSeniorCraftItems(stretches);
    AddTheCloseEdges(stretches, "senior", "senior-puerta-1", 475, "c10387");
    AddTheCloseEdges(stretches, "senior mezcla", "senior-mezcla", 282, "c10387");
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
        {.name = "caza cerrada",
         .from = "caza-1-cerrada",
         // The closed entry's button stands ten units lower; it looks disabled and still answers, with one line.
         .acts = {Click(545, 104, "above", "dialog=0 "), Click(545, 114, "enter", "flags=1 "),
                  OnDialog(Client::Ui::PanelOkButton, "ok", "dialog=0 ")}});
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

// The gate's checkbox, (470, 115) 150 x 24: each press inside asks for the change.
void AddTheHuntCheckboxEdges(std::vector<Stretch>& stretches)
{
    const std::string gate = "c105b21f00";
    stretches.push_back({.name = "caza casilla-bordes",
                         .from = "caza-3",
                         .acts = {Click(469, 127, "left-out"), Click(470, 127, "left-in"), Click(619, 127, "right-in"),
                                  Click(620, 127, "right-out"), Click(480, 114, "top-out"), Click(480, 115, "top-in"),
                                  Click(480, 138, "bottom-in"), Click(480, 139, "bottom-out")},
                         .sends = {gate, gate, gate, gate}});
}

void OpenTheRegistration(CastleScene& scene)
{
    scene.TheGuild(MasterStatus, "");
    scene.Packet(Packets::CastleState({}));
}

void OpenTheSenior(CastleScene& scene)
{
    scene.TheGuild(MasterStatus, "");
    constexpr std::array<std::uint8_t, 1> ClosesWithChaos{1};
    scene.Packet(Packets::NpcTalk(12, ClosesWithChaos));
    scene.Packet(Client::Tests::CastleNpcs());
    scene.Packet(Packets::CastleTaxInfo(1, 1, 123456));
}

void OpenTheHunt(CastleScene& scene)
{
    scene.Packet(Packets::HuntZone(3, true, 50000, 300000, 10000));
}

// The window opened by its packets and pressed before its first draw: the step still has the corner at (0, 0), so
// the original's tabs and checkbox are 450 units left of where the window draws them.
void AddTheFirstSteps(std::vector<Stretch>& stretches, Client::Core::PixelSize screen)
{
    const std::string size = std::format(" {}x{}", screen.width, screen.height);
    const auto add = [&](const std::string& name, std::function<void(CastleScene&)> opener, std::vector<Act> acts,
                         std::vector<std::string> sends)
    {
        stretches.push_back({.name = name + size,
                             .from = "",
                             .acts = std::move(acts),
                             .sends = std::move(sends),
                             .extra = std::move(opener),
                             .atOnce = true,
                             .screen = screen});
    };
    // Where the window will draw, the step does not yet count the mouse as on the UI: the click walks the hero.
    add("registro primer-paso-solapa-en-cero", OpenTheRegistration, {Click(96, 99, "second", "tab=1 state")},
        {"c104b203"});
    add("registro primer-paso-solapa-dibujada", OpenTheRegistration, {Click(546, 99, "early", "tab=0 state")},
        {"c104b203", screen.width == 1920 ? "c109d3" : "c108d3", "c10331"});
    add("senior primer-paso-solapa-en-cero", OpenTheSenior, {Click(75, 58, "second", "tab=1 buttons")},
        {"c104b301", "c104b302", "c104b208"});
    add("senior primer-paso-solapa-dibujada", OpenTheSenior, {Click(525, 58, "early", "tab=0 buttons")},
        {"c104b301", "c104b302", "c104b208", screen.width == 1920 ? "c109d3" : "c108d3"});
    add("caza primer-paso-casilla-en-cero", OpenTheHunt, {Click(96, 127, "label")}, {"c105b21f00"});
    add("caza primer-paso-casilla-dibujada", OpenTheHunt, {Click(480, 127, "early")},
        {screen.width == 1920 ? "c109d3" : "c108d3"});
}

// Opening does not move a window's corner, so from the second opening on the step before the first draw answers with
// the corner the last draw left: 450, and 257 for Senior closed on its craft tab.
void AddTheSecondOpenings(std::vector<Stretch>& stretches)
{
    const auto reopen = [](std::function<void(CastleScene&)> opener, std::vector<ScenePress> before)
    {
        return [opener = std::move(opener), before = std::move(before)](CastleScene& scene)
        {
            opener(scene);
            scene.Run("drawn");
            for (const ScenePress& press : before)
                static_cast<void>(scene.Play(press));
            static_cast<void>(scene.Play(*Press(Key::Escape, "esc").press));
            opener(scene);
        };
    };
    stretches.push_back({.name = "registro segunda-apertura",
                         .from = "",
                         .acts = {Click(546, 99, "second", "tab=1 state")},
                         .sends = {"c104b203"},
                         .extra = reopen(OpenTheRegistration, {}),
                         .atOnce = true});
    stretches.push_back({.name = "senior segunda-apertura-tras-la-mezcla",
                         .from = "",
                         .acts = {Click(317, 58, "second", "tab=1 buttons")},
                         .sends = {"c104b301", "c104b302", "c104b208"},
                         .extra = reopen(OpenTheSenior, {*Click(605, 58, "craft").press}),
                         .atOnce = true});
    stretches.push_back({.name = "caza segunda-apertura",
                         .from = "",
                         .acts = {Click(480, 127, "label")},
                         .sends = {"c105b21f00"},
                         .extra = reopen(OpenTheHunt, {}),
                         .atOnce = true});
}

// A press on each window once drawn, at 1024 x 768.
void AddTheSmallScreenPresses(std::vector<Stretch>& stretches)
{
    const Client::Core::PixelSize small{1024, 768};
    stretches.push_back({.name = "registro solapa 1024x768",
                         .from = "registro-1-estado",
                         .acts = {Click(546, 99, "second", "tab=1 state")},
                         .screen = small});
    stretches.push_back({.name = "senior solapa 1024x768",
                         .from = "senior-puerta-1",
                         .acts = {Click(525, 58, "second", "tab=1 buttons")},
                         .screen = small});
    stretches.push_back({.name = "caza casilla 1024x768",
                         .from = "caza-3",
                         .acts = {Click(480, 127, "label")},
                         .sends = {"c105b21f00"},
                         .screen = small});
}

std::vector<Stretch> FirstStepScript()
{
    std::vector<Stretch> stretches;
    AddTheFirstSteps(stretches, {1920, 1080});
    AddTheFirstSteps(stretches, {1024, 768});
    AddTheSmallScreenPresses(stretches);
    return stretches;
}

// 0x64d090: PageUp and PageDown move whichever of the two lists is shown by its 18 rows, once per press, and stop at
// its ends: of 40 rows, 22 are above the first shown.
std::vector<Stretch> PageKeyScript()
{
    std::vector<Stretch> stretches;
    for (const auto& [from, list] : {std::pair{"registro-5-lista-40", "listed[40/40 scroll="},
                                     std::pair{"registro-1-lista-40", "siege[40/40 scroll="}})
    {
        const auto at = [&list](int scroll) { return std::format("{}{} ", list, scroll); };
        stretches.push_back({.name = std::format("{} teclas-de-pagina", from),
                             .from = from,
                             .acts = {Press(Key::PageUp, "first-end", at(22)), Press(Key::PageDown, "down", at(4)),
                                      Press(Key::PageDown, "last-end", at(0)), Press(Key::PageUp, "up", at(18))}});
    }
    return stretches;
}

// Apart from the windows' scripts and played after them, so that theirs keep their rand().
std::vector<Stretch> LaterScript()
{
    std::vector<Stretch> stretches;
    AddTheSecondOpenings(stretches);
    AddTheSeniorCraftRefusals(stretches);
    return stretches;
}

std::vector<Stretch> HuntScript()
{
    std::vector<Stretch> stretches;
    AddTheHuntEntries(stretches);
    AddTheHuntMaster(stretches);
    AddTheHuntCheckboxEdges(stretches);
    AddTheCloseEdges(stretches, "caza", "caza-1-con-zen", 475, "c10331");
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

// The ported drawing handed its text drawer each tab's whole label, and a document's texts are read from the letters
// its quads hold: a label wider than its box has only the columns in view. Their quads are compared in
// test_season1_castle and test_castle_pixels.
std::string WithTheWholeTabLabel(std::string line)
{
    struct Cut
    {
        std::string_view shown;
        std::string_view whole;
    };
    // The registration's first tab, cut at each of the two places it is drawn from, and Senior's four.
    constexpr std::array<Cut, 3> Cuts{{{"|formaciones del Siege|", "|Informaciones del Siege |"},
                                       {"|maciones del Si|", "|Informaciones del Siege |"},
                                       {"|astle gate|rdian stat|justar Taxa|loja do Re|",
                                        "|Castle gate|Guardian statue|Ajustar Taxa|A loja do Rei|"}}};
    for (const Cut& cut : Cuts)
    {
        const std::size_t at = line.find(cut.shown);
        if (at != std::string::npos)
            line.replace(at, cut.shown.size(), cut.whole);
    }
    return line;
}

class CastlePressesTest : public CastleScene
{
protected:
    // A click or a hover at the stretch's size: a frame with the mouse there first, but none `atOnce`, so that
    // nothing is drawn before the button goes down.
    std::vector<std::string> PressAt(const ScenePress& press, Client::Core::PixelSize screen, bool atOnce,
                                     const Client::Tests::Probe& probe)
    {
        const auto canvas = Client::Render::ScreenLayout::For(screen).Transform(press.canvas);
        MoveToPixel(canvas.X(press.reference.x), canvas.Y(press.reference.y));
        std::vector<std::string> lines;
        if (!atOnce)
            lines.push_back(FrameLine(press.note + " move", probe));
        if (press.gesture == Gesture::Hover)
        {
            lines.push_back(FrameLine(press.note + " hover", probe));
            return lines;
        }
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine(press.note + " down", probe));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine(press.note + " up", probe));
        return lines;
    }

    // The frames of one act: a press's, or the packet's one.
    std::vector<std::string> Frames(const Act& act, const Stretch& stretch, bool atOnce,
                                    const Client::Tests::Probe& probe)
    {
        if (act.press)
        {
            // First steps and the small screen only hover and click.
            if (stretch.atOnce || stretch.screen.width != 1920)
                return PressAt(*act.press, stretch.screen, atOnce, probe);
            return CastleScene::Play(*act.press, probe);
        }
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

    void Resize(Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
    }

    // Lesson 14: a press inside an edge ("-in") sends its packet, one outside ("-out") none.
    static void CheckTheEdge(const Stretch& stretch, const Act& act, const std::vector<std::string>& lines)
    {
        const bool inside = act.note.ends_with("-in");
        if (!inside && !act.note.ends_with("-out"))
            return;
        std::size_t sent = 0;
        for (const std::string& line : lines)
        {
            for (const std::string& packet : SentIn(line))
                sent += packet.starts_with("c10518") ? 0u : 1u;
        }
        // The opener's own packet goes in the first press of a stretch at once.
        if (!stretch.atOnce)
        {
            EXPECT_EQ(sent, inside ? 1u : 0u) << stretch.name << " / " << act.note;
        }
    }

    // The stretch from its state: a frame, its acts, and the mouse away for the step after them.
    std::vector<std::string> Play(const Stretch& stretch)
    {
        const auto probe = [](const Client::Tests::GuiScene& scene) { return CastleProbe(scene); };
        if (stretch.from.empty())
            Clear();
        else
            StateNamed(stretch.from).open(*this);
        // The step maps the mouse with the size of the last frame: one at the new size before the opener's packets.
        Resize(stretch.screen);
        if (stretch.atOnce)
            Run("resized");
        if (stretch.extra)
            stretch.extra(*this);
        std::vector<std::string> lines{"== " + stretch.name};
        std::vector<Act> acts;
        if (!stretch.atOnce)
        {
            // What the opener sent goes in this line, and is not the stretch's.
            lines.push_back(FrameLine("opened", probe));
            acts.push_back(Away());
        }
        acts.insert(acts.end(), stretch.acts.begin(), stretch.acts.end());
        acts.push_back(Away());
        bool atOnce = stretch.atOnce;
        for (const Act& act : acts)
        {
            const std::vector<std::string> played = Frames(act, stretch, atOnce, probe);
            atOnce = false;
            CheckTheEdge(stretch, act, played);
            lines.insert(lines.end(), played.begin(), played.end());
            // Lesson 14: the act did what it is named for.
            EXPECT_NE(lines.back().find(act.then), std::string::npos)
                << stretch.name << " / " << act.note << " lacks " << act.then << ": " << lines.back();
        }
        Resize({1920, 1080});
        return lines;
    }

    static void CheckWhatItSent(const Stretch& stretch, const std::vector<std::string>& lines)
    {
        std::vector<std::string> sent;
        for (std::size_t line = stretch.atOnce ? 1 : 2; line < lines.size(); ++line)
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
            if (stretch.unrecorded)
                continue;
            CheckWhatItSent(stretch, lines);
            for (std::string& line : lines)
                played.push_back(WithTheWholeTabLabel(std::move(line)));
        }
        const std::filesystem::path path = DataOf(file);
        played = Client::Tests::JoinedAsRecorded(path, std::move(played));
        for (const std::string& differ : Client::Tests::CompareOrRecord(path, played, PressesHeader))
            ADD_FAILURE() << differ;
    }
};

TEST_F(CastlePressesTest, TheCastlePressesReplay)
{
    PlayTheStretches(RegistrationScript(), "presses-registro.txt");
    PlayTheStretches(SeniorScript(), "presses-senior.txt");
    PlayTheStretches(HuntScript(), "presses-caza.txt");
    PlayTheStretches(FirstStepScript(), "presses-primer-paso.txt");
}

TEST_F(CastlePressesTest, PageUpAndPageDownMoveTheListsByTheirRows)
{
    // Play checks where each press leaves the list.
    for (const Stretch& stretch : PageKeyScript())
        CheckWhatItSent(stretch, Play(stretch));
}

// The refusal with an item on the cursor returns it to the inventory, which dresses the hero: the scene gets the world
// entry's resources. A fixture apart, so that the windows' scripts above keep their scene.
class CastleLaterPressesTest : public CastlePressesTest
{
protected:
    bool LendsTheWorldEntry() const override
    {
        return true;
    }
};

TEST_F(CastleLaterPressesTest, TheSecondOpeningsAndTheCraftRefusalsReplay)
{
    PlayTheStretches(LaterScript(), "presses-despues.txt");
}
} // namespace
