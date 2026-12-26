#include "Core/PixelSize.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The labels over the world recorded before they move to documents (over the world Task 1): each state's quads at both
// sizes (quads.txt), the batch and the DC its piece gets and leaves (handoff.txt), what else it left (after.txt) and
// the press script (presses.txt).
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
    "(barra*). A text is a quad named by its pixels. The line after each case's quads is the batch it leaves.";
constexpr std::string_view HandOffHeader =
    "The batch and the DC each state's piece gets (\"in\") and leaves (\"out\"). The \"in\" of a stage 1 or 2 state\n"
    "starts from what a real frame hands its 2D pass (the test reads it there). A bar's \"in\" is the HUD's frame at "
    "the\n"
    "party's bars and its \"out\" at the status icons.";
constexpr std::string_view AfterHeader =
    "What each state's piece left: its rand(), the queues (texts/bars) before the frame and after, Alt's latch and\n"
    "switch, the targets, the world's width, what stopped it, the log's errors and its texts (font:bytes in hex).";

constexpr std::string_view PressesHeader =
    "The script at 1920 x 1080 on the game scene: each frame's line (GuiScene's, with the texts it drew) and the\n"
    "labels' probe. \"in\" and \"out\" name the pixels on each side of an edge of a pick.";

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
    ExpectNoDifference(CompareOrRecord(Data("quads.txt"), quads, QuadsHeader));
    ExpectNoDifference(CompareOrRecord(Data("handoff.txt"), handOffs, HandOffHeader));
    ExpectNoDifference(CompareOrRecord(Data("after.txt"), after, AfterHeader));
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
            EXPECT_EQ(one.labels.drawn.vertices.size(), twin->labels.drawn.vertices.size()) << one.state.twin;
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
    constexpr std::array<std::pair<std::string_view, std::array<float, 3>>, 16> Colours{{
        {"piso-zen", {1.0f, 0.8f, 0.1f}},
        {"piso-joya", {1.0f, 0.8f, 0.1f}},
        {"piso-arcangel", {1.0f, 0.1f, 1.0f}},
        {"piso-excelente", {0.1f, 1.0f, 0.5f}},
        {"piso-conjunto", {1.0f, 1.0f, 1.0f}},
        {"piso-nivel-0", {0.7f, 0.7f, 0.7f}},
        {"piso-nivel-bajo", {0.9f, 0.9f, 0.9f}},
        {"piso-nivel-medio", {1.0f, 0.5f, 0.2f}},
        {"piso-nivel-alto", {0.4f, 0.7f, 1.0f}},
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
        {"monstruo-acentos", {"bold:417261f1e1"}},
        {"piso-zen", {"alt=1/1", "errors=0"}},
        {"piso-conjunto", {"bold:"}},
        {"piso-joya", {"bold:"}},
        {"piso-pergamino", {"rand=+60"}},
        {"piso-mouse", {"alt=0/0 targets=0,"}},
        {"piso-alt-con-elegido", {"alt=1/1 targets=0,"}},
        {"piso-300-nombres", {"errors=1"}},
        {"piso-sin-nombre", {"stopped=[0x5ba95b", "normal:"}},
        {"barras-tres", {"queued=0/3 left=0/1"}},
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
        const bool nothing = one.state.name == "texto-nada" || one.state.name == "texto-fuera";
        EXPECT_EQ(quads == 0, nothing) << NameOf(one) << ": " << quads;
        if (one.state.name == "piso-300-nombres")
        {
            EXPECT_EQ(quads, 256u) << NameOf(one);
        }
    }
}

TEST_F(WorldLabelScenesTest, TheHandOffsAreARealFrames)
{
    const Client::Tests::RealFrameSeams real = Client::Tests::ReadTheRealFrames();
    const auto recorded = [this](std::string_view name)
    {
        const auto states = Client::Tests::LabelStates();
        const auto state = std::ranges::find_if(states, [name](const LabelState& one) { return one.name == name; });
        return Client::Tests::DrawnLabelState(*state, {1920, 1080}, m_data);
    };
    const DrawnLabels text = recorded("texto-uno");
    EXPECT_EQ(real.afterTheLastCursor, text.in);
    EXPECT_EQ(real.atStageOne, text.in);
    EXPECT_EQ(real.globals, text.inGlobals)
        << Client::Tests::GlobalsText(real.globals) << " / " << Client::Tests::GlobalsText(text.inGlobals);
    EXPECT_EQ(real.atThePartyWithNoNames, recorded("barra-3").in);
    // The HUD's first stages set the white again, so a name's colour ends at its own quad.
    EXPECT_EQ(real.theZenName, recorded("piso-zen").drawn.handOff);
    EXPECT_EQ(real.atThePartyAfterAZenName, recorded("barra-3").in);
}

TEST_F(WorldLabelScenesTest, ThePressesDoWhatTheyDid)
{
    const std::vector<std::string> lines = Client::Tests::PlayedLabelScript();
    ExpectNoDifference(CompareOrRecord(Data("presses.txt"), lines, PressesHeader));
}
} // namespace
