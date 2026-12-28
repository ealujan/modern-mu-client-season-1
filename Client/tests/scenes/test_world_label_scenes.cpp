#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The labels over the world recorded before they move to documents (over the world Task 1): each state's quads at both
// sizes (quads.txt), the batch and the DC its piece gets and leaves (handoff.txt), what else it left (after.txt) and
// the press scripts (presses.txt, presses-castle.txt, presses-quiet.txt).
namespace
{
using Client::Core::PixelSize;
using Client::Tests::CompareOrRecord;
using Client::Tests::DrawnLabels;
using Client::Tests::HandOffText;
using Client::Tests::LabelLayer;
using Client::Tests::LabelScreens;
using Client::Tests::LabelState;

constexpr std::string_view QuadsHeader =
    "The quads of each state (support/WorldLabelScenes.h) as the ported code drew them (over the world Task 1), at\n"
    "1024 x 768 and 1920 x 1080: stage 1 of the 2D pass (texto-*), stage 2 (monstruo*, piso-*) or stage 5 of the HUD\n"
    "(barra*; barras-tres-segundo draws the HUD again after barras-tres, without stages 1 and 2, so its DC and\n"
    "durability flag are not a frame's). A text is a quad named by its pixels. The line after each case's quads is "
    "the\n"
    "batch it leaves.";
constexpr std::string_view HandOffHeader =
    "The batch and the DC each state's piece gets (\"in\") and leaves (\"out\"). The \"in\" of a stage 1 or 2 state\n"
    "starts from what a real frame of its size hands its 2D pass (the test reads it there; monstruo-normal's with the\n"
    "chat log in its window). A bar's \"in\" is the HUD's frame at the party's bars and its \"out\" at the status "
    "icons.";
constexpr std::string_view AfterHeader =
    "What each state's piece left: its rand() and the batch after it (color, blend, alphaTest, texture), the queues\n"
    "(texts/bars) before its frame and after, Alt's latch and switch, the targets, the world's width, what stopped "
    "it,\n"
    "the log's errors and the texts it asked for, drawn or not (font:bytes in hex; piso-300-nombres asks for 300 and\n"
    "256 are drawn).";

constexpr std::string_view PressesHeader =
    "The script at 1920 x 1080 on the game scene: each frame's line (GuiScene's, with the texts it drew) and the\n"
    "labels' probe. \"in\" and \"out\" name the pixels on each side of an edge of a pick. The still hero turns to the\n"
    "pointer with a C1 05 18 every 40 steps at most: \"monster top in\", \"item left in\" and the second frame of\n"
    "\"monster by the inventory right in\" are the script's updates 80, 120 and 160.";
constexpr std::string_view CastleHeader =
    "In Chaos Castle at 1920 x 1080, with Alt's names on: a silent NPC picked returns before any name. The lines of\n"
    "presses.txt, with the DC's font after each frame.";
constexpr std::string_view QuietHeader =
    "In Lorencia at 1920 x 1080: a silent NPC's bubble, and the picked monster's name with the chat log out of its\n"
    "window (bold) and in it (normal). The lines of presses.txt, with the DC's font after each frame.";

std::filesystem::path Data(std::string_view file)
{
    return Client::Tests::RecordedDataDir() / "world-labels" / file;
}

struct Drawn
{
    LabelState state;
    PixelSize screen{};
    DrawnLabels labels;
};

class WorldLabelScenesTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    [[nodiscard]] std::vector<Drawn> All() const
    {
        std::vector<Drawn> all;
        for (const LabelState& state : Client::Tests::LabelStates())
        {
            for (const PixelSize screen : LabelScreens)
                all.push_back({state, screen, Client::Tests::DrawnLabelState(state, screen, m_data)});
        }
        return all;
    }

    Client::Tables::GameData m_data;
};

const Drawn* Find(const std::vector<Drawn>& drawn, std::string_view name, PixelSize screen)
{
    const auto found = std::ranges::find_if(drawn, [name, screen](const Drawn& one)
                                            { return one.state.name == name && one.screen == screen; });
    return found == drawn.end() ? nullptr : &*found;
}

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& line : differ)
        ADD_FAILURE() << line;
}

bool Stopped(const Client::Tests::RecordedCase& one)
{
    return one.name == "piso-sin-nombre";
}

bool Stopped(const std::string& line)
{
    return line.starts_with("piso-sin-nombre");
}

// piso-sin-nombre stops, and a piece that stops shows nothing since it fills a view: its quads and texts in the
// recordings are those of the code before, and test_world_label_views.cpp holds what it shows now.
template <typename Played>
void ExpectTheRecordedExceptTheStopped(std::string_view file, std::vector<Played> played, std::string_view header)
{
    if (Client::Tests::RecordingGuiData())
    {
        ExpectNoDifference(CompareOrRecord(Data(file), played, header));
        return;
    }
    std::erase_if(played, [](const Played& one) { return Stopped(one); });
    const auto notStopped = [](std::string_view name) { return !name.starts_with("piso-sin-nombre"); };
    ExpectNoDifference(Client::Tests::DifferencesFromTheRecorded(Data(file), played, notStopped));
}

std::string NameOf(const Drawn& one)
{
    return std::format("{} {}x{}", one.state.name, one.screen.width, one.screen.height);
}

TEST_F(WorldLabelScenesTest, TheRecordedLabelsAreThePortedOnes)
{
    const std::vector<Drawn> drawn = All();
    std::vector<Client::Tests::RecordedCase> quads;
    std::vector<std::string> handOffs;
    std::vector<std::string> after;
    for (const Drawn& one : drawn)
    {
        quads.push_back(one.labels.drawn);
        handOffs.push_back(std::format("{} in {} {} | out {} {}", NameOf(one), HandOffText(one.labels.in),
                                       Client::Tests::GlobalsText(one.labels.inGlobals),
                                       HandOffText(one.labels.drawn.handOff),
                                       Client::Tests::GlobalsText(one.labels.outGlobals)));
        after.push_back(std::format("{}: {}", NameOf(one), one.labels.after));
    }
    ExpectNoDifference(CompareOrRecord(Data("handoff.txt"), handOffs, HandOffHeader));
    ExpectTheRecordedExceptTheStopped("quads.txt", quads, QuadsHeader);
    ExpectTheRecordedExceptTheStopped("after.txt", after, AfterHeader);
}

// The state whose quads a state's group draws.
std::string_view TwinsOf(const LabelState& state)
{
    return state.twin.empty() ? state.name : state.twin;
}

TEST_F(WorldLabelScenesTest, EachStateDiffersFromItsNeighbour)
{
    const std::vector<Drawn> drawn = All();
    for (const Drawn& one : drawn)
    {
        SCOPED_TRACE(NameOf(one));
        ASSERT_FALSE(one.state.twin.empty() && one.state.differsFrom.empty()) << "a state without a neighbour";
        if (!one.state.differsFrom.empty())
        {
            const Drawn* other = Find(drawn, one.state.differsFrom, one.screen);
            ASSERT_NE(other, nullptr) << one.state.differsFrom;
            EXPECT_NE(one.labels.drawn.vertices, other->labels.drawn.vertices) << one.state.differsFrom;
        }
        if (!one.state.twin.empty())
        {
            const Drawn* twin = Find(drawn, one.state.twin, one.screen);
            ASSERT_NE(twin, nullptr) << one.state.twin;
            EXPECT_NE(one.labels.after, twin->labels.after) << "nothing tells them apart";
            // The fake letters draw two texts of one length alike, and the bold font as the normal one.
            EXPECT_EQ(one.labels.drawn.vertices, twin->labels.drawn.vertices) << one.state.twin;
        }
    }
    // The fake letters draw two names of one length alike: what tells any two states apart is the quads or the line.
    for (std::size_t first = 0; first < drawn.size(); ++first)
    {
        for (std::size_t second = first + 1; second < drawn.size(); ++second)
        {
            if (drawn[first].screen != drawn[second].screen)
                continue;
            EXPECT_TRUE(drawn[first].labels.drawn.vertices != drawn[second].labels.drawn.vertices ||
                        drawn[first].labels.after != drawn[second].labels.after)
                << NameOf(drawn[first]) << " and " << NameOf(drawn[second]);
            if (drawn[first].labels.drawn.vertices == drawn[second].labels.drawn.vertices)
            {
                EXPECT_EQ(TwinsOf(drawn[first].state), TwinsOf(drawn[second].state))
                    << NameOf(drawn[first]) << " draws as " << NameOf(drawn[second]) << " and is not its twin";
            }
        }
    }
}

struct Holds
{
    std::string_view state;
    std::vector<std::string_view> parts;
};

// The colour of each rule, on the last quad that its state drew.
void ExpectTheColours(const std::vector<Drawn>& drawn)
{
    constexpr std::array<std::pair<std::string_view, std::array<float, 3>>, 17> Colours{{
        {"piso-zen", {1.0f, 0.8f, 0.1f}},
        {"piso-joya", {1.0f, 0.8f, 0.1f}},
        {"piso-arcangel", {1.0f, 0.1f, 1.0f}},
        {"piso-excelente", {0.1f, 1.0f, 0.5f}},
        {"piso-conjunto", {1.0f, 1.0f, 1.0f}},
        {"piso-nivel-0", {0.7f, 0.7f, 0.7f}},
        {"piso-nivel-bajo", {0.9f, 0.9f, 0.9f}},
        {"piso-nivel-medio", {1.0f, 0.5f, 0.2f}},
        {"piso-nivel-alto", {0.4f, 0.7f, 1.0f}},
        {"piso-nivel-6", {0.4f, 0.7f, 1.0f}},
        {"piso-nivel-7", {1.0f, 0.8f, 0.1f}},
        {"piso-con-suerte", {0.4f, 0.7f, 1.0f}},
        {"piso-blanco", {1.0f, 1.0f, 1.0f}},
        {"piso-hereda-ale", {1.0f, 0.8f, 0.1f}},
        {"piso-hereda-corazon", {1.0f, 0.8f, 0.1f}},
        {"piso-hereda-piedra", {1.0f, 0.8f, 0.1f}},
        {"piso-pergamino", {1.0f, 1.0f, 1.0f}},
    }};
    for (const auto& [name, colour] : Colours)
    {
        for (const PixelSize screen : LabelScreens)
        {
            const Drawn* own = Find(drawn, name, screen);
            ASSERT_NE(own, nullptr) << name;
            ASSERT_FALSE(own->labels.drawn.vertices.empty()) << name;
            const auto& last = own->labels.drawn.vertices.back().color;
            for (std::size_t channel = 0; channel < colour.size(); ++channel)
                EXPECT_EQ(std::bit_cast<float>(last[channel]), colour[channel]) << NameOf(*own) << ' ' << channel;
        }
    }
}

// What a state is named for, read from what it left.
TEST_F(WorldLabelScenesTest, EachStateReachesWhatItIsNamedFor)
{
    const std::vector<Drawn> drawn = All();
    ExpectTheColours(drawn);
    const std::vector<Holds> named{
        {"texto-tres", {"queued=3/0 left=0/0"}},
        {"texto-fuera", {"queued=2/0 left=0/0", "texts[]"}},
        {"texto-64-letras", {"bold:4142434445464748494a4b4c4d4e4f505152535455565758595a6162636465"}},
        {"monstruo", {"width=640", "bold:4172616e61"}},
        {"monstruo-450", {"width=450"}},
        {"monstruo-260", {"width=260"}},
        {"monstruo-negrita", {"bold:4172616e61", "queued=1/0 left=0/0"}},
        {"monstruo-normal", {"normal:4172616e61", "queued=0/0"}},
        {"monstruo-260-largo", {"width=260", "bold:416263646566676869"}},
        {"texto-menos-uno", {"queued=3/0 left=0/0", "texts[]"}},
        {"barras-tres-segundo", {"rand=+0", "queued=0/1 left=0/0"}},
        {"monstruo-acentos", {"bold:417261f1e1"}},
        {"piso-zen", {"alt=1/1", "errors=0"}},
        {"piso-conjunto", {"bold:"}},
        {"piso-joya", {"bold:"}},
        {"piso-pergamino", {"rand=+60"}},
        {"piso-mouse", {"alt=0/0 targets=0,"}},
        {"piso-alt-con-elegido", {"alt=1/1 targets=0,"}},
        {"piso-300-nombres", {"errors=1"}},
        {"piso-sin-nombre", {"stopped=[0x5ba95b", "texts[]"}},
        {"barras-tres", {"rand=+0", "queued=0/3 left=0/1"}},
    };
    for (const Holds& one : named)
    {
        for (const PixelSize screen : LabelScreens)
        {
            const Drawn* own = Find(drawn, one.state, screen);
            ASSERT_NE(own, nullptr) << one.state;
            for (const std::string_view part : one.parts)
                EXPECT_NE(own->labels.after.find(part), std::string::npos)
                    << NameOf(*own) << " without " << part << ": " << own->labels.after;
        }
    }
    for (const Drawn& one : drawn)
    {
        const std::size_t quads = one.labels.drawn.vertices.size() / 6;
        const bool nothing = one.state.name == "texto-nada" || one.state.name == "texto-fuera" ||
                             one.state.name == "texto-menos-uno" || one.state.name == "piso-sin-nombre";
        EXPECT_EQ(quads == 0, nothing) << NameOf(one) << ": " << quads;
        if (one.state.name == "piso-300-nombres")
        {
            EXPECT_EQ(quads, 256u) << NameOf(one);
        }
    }
}

// A quad's box in pixels from the top left corner.
struct Box
{
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;
};

std::vector<Box> BoxesOf(const Drawn& one)
{
    const float height = static_cast<float>(one.screen.height);
    std::vector<Box> boxes;
    const auto& vertices = one.labels.drawn.vertices;
    for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
    {
        Box box{.left = 1e9f, .top = 1e9f, .right = -1e9f, .bottom = -1e9f};
        for (std::size_t at = first; at < first + 6; ++at)
        {
            const float x = std::bit_cast<float>(vertices[at].bits[0]);
            const float y = height - std::bit_cast<float>(vertices[at].bits[1]);
            box = {std::min(box.left, x), std::min(box.top, y), std::max(box.right, x), std::max(box.bottom, y)};
        }
        boxes.push_back(box);
    }
    return boxes;
}

class WorldLabelEdgesTest : public WorldLabelScenesTest
{
protected:
    [[nodiscard]] Drawn Draw(std::string_view name, PixelSize screen) const
    {
        const auto states = Client::Tests::LabelStates();
        const auto state = std::ranges::find_if(states, [name](const LabelState& one) { return one.name == name; });
        EXPECT_NE(state, states.end()) << name;
        return {*state, screen, Client::Tests::DrawnLabelState(*state, screen, m_data)};
    }

    // The left pixel of each text of a state, at each of the two sizes.
    void ExpectTheLefts(std::string_view name, const std::array<std::vector<float>, 2>& lefts) const
    {
        for (std::size_t size = 0; size < LabelScreens.size(); ++size)
        {
            const Drawn one = Draw(name, LabelScreens[size]);
            std::vector<float> found;
            for (const Box& box : BoxesOf(one))
                found.push_back(box.left);
            EXPECT_EQ(found, lefts[size]) << NameOf(one);
        }
    }
};

struct BarPlace
{
    std::string_view state;
    // The bar's corner in 640 x 480, of each bar that the frame draws.
    std::vector<std::pair<float, float>> corners;
};

// 0x5a6af0: past 640 the bar goes back to 640 - 55 and past 433 to 433 - 7; below 0 to 0.
TEST_F(WorldLabelEdgesTest, EachBarStandsWhereItsClampPutsIt)
{
    const std::vector<BarPlace> places{
        {"barra-derecha-611", {{586.0f, 112.0f}}},   {"barra-derecha-612", {{585.0f, 122.0f}}},
        {"barra-derecha", {{585.0f, 212.0f}}},       {"barra-abajo-415", {{75.0f, 427.0f}}},
        {"barra-abajo-416", {{95.0f, 426.0f}}},      {"barra-abajo", {{295.0f, 426.0f}}},
        {"barra-izquierda-25", {{0.0f, 212.0f}}},    {"barra-izquierda-24", {{0.0f, 222.0f}}},
        {"barra-arriba-12", {{175.0f, 0.0f}}},       {"barra-arriba-13", {{195.0f, 0.0f}}},
        {"barra-negativa", {{0.0f, 0.0f}}},          {"barras-tres", {{295.0f, 212.0f}, {95.0f, 112.0f}}},
        {"barras-tres-segundo", {{495.0f, 312.0f}}},
    };
    for (const BarPlace& place : places)
    {
        for (const PixelSize screen : LabelScreens)
        {
            const Drawn one = Draw(place.state, screen);
            const std::vector<Box> boxes = BoxesOf(one);
            // A bar is its shadow, its frame, its back and its fill.
            ASSERT_EQ(boxes.size(), place.corners.size() * 4) << NameOf(one);
            for (std::size_t bar = 0; bar < place.corners.size(); ++bar)
            {
                const Box& frame = boxes[bar * 4 + 1];
                EXPECT_NEAR(frame.left * 640.0f / static_cast<float>(screen.width), place.corners[bar].first, 0.01f)
                    << NameOf(one) << " bar " << bar;
                EXPECT_NEAR(frame.top * 480.0f / static_cast<float>(screen.height), place.corners[bar].second, 0.01f)
                    << NameOf(one) << " bar " << bar;
            }
        }
    }
}

// A text's box is held inside the left and the right edge, at 1024 x 768 and at 1920 x 1080.
TEST_F(WorldLabelEdgesTest, TheTextsAndTheFloorNamesAreHeldAtTheSides)
{
    ExpectTheLefts("texto-borde-derecho", {{{897, 898, 898, 898}, {1737, 1740, 1794, 1794}}});
    ExpectTheLefts("texto-borde-izquierdo", {{{0, 0, 0, 0}, {0, 0, 51, 54}}});
    ExpectTheLefts("piso-por-la-derecha", {{{972, 976, 976, 976}, {1848, 1860, 1872, 1872}}});
    ExpectTheLefts("piso-por-la-izquierda", {{{0, 0, 0, 1}, {0, 0, 12, 24}}});
}

// Above and below nothing is held: a name leaves the screen.
TEST_F(WorldLabelEdgesTest, TheNamesAndTheTextsLeaveTheScreenAboveAndBelow)
{
    for (const PixelSize screen : LabelScreens)
    {
        const auto height = static_cast<float>(screen.height);
        const auto width = static_cast<float>(screen.width);
        const std::vector<Box> top = BoxesOf(Draw("piso-por-arriba", screen));
        ASSERT_EQ(top.size(), 2u);
        EXPECT_LT(top[0].top, 0.0f);
        EXPECT_GE(top[1].top, 0.0f);
        const std::vector<Box> bottom = BoxesOf(Draw("piso-por-abajo", screen));
        ASSERT_EQ(bottom.size(), 3u);
        EXPECT_LE(bottom[0].bottom, height);
        // At 768 the second ends on the last row.
        EXPECT_EQ(bottom[1].bottom, screen.height == 768 ? height : 1077.0f);
        EXPECT_GT(bottom[2].bottom, height);
        const std::vector<Box> floor = BoxesOf(Draw("piso-fuera", screen));
        ASSERT_EQ(floor.size(), 2u);
        EXPECT_EQ(floor[0].right, width);
        EXPECT_GE(floor[1].top, height);
        const std::vector<Box> past = BoxesOf(Draw("texto-pasado", screen));
        ASSERT_EQ(past.size(), 3u);
        EXPECT_EQ(past[0].right, width);
        EXPECT_EQ(past[1].right, width);
        EXPECT_GE(past[2].top, height);
        const std::vector<Box> longName = BoxesOf(Draw("monstruo-260-largo", screen));
        ASSERT_EQ(longName.size(), 1u);
        EXPECT_GT(longName[0].left, 0.0f);
        EXPECT_LT(longName[0].right, width * 260.0f / 640.0f);
    }
}

TEST_F(WorldLabelEdgesTest, TheHandOffsAreARealFrames)
{
    for (const PixelSize screen : LabelScreens)
    {
        SCOPED_TRACE(screen.width);
        const Client::Tests::RealFrameSeams real = Client::Tests::ReadTheRealFrames(screen);
        const DrawnLabels text = Draw("texto-uno", screen).labels;
        EXPECT_EQ(real.afterTheLastCursor, text.in);
        EXPECT_EQ(real.atStageOne, text.in);
        EXPECT_EQ(real.globals, text.inGlobals)
            << Client::Tests::GlobalsText(real.globals) << " / " << Client::Tests::GlobalsText(text.inGlobals);
        const DrawnLabels monster = Draw("monstruo-normal", screen).labels;
        EXPECT_EQ(real.atStageOneWithTheLogInItsWindow, monster.in);
        // The DC's color there is the notices' blink, of either frame; no label draws with it.
        Client::Tests::LabelGlobals window = real.globalsWithTheLogInItsWindow;
        const std::uint32_t blink = Client::Render::BitsOf(window.colors.text);
        EXPECT_TRUE(blink == 0x8050c8ffu || blink == 0xff50c8ffu) << blink;
        window.colors.text = monster.inGlobals.colors.text;
        EXPECT_EQ(window, monster.inGlobals) << Client::Tests::GlobalsText(real.globalsWithTheLogInItsWindow) << " / "
                                             << Client::Tests::GlobalsText(monster.inGlobals);
        EXPECT_NE(real.globals.font, real.globalsWithTheLogInItsWindow.font);
        EXPECT_EQ(real.atThePartyWithNoNames, Draw("barra-3", screen).labels.in);
        // The HUD's first stages set the white again, so a name's colour ends at its own quad.
        EXPECT_EQ(real.theZenName, Draw("piso-zen", screen).labels.drawn.handOff);
        EXPECT_EQ(real.atThePartyAfterAZenName, Draw("barra-3", screen).labels.in);
    }
}

// The documents draw over the scene and under the HUD: the texts and then the names are the first of the interface's
// flushes. A frame without labels draws none: the last view does not stay.
TEST_F(WorldLabelScenesTest, TheLabelsAreDrawnBetweenTheSceneAndTheHud)
{
    const Client::Tests::LabelFlushes flushes = Client::Tests::ReadTheLabelFlushes();
    ASSERT_GT(flushes.withLabels.size(), 2u);
    EXPECT_EQ(flushes.withLabels[0], 1u) << "the gate's text";
    EXPECT_EQ(flushes.withLabels[1], 2u) << "the two piles of two amounts";
    EXPECT_EQ(std::ranges::count(flushes.withLabels, 0u), std::ssize(flushes.withLabels) - 2);
    ASSERT_EQ(flushes.withABar.size(), 1u) << "the life stone's bar";
    EXPECT_GT(flushes.withABar.front(), 1u) << "after the names";
    ASSERT_FALSE(flushes.without.empty());
    EXPECT_EQ(std::ranges::count(flushes.without, 0u), std::ssize(flushes.without));
}

// The damage numbers are drawn in the world's pass, and over it the queued texts, the names and the life bars: a
// number, a name and a bar that overlap keep that order.
TEST_F(WorldLabelScenesTest, TheLabelsAndTheDamageNumbersKeepTheirOrder)
{
    const Client::Tests::OverTheWorld drawn = Client::Tests::ReadTheOrderOverTheWorld();
    ASSERT_TRUE(drawn.damage && drawn.texts && drawn.names && drawn.bar)
        << drawn.damage.has_value() << drawn.texts.has_value() << drawn.names.has_value() << drawn.bar.has_value();
    EXPECT_LT(*drawn.damage, *drawn.texts);
    EXPECT_LT(*drawn.texts, *drawn.names);
    EXPECT_LT(*drawn.names, *drawn.bar);

    const auto overlap = [](const Client::Tests::CanvasBox& a, const Client::Tests::CanvasBox& b)
    { return a.left < b.right && b.left < a.right && a.bottom < b.top && b.bottom < a.top; };
    const auto say = [](const Client::Tests::CanvasBox& box)
    { return std::format("{} {} {} {}", box.left, box.bottom, box.right, box.top); };
    std::string names;
    for (const Client::Tests::CanvasBox& name : drawn.nameBoxes)
        names += say(name) + "; ";
    EXPECT_TRUE(std::ranges::any_of(drawn.nameBoxes, [&](const Client::Tests::CanvasBox& name)
                                    { return overlap(name, drawn.damageBox) && overlap(name, drawn.barBox); }) &&
                overlap(drawn.damageBox, drawn.barBox))
        << "number " << say(drawn.damageBox) << ", bar " << say(drawn.barBox) << ", names " << names;
}

TEST_F(WorldLabelScenesTest, ThePressesDoWhatTheyDid)
{
    const std::vector<std::string> lines = Client::Tests::PlayedLabelScript();
    ExpectNoDifference(CompareOrRecord(Data("presses.txt"), lines, PressesHeader));
}

TEST_F(WorldLabelScenesTest, ThePickInChaosCastleHidesEveryName)
{
    const std::vector<std::string> lines = Client::Tests::PlayedCastleScript();
    ExpectNoDifference(CompareOrRecord(Data("presses-castle.txt"), lines, CastleHeader));
}

TEST_F(WorldLabelScenesTest, TheSilentNpcAndTheLogsFontAreWhatTheyWere)
{
    const std::vector<std::string> lines = Client::Tests::PlayedQuietScript();
    ExpectNoDifference(CompareOrRecord(Data("presses-quiet.txt"), lines, QuietHeader));
}
} // namespace
