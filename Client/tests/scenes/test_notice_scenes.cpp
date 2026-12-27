#include "support/NoticeScenes.h"

#include "Core/PixelSize.h"
#include "Events/EventsState.h"
#include "Kernel/WorldState.h"
#include "Social/DuelView.h"
#include "Tables/ItemCode.h"
#include "Ui/Dialogs.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Tables/ModelSlot.h"
#include "support/EventMaps.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <string_view>
#include <utility>
#include <vector>
#include <iterator>

// Crywolf's interface and contract and the event notices, recorded before anything moves (events Task 16): each
// piece's quads, hand-offs and what it leaves, the real frames' and the presses with what they send (data/notices/).
namespace
{
using Client::Tests::BatchHandOff;
using Client::Tests::DrawnVertex;
using Client::Tests::Gesture;
using Client::Tests::NoticeDrawn;
using Client::Tests::NoticePiece;
using Client::Tests::NoticeScene;
using Client::Tests::NoticeState;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
namespace Packets = Client::Tests::Packets;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "notices" / name;
}

constexpr std::string_view QuadsHeader =
    "events Task 16: per state of Crywolf and the event notices and size, the quads its ported drawing draws between\n"
    "its seams of the whole HUD (texts are quads of the fake letters, named by their pixels) and the batch it leaves.";
constexpr std::string_view HandOffHeader =
    "events Task 16: the batch around each piece, read at its seams of the whole HUD and of the event time after it\n"
    "(support/NoticeScenes.cpp). \"in <state>\" is the batch when the piece starts drawing and \"out <state>\" the "
    "one\n"
    "it leaves, read for stage 11 where stage 12 starts and for the event time where the old windows do. For Crywolf\n"
    "(stage 21) and the contract (stage 26) \"out\" is the drawing's exit from that \"in\", and \"next\" the batch "
    "when the\n"
    "piece after it asks its ports: after the chat input of stage 22, and after the UI's 3D and the grids. \"seeded\"\n"
    "is the same exit from a batch unlike any of the game's (additive, a color of its own): what the piece sets and\n"
    "what it keeps. \"before frame\" and \"after frame\" are a real GuiScene frame's, read at the last GUI point or "
    "end\n"
    "of the 2D before the piece's quads and at the first one after them.";
constexpr std::string_view AfterHeader =
    "events Task 16: per state and size, what the drawing leaves: the calls it makes to rand(), the DC at the piece's\n"
    "exit and after the whole HUD and the event time, Crywolf's interface, the event object, the event time, the\n"
    "outcome, the dialog, the clicks and each text in hex in draw order, after its mode and font. \"seeded\" is the "
    "DC\n"
    "the piece leaves when it gets font 2, text 11223344 and background 55667788.";

struct Records
{
    std::vector<RecordedCase> quads;
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
};

const NoticeState& StateNamed(std::string_view name)
{
    for (const NoticeState& state : Client::Tests::NoticeStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::NoticeStates().front();
}

// The state that holds the drawing of `name`: itself, or the last of its chain of twins.
std::string RootOf(std::string name)
{
    const auto states = Client::Tests::NoticeStates();
    for (std::size_t steps = 0; steps < states.size(); ++steps)
    {
        const std::string& sameAs = StateNamed(name).sameAs;
        if (sameAs.empty())
            break;
        name = sameAs;
    }
    return name;
}

// quads.txt holds one drawing for each set of twins: each twin is checked against its root's, then left out.
void KeepOneOfEachTwins(std::vector<RecordedCase>& quads)
{
    for (const RecordedCase& one : quads)
    {
        const std::string root = RootOf(one.name);
        if (root == one.name)
            continue;
        SCOPED_TRACE(one.name + " is " + root);
        const auto found = std::ranges::find_if(quads, [&root, &one](const RecordedCase& other)
                                                { return other.name == root && other.screen == one.screen; });
        ASSERT_NE(found, quads.end());
        Client::Tests::ExpectTheSameVertices(one.vertices, found->vertices);
    }
    std::erase_if(quads, [](const RecordedCase& one) { return RootOf(one.name) != one.name; });
}

class NoticeRecordingTest : public NoticeScene
{
protected:
    // Every state of the named piece and size.
    void PlayTheStates(NoticePiece piece, Records& records)
    {
        for (const NoticeState& state : Client::Tests::NoticeStates())
        {
            if (state.piece != piece)
                continue;
            for (const Client::Core::PixelSize screen : Screens)
            {
                SCOPED_TRACE(state.name);
                state.open(*this);
                ASSERT_FALSE(HasFailure()) << state.name;
                const NoticeDrawn drawn = DrawThePiece(piece, screen);
                const std::string name = state.name;
                records.quads.push_back(
                    {.name = name, .screen = screen, .vertices = drawn.vertices, .handOff = drawn.out});
                records.handOffs.push_back({.name = "in " + name, .screen = screen, .handOff = drawn.in});
                records.handOffs.push_back({.name = "out " + name, .screen = screen, .handOff = drawn.out});
                if (drawn.next)
                    records.handOffs.push_back({.name = "next " + name, .screen = screen, .handOff = *drawn.next});
                records.handOffs.push_back({.name = "seeded " + name, .screen = screen, .handOff = drawn.seededOut});
                records.after.push_back(std::format("{} {}x{} {}", name, screen.width, screen.height, drawn.after));
                records.after.push_back(
                    std::format("{} {}x{} seeded dc[{}]", name, screen.width, screen.height, drawn.seededDc));
            }
        }
    }

    // The piece's part of the recording.
    void ExpectTheRecorded(NoticePiece piece)
    {
        if (Client::Tests::RecordingGuiData())
            GTEST_SKIP() << "RecordsTheNotices writes the whole recording";
        Records records;
        PlayTheStates(piece, records);
        KeepOneOfEachTwins(records.quads);
        const auto ofThePiece = [piece](std::string_view name)
        {
            for (const std::string_view prefix : {"in ", "out ", "next ", "seeded "})
            {
                if (name.starts_with(prefix))
                    name.remove_prefix(prefix.size());
            }
            if (name.starts_with("before frame") || name.starts_with("after frame"))
                return false;
            const std::string_view first = name.substr(0, name.find(' '));
            return std::ranges::any_of(Client::Tests::NoticeStates(), [piece, first](const NoticeState& state)
                                       { return state.piece == piece && state.name == first; });
        };
        for (const std::string& differ :
             Client::Tests::DifferencesFromTheRecorded(DataOf("quads.txt"), records.quads, ofThePiece))
            ADD_FAILURE() << differ;
        for (const std::string& differ :
             Client::Tests::DifferencesFromTheRecorded(DataOf("handoff.txt"), records.handOffs, ofThePiece))
            ADD_FAILURE() << differ;
        for (const std::string& differ :
             Client::Tests::DifferencesFromTheRecorded(DataOf("after.txt"), records.after, ofThePiece))
            ADD_FAILURE() << differ;
    }
};

TEST_F(NoticeRecordingTest, TheRecordedCountdownsAndPointsAreTodays)
{
    ExpectTheRecorded(NoticePiece::EventObject);
}

TEST_F(NoticeRecordingTest, TheRecordedEventTimesAndOutcomesAreTodays)
{
    ExpectTheRecorded(NoticePiece::Time);
}

TEST_F(NoticeRecordingTest, TheRecordedCrywolfIsTodays)
{
    ExpectTheRecorded(NoticePiece::Crywolf);
}

TEST_F(NoticeRecordingTest, TheRecordedContractIsTodays)
{
    ExpectTheRecorded(NoticePiece::Contract);
}

// ---- the real frames --------------------------------------------------------------------------------------------

// The texts of a recorded line's "texts[..]": each "<mode><font>:<hex>", between semicolons.
std::vector<std::string> TextsIn(const std::string& after)
{
    constexpr std::string_view Label = " texts[";
    std::vector<std::string> texts;
    const std::size_t at = after.find(Label);
    if (at == std::string::npos)
        return texts;
    const std::size_t first = at + Label.size();
    std::string_view rest = std::string_view(after).substr(first, after.rfind(']') - first);
    while (!rest.empty())
    {
        const std::size_t next = rest.find(';');
        const std::string_view one = rest.substr(0, next);
        std::string text;
        for (std::size_t byte = one.find(':') + 1; byte + 1 < one.size(); byte += 2)
        {
            unsigned value = 0;
            std::from_chars(one.data() + byte, one.data() + byte + 2, value, 16);
            text.push_back(static_cast<char>(value));
        }
        texts.push_back(std::move(text));
        rest.remove_prefix(next == std::string_view::npos ? rest.size() : next + 1);
    }
    return texts;
}

// The quads that are no text: a real frame draws its texts as markers.
std::vector<DrawnVertex> ArtOf(std::vector<DrawnVertex> vertices)
{
    std::erase_if(vertices, [](const DrawnVertex& vertex) { return vertex.texture.find("text") != std::string::npos; });
    return vertices;
}

// The pieces with art, found in a real frame by it.
constexpr std::array<std::string_view, 8> ArtFrames{"guerra-gana-el-primero",     "crywolf-estado",
                                                    "crywolf-jefe-vida-50",       "crywolf-aviso-exito-llegado",
                                                    "crywolf-resultado-ganado-5", "crywolf-resultado-con-el-estado",
                                                    "contrato-pregunta",          "contrato-aviso-rechazado"};
// The texts' pieces, read where the duel's score of stage 14 is shown, with stages 12 and 13 idle.
constexpr std::array<std::string_view, 4> TextFrames{"cuenta-01-0s", "cuenta-04-0s", "puntos-sangre-0-meta-100-14min",
                                                     "puntos-caos-46-de-47"};

class NoticeFrameTest : public NoticeRecordingTest
{
protected:
    struct Seen
    {
        BatchHandOff handOff{};
        std::vector<DrawnVertex> art;
    };

    // One real frame with the piece: its art is in it as the recording's draw gives it, one quad after another.
    void PlayAnArtFrame(std::string_view name, Client::Core::PixelSize screen, std::vector<RecordedCase>& handOffs)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& state = StateNamed(name);
        state.open(*this);
        const std::vector<DrawnVertex> own = ArtOf(DrawThePiece(state.piece, screen).vertices);
        ASSERT_FALSE(own.empty()) << name;
        state.open(*this);
        std::vector<Seen> seen;
        const Client::Tests::FakeTextureStore none;
        const auto look = [this, &seen, &none]
        {
            seen.push_back({.handOff = Client::Tests::HandOffOf(m_target.Sprites()),
                            .art = ArtOf(Client::Tests::VerticesOf(
                                m_target.Sprites(), [&none](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::InventoryTextureName(none, slot); }))});
        };
        const auto gui = m_target.onGui;
        m_target.onGui = [&look, &gui](const Client::Render::GuiDrawList& list)
        {
            look();
            gui(list);
        };
        m_target.onFlush = [&look](const Client::Render::SpriteBatch&) { look(); };
        m_target.onFlushModels = [&look](const Client::Render::SpriteBatch&) { look(); };
        Run("real-frame");
        look();
        m_target.onGui = gui;
        m_target.onFlush = nullptr;
        m_target.onFlushModels = nullptr;
        const auto found = std::ranges::find_if(seen, [&own](const Seen& point)
                                                { return !std::ranges::search(point.art, own).empty(); });
        ASSERT_NE(found, seen.end()) << name << ": the frame does not draw the piece as the recording does";
        ASSERT_NE(found, seen.begin()) << name;
        const std::string label(name);
        handOffs.push_back({.name = "before frame " + label, .screen = screen, .handOff = std::prev(found)->handOff});
        handOffs.push_back({.name = "after frame " + label, .screen = screen, .handOff = found->handOff});
    }

    // A real frame read where the duel's score is shown: what stage 11 leaves, the same the recording's HUD reads.
    void PlayATextFrame(std::string_view name, Client::Core::PixelSize screen)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const NoticeState& state = StateNamed(name);
        state.open(*this);
        const NoticeDrawn drawn = DrawThePiece(state.piece, screen);
        state.open(*this);
        const Client::Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Client::Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        state.open(*this);
        std::optional<BatchHandOff> out;
        auto& ports = MutableWorld().States().social.duelPorts;
        const auto saved = ports.show;
        ports.show = [&](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
        {
            if (saved)
                saved(layer, view);
            if (layer == Client::Social::DuelLayer::Score && batch != nullptr)
                out = Client::Tests::HandOffOf(*batch);
        };
        const std::string line = FrameLine("real-frame");
        ports.show = saved;
        m_target.onFlush = nullptr;
        ASSERT_TRUE(out.has_value()) << name;
        EXPECT_EQ(*out, drawn.out) << name;
        const std::vector<std::string> texts = TextsIn(drawn.after);
        ASSERT_FALSE(texts.empty()) << name;
        for (const std::string& text : texts)
        {
            // The match's time ends in the world clock's hundredths, which the real frame runs itself.
            const std::size_t clock = text.rfind(':');
            const std::string expected = clock == std::string::npos ? Client::Tests::Escaped(text) + "|"
                                                                    : Client::Tests::Escaped(text.substr(0, clock + 1));
            EXPECT_NE(line.find(expected), std::string::npos) << name << ": the frame did not draw " << expected;
        }
    }
};

TEST_F(NoticeFrameTest, TheRealFramesHandOverTheRecordedBatches)
{
    std::vector<RecordedCase> handOffs;
    for (const Client::Core::PixelSize screen : Screens)
    {
        for (const std::string_view name : ArtFrames)
        {
            SCOPED_TRACE(name);
            ASSERT_NO_FATAL_FAILURE(PlayAnArtFrame(name, screen, handOffs));
        }
        for (const std::string_view name : TextFrames)
        {
            SCOPED_TRACE(name);
            ASSERT_NO_FATAL_FAILURE(PlayATextFrame(name, screen));
        }
    }
    if (Client::Tests::RecordingGuiData())
        return;
    for (const std::string& differ : Client::Tests::DifferencesFromTheRecorded(
             DataOf("handoff.txt"), handOffs,
             [](std::string_view name) { return name.starts_with("before frame") || name.starts_with("after frame"); }))
        ADD_FAILURE() << differ;
}

// Writes quads.txt, handoff.txt and after.txt: every state and the real frames.
TEST_F(NoticeFrameTest, RecordsTheNotices)
{
    if (!Client::Tests::RecordingGuiData())
        GTEST_SKIP() << "only with " << Client::Tests::RecordVariable << "=1";
    Records records;
    for (const NoticePiece piece :
         {NoticePiece::EventObject, NoticePiece::Time, NoticePiece::Crywolf, NoticePiece::Contract})
        ASSERT_NO_FATAL_FAILURE(PlayTheStates(piece, records));
    for (const Client::Core::PixelSize screen : Screens)
    {
        for (const std::string_view name : ArtFrames)
            ASSERT_NO_FATAL_FAILURE(PlayAnArtFrame(name, screen, records.handOffs));
    }
    KeepOneOfEachTwins(records.quads);
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), records.quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("handoff.txt"), records.handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), records.after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Two states look the same only if one says it is the other's twin, and a declared twin is one.
TEST_F(NoticeRecordingTest, EveryStateDiffersFromItsTwin)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("after.txt"));
    std::map<std::string, std::string> looks;
    for (const NoticeState& state : Client::Tests::NoticeStates())
    {
        std::string look = std::format("{};", static_cast<int>(state.piece));
        for (const RecordedCase& one : quads)
        {
            if (one.name != RootOf(state.name))
                continue;
            for (const DrawnVertex& vertex : one.vertices)
                look += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{}", vertex.bits[0],
                                    vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                    vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
        }
        for (const std::string& line : after)
        {
            const std::size_t texts = line.find(" texts[");
            if (line.starts_with(state.name + " ") && texts != std::string::npos)
                look += line.substr(texts);
        }
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << state.name;
    }
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string root = RootOf(first->first);
        EXPECT_EQ(first->second, looks.at(root)) << first->first << " is not " << root;
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            if (root != RootOf(other->first))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}

// ---- the presses ------------------------------------------------------------------------------------------------

// A press, or a packet or an opener run before a frame, and what it does: the packets the GameServer gets in its
// frames and the idle one after them, each by its start (none: nothing is sent), and what the last of them holds.
struct Act
{
    std::optional<ScenePress> press{};
    std::function<void(NoticeScene&)> run{};
    std::string note;
    std::vector<std::string> sends{};
    std::string then{};
    // `run` is a step alone, with no frame after it.
    bool frameless = false;
};

struct Stretch
{
    std::string name;
    // The recorded state it starts from.
    std::string_view from;
    // What is set before its first frame.
    std::function<void(NoticeScene&)> prepare{};
    std::vector<Act> acts;
};

Act Click(int x, int y, std::string note, std::string then, std::vector<std::string> sends = {})
{
    // The .5 lands on its own unit at 2.25 pixels a unit.
    const ScenePress press{.gesture = Gesture::Left,
                           .canvas = Client::Render::Canvas::Hud,
                           .reference = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
                           .note = note};
    return {.press = press, .note = std::move(note), .sends = std::move(sends), .then = std::move(then)};
}

Act Then(std::string note, std::function<void(NoticeScene&)> run, std::string then)
{
    return {.run = std::move(run), .note = std::move(note), .then = std::move(then)};
}

// A packet alone: the drawing of the next frame writes the trap's area again.
Act Alone(std::string note, std::function<void(NoticeScene&)> run, std::string then)
{
    return {.run = std::move(run), .note = std::move(note), .then = std::move(then), .frameless = true};
}

Act Draw(std::string then)
{
    return Then("draw", [](NoticeScene&) {}, std::move(then));
}

// 0xa7's step with a click at (x, y): no frame can draw that dialog.
Act StepOk(int x, int y, std::string note, std::string then)
{
    return {.run = [x, y](NoticeScene& scene) { scene.StepTheDialog(x, y); },
            .note = std::move(note),
            .then = std::move(then),
            .frameless = true};
}

// The packets of a frame's line; a walk (C1 D3) is as long as its path, and the hero's turn (C1 05 18) is left out.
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
        if (word.starts_with("c1") && word.size() > 6 && word.substr(4, 2) == "d3")
            packets.emplace_back("walk");
        else if (word != "-" && !word.starts_with("c10518"))
            packets.emplace_back(word);
        rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
    }
    return packets;
}

// C1 06 BD 03 with the altar's key 0x13c, big endian.
const std::string SignsTheAltar = "c106bd03013c";

std::vector<Stretch> ContractScript()
{
    const std::string asking = " a44=1 ";
    const std::string noticed = " a44=2 ";
    const std::string shut = " a44=0 ";
    std::vector<Stretch> stretches;
    // The question takes every click on the map: beside its buttons nothing happens and the hero does not walk.
    stretches.push_back(
        {.name = "pregunta si",
         .from = "contrato-pregunta",
         .acts = {Click(250, 265, "yes-left-out", asking), Click(304, 265, "yes-right-out", asking),
                  Click(277, 250, "yes-above-out", asking), Click(277, 280, "yes-below-out", asking),
                  Click(100, 100, "elsewhere", asking), Click(251, 265, "yes-left-in", shut, {SignsTheAltar}),
                  Click(100, 100, "map-takes-when-shut", shut)}});
    stretches.push_back({.name = "pregunta si-por-la-derecha-y-abajo",
                         .from = "contrato-pregunta",
                         .acts = {Click(303, 279, "yes-corner-in", shut, {SignsTheAltar})}});
    stretches.push_back({.name = "pregunta no",
                         .from = "contrato-pregunta",
                         .acts = {Click(330, 265, "no-left-out", asking), Click(384, 265, "no-right-out", asking),
                                  Click(357, 250, "no-above-out", asking), Click(357, 280, "no-below-out", asking),
                                  Click(331, 251, "no-corner-in", noticed), Click(290, 265, "ok-left-out", noticed),
                                  Click(344, 265, "ok-right-out", noticed), Click(317, 250, "ok-above-out", noticed),
                                  Click(317, 280, "ok-below-out", noticed), Click(291, 251, "ok-corner-in", shut)}});
    stretches.push_back({.name = "pregunta no-por-la-derecha",
                         .from = "contrato-pregunta",
                         .acts = {Click(383, 279, "no-corner-in", noticed), Click(343, 279, "ok-corner-in", shut)}});
    stretches.push_back({.name = "pregunta si-con-mascota",
                         .from = "contrato-pregunta",
                         .prepare =
                             [](NoticeScene& scene)
                         {
                             scene.MutableWorld().Hero().pet.model = static_cast<std::uint16_t>(
                                 Client::Tables::Number(Client::Tables::ItemModels::HornOfDinorant));
                         },
                         .acts = {Click(277, 265, "yes", noticed), Click(317, 265, "ok", shut)}});
    for (const auto& [name, from] : std::array<std::pair<std::string_view, std::string_view>, 3>{
             {{"respuesta fallo", "contrato-respuesta-fallo"},
              {"respuesta fallo-por-nivel", "contrato-respuesta-fallo-nivel"},
              {"respuesta firmado", "contrato-respuesta-firmado"}}})
    {
        stretches.push_back({.name = std::string(name), .from = from, .acts = {Click(317, 265, "ok", shut)}});
    }
    // BD 00 to stage 3 keeps the defense and the window. To stage 5 it is not drawn any more, but it stays open and
    // the step still takes its Yes; stage 6 puts the interface back.
    const auto stage = [](std::uint8_t to)
    { return [to](NoticeScene& scene) { scene.Packet(Packets::CrywolfStage(0, to)); }; };
    stretches.push_back({.name = "cambio-de-etapa a-3",
                         .from = "contrato-pregunta",
                         .acts = {Then("bd00-3", stage(3), " crywolf=0,3 "), Click(100, 100, "elsewhere", asking)}});
    stretches.push_back(
        {.name = "cambio-de-etapa a-5",
         .from = "contrato-pregunta",
         .acts = {Then("bd00-5", stage(5), asking), Click(277, 265, "yes-unseen", asking, {SignsTheAltar})}});
    stretches.push_back({.name = "cambio-de-etapa a-6",
                         .from = "contrato-pregunta",
                         .acts = {Then("bd00-6", stage(6), shut), Click(277, 265, "yes-gone", shut)}});
    return stretches;
}

std::vector<Stretch> ResultsScript()
{
    const std::string open = " results=1 ";
    const std::string shut = " results=0 ";
    std::vector<Stretch> stretches;
    // With the results up the UI takes every click; the button closes them inside (300, 354) x (300, 330).
    stretches.push_back({.name = "resultado cerrar",
                         .from = "crywolf-resultado-ganado-5",
                         .acts = {Click(300, 315, "left-out", open), Click(354, 315, "right-out", open),
                                  Click(327, 300, "above-out", open), Click(327, 330, "below-out", open),
                                  Click(100, 100, "elsewhere", open), Click(301, 301, "corner-in", shut),
                                  Click(100, 100, "map-takes-when-shut", shut)}});
    stretches.push_back({.name = "resultado cerrar-por-la-derecha-y-abajo",
                         .from = "crywolf-resultado-ganado-5",
                         .acts = {Click(353, 329, "corner-in", shut)}});
    // The results take the click before the contract's buttons, and their own button closes the contract window too.
    stretches.push_back({.name = "resultado con-contrato",
                         .from = "contrato-pregunta",
                         .prepare =
                             [](NoticeScene& scene)
                         {
                             const std::array<Packets::Ranked, 1> places{{{.name = "Teros", .score = 7}}};
                             scene.Packet(Packets::CrywolfRanking(places));
                         },
                         .acts = {Click(277, 265, "yes-under-results", " a44=1 "), Click(327, 315, "button", " a44=0 "),
                                  Click(277, 265, "yes-gone-with-the-results", " a44=0 ")}});
    // BD 08 opens them in any map, but only map 34 steps them: in another the button does nothing and the hero walks.
    stretches.push_back({.name = "resultado en-lorencia",
                         .from = "crywolf-resultado-en-lorencia",
                         .acts = {Click(327, 315, "button", open)}});
    return stretches;
}

// Dialog 0xa7 has no opener in the client: it is set by hand. Its OK is x 285 to 355 and y 262 to 282, edges inside,
// 18 units above the button the outcome draws.
std::vector<Stretch> OutcomeScript()
{
    const std::string up = " dialog=167 ";
    const std::string cleared = "outcome=0,00000000000000000000,";
    const auto open = [](NoticeScene& scene) { Client::Ui::PushDialog(scene.MutableWorld().Dialogs(), 0xa7); };
    std::vector<Stretch> stretches;
    stretches.push_back({.name = "a-mano-0xa7 fuera",
                         .from = "guerra-gana-el-primero",
                         .prepare = open,
                         .acts = {StepOk(320, 261, "above-out", up), StepOk(320, 283, "below-out", up),
                                  StepOk(284, 270, "left-out", up), StepOk(356, 270, "right-out", up),
                                  StepOk(320, 290, "on-the-art", up), StepOk(320, 262, "top-in", cleared)}});
    for (const auto& [name, x, y] : std::array<std::tuple<std::string_view, int, int>, 3>{
             {{"abajo", 320, 282}, {"izquierda", 285, 270}, {"derecha", 355, 270}}})
    {
        stretches.push_back({.name = std::format("a-mano-0xa7 borde-{}", name),
                             .from = "guerra-con-tiempo",
                             .prepare = open,
                             .acts = {StepOk(x, y, "in", cleared)}});
    }
    return stretches;
}

// A 9B's collapse of the Chaos Castle (state 8 to 10) goes ahead only with the area the points' drawing sets.
std::vector<Stretch> CollapseScript()
{
    const auto nine = [](std::uint8_t state, std::uint16_t kills)
    { return [state, kills](NoticeScene& scene) { scene.Packet(Packets::EventPlayState(state, 840, 47, kills)); }; };
    const auto both = [nine](std::uint8_t first, std::uint8_t second, std::uint16_t kills)
    {
        return [nine, first, second, kills](NoticeScene& scene)
        {
            nine(first, kills)(scene);
            nine(second, kills)(scene);
        };
    };
    std::vector<Stretch> stretches;
    stretches.push_back(
        {.name = "derrumbe antes-y-despues-de-dibujar",
         .from = "puntos-caos-46-de-47",
         .prepare = [](NoticeScene& scene) { scene.MutableWorld().States().events.chaosCastleArea = 0xff; },
         .acts = {Alone("collapse-before-the-drawing", nine(8, 46), " area=255 "), Draw(" area=0 "),
                  Alone("collapse-after-the-drawing", nine(8, 46), " area=1 ")}});
    // Without a frame between the points' packet and the collapse, the area is still the one of the last drawing.
    stretches.push_back({.name = "derrumbe sin-dibujo-entre-los-dos",
                         .from = "puntos-caos-46-de-47",
                         .acts = {Draw(" area=0 "), Alone("points-36-and-second-collapse", both(6, 9, 36), " area=0 "),
                                  Draw(" area=3 "), Alone("second-collapse", nine(9, 36), " area=4 ")}});
    return stretches;
}

constexpr std::string_view PressesHeader =
    "events Task 16: each frame of the presses at 1920 x 1080 (test_notice_scenes.cpp): the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, and NoticeProbe.";

// The frame's line without the keys' states, which no press here moves and are half its length.
std::string WithoutKeys(std::string line)
{
    const std::size_t from = line.find(" keys=");
    const std::size_t to = line.find(" sound=");
    if (from != std::string::npos && to != std::string::npos && from < to)
        line.erase(from, to - from);
    return line;
}

class NoticePressesTest : public NoticeScene
{
protected:
    std::vector<std::string> PlayTheAct(const Stretch& stretch, const Act& act)
    {
        const auto probe = [](const Client::Tests::GuiScene& scene) { return Client::Tests::NoticeProbe(scene); };
        std::vector<std::string> lines;
        if (act.frameless)
        {
            act.run(*this);
            lines.push_back(act.note + " | " + probe(*this));
            // StepTheDialog's click, shown in the line as the step left it: no frame follows to spend it.
            MutableWorld().Mouse().pendingClick = false;
        }
        else if (act.press)
            lines = Play(*act.press, probe);
        else
        {
            act.run(*this);
            lines.push_back(FrameLine(act.note, probe));
        }
        // One idle step after each.
        if (!act.frameless)
            lines.push_back(FrameLine(act.note + " idle", probe));
        std::vector<std::string> sent;
        for (const std::string& line : lines)
        {
            for (std::string& packet : SentIn(line))
                sent.push_back(std::move(packet));
        }
        std::vector<std::string> starts;
        for (std::size_t at = 0; at < sent.size(); ++at)
            starts.push_back(at < act.sends.size() ? sent[at].substr(0, act.sends[at].size()) : sent[at]);
        EXPECT_EQ(starts, act.sends) << stretch.name << " / " << act.note;
        EXPECT_NE(lines.back().find(act.then), std::string::npos)
            << stretch.name << " / " << act.note << " lacks " << act.then << ": "
            << lines.back().substr(lines.back().rfind(" | open="));
        return lines;
    }

    void PlayTheStretches(const std::vector<Stretch>& stretches, std::string_view file)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            StateNamed(stretch.from).open(*this);
            // Where the hero may walk to from the middle of Crywolf is the terrain's: the map stays as the state has
            // it.
            if (stretch.prepare)
                stretch.prepare(*this);
            static_cast<void>(Sent());
            played.push_back("== " + stretch.name);
            for (const Act& act : stretch.acts)
            {
                for (std::string& line : PlayTheAct(stretch, act))
                    played.push_back(WithoutKeys(std::move(line)));
            }
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf(file), played, PressesHeader))
            ADD_FAILURE() << differ;
    }
};

TEST_F(NoticePressesTest, TheNoticePressesReplay)
{
    PlayTheStretches(ContractScript(), "presses-crywolf.txt");
    std::vector<Stretch> results = ResultsScript();
    for (std::vector<Stretch> more : {OutcomeScript(), CollapseScript()})
    {
        for (Stretch& stretch : more)
            results.push_back(std::move(stretch));
    }
    PlayTheStretches(results, "presses-resultado.txt");
}
} // namespace
