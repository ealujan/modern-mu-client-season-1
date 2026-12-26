#include "Core/PixelSize.h"
#include "support/CursorScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The cursor and the map banner recorded before they move to documents (over the world Task 5): the quads of each state
// at both sizes with the batch each gets and leaves (quads.txt, handoff.txt), the line of what the frame left
// (after.txt) and the press scripts.
namespace
{
using Client::Core::PixelSize;
using Client::Tests::CompareOrRecord;
using Client::Tests::CursorScreens;
using Client::Tests::CursorState;
using Client::Tests::DrawnFrame;
using Client::Tests::DrawnPiece;
using Client::Tests::HandOffText;
using Client::Tests::RecordedCase;

constexpr std::string_view QuadsHeader =
    "The quads of each state (support/CursorScenes.h) as the ported code of da5a25e0 drew them (over the world\n"
    "Task 5): the cursor's in one file per screen (1024 x 768, 1920 x 1080), the banner's both in one. An art is its\n"
    "texture slot; the banner's also names the pixels of the image its slot held. A banner state that draws nothing\n"
    "has a case with no quads; cartel-sin-imagen fails before the draw and has no case. The line after each case's\n"
    "quads is the batch it leaves; where the frame has no seam between the two cursors, the first one's is the batch\n"
    "at the frame's end (handoff says \"-\" there).";
constexpr std::string_view BannerHandOffHeader =
    "The batch the banner gets (\"in\") and leaves (\"out\"): color's four channels as bits, blend, alpha test and\n"
    "texture, read at the frame's seams. \"out\" is what stage 20 (the bar) set, not what the banner leaves (white "
    "and\n"
    "Opaque): no seam stands between the two, and nothing can see the difference.";
constexpr std::string_view AfterHeader =
    "Each state's recorded frame: GuiScene's line (the state after the step, the rand() after the draw\n"
    "with the texts it drew, the packets) and the family's probe.";
constexpr std::string_view GamePressesHeader =
    "The game's script at 1920 x 1080: each frame's line, the probe, and the cursors it drew (art and first vertex).";
constexpr std::string_view FrontEndPressesHeader =
    "The front end's script at 1920 x 1080: each frame's line and the cursor it drew (art and first vertex). The\n"
    "login's rand() counts come from the test's stand-in models (LoginBodies, support/FrontEndScenes.cpp), not from\n"
    "the client's: they hold as a before and after of the same frame, not as the game's.";

std::filesystem::path Data(std::string_view family, std::string_view file)
{
    return Client::Tests::RecordedDataDir() / family / file;
}

struct Drawn
{
    std::string state;
    PixelSize screen{};
    DrawnFrame frame;
};

// The states are drawn in two parts, so that no case takes long: the game's, and the login's and the selection's,
// whose names start with "entrada-" or "seleccion-". A state's twin is in its own part.
bool IsFrontEnd(std::string_view state)
{
    return state.starts_with("entrada-") || state.starts_with("seleccion-");
}

std::vector<CursorState> CursorStatesOf(bool frontEnd)
{
    std::vector<CursorState> states;
    std::ranges::copy_if(Client::Tests::CursorStates(), std::back_inserter(states),
                         [frontEnd](const CursorState& state) { return IsFrontEnd(state.name) == frontEnd; });
    return states;
}

std::vector<Drawn> CursorsAt(PixelSize screen, std::span<const CursorState> states)
{
    std::vector<Drawn> all;
    for (const CursorState& state : states)
        all.push_back({std::string(state.name), screen, Client::Tests::DrawnCursorState(state, screen)});
    return all;
}

std::vector<Drawn> Banners()
{
    std::vector<Drawn> all;
    for (const PixelSize screen : CursorScreens)
    {
        for (const CursorState& state : Client::Tests::BannerStates())
            all.push_back({std::string(state.name), screen, Client::Tests::DrawnBannerState(state, screen)});
    }
    return all;
}

std::vector<RecordedCase> CasesOf(const std::vector<Drawn>& drawn)
{
    std::vector<RecordedCase> cases;
    for (const Drawn& state : drawn)
    {
        for (const DrawnPiece& piece : state.frame.pieces)
            cases.push_back(piece.drawn);
    }
    return cases;
}

std::vector<std::string> HandOffsOf(const std::vector<Drawn>& drawn)
{
    std::vector<std::string> lines;
    for (const Drawn& state : drawn)
    {
        for (const DrawnPiece& piece : state.frame.pieces)
        {
            lines.push_back(std::format("{} {}x{} in {} | out {}", piece.drawn.name, state.screen.width,
                                        state.screen.height, piece.inSeen ? HandOffText(piece.in) : "-",
                                        piece.outSeen ? HandOffText(piece.drawn.handOff) : "-"));
        }
    }
    return lines;
}

std::vector<std::string> AfterOf(const std::vector<Drawn>& drawn)
{
    std::vector<std::string> lines;
    for (const Drawn& state : drawn)
        lines.push_back(
            std::format("{} {}x{}: {}", state.state, state.screen.width, state.screen.height, state.frame.after));
    return lines;
}

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& line : differ)
        ADD_FAILURE() << line;
}

// The part of a screen's three cursor files that `drawn` holds. The files were recorded whole, by the ported drawing.
void CompareTheCursors(PixelSize screen, bool frontEnd, const std::vector<Drawn>& drawn)
{
    const auto file = [screen](std::string_view name)
    { return Data("cursor", std::format("{}-{}.txt", name, screen.width)); };
    // A line and a case's name start with their state's name.
    const Client::Tests::RecordedPart part = [frontEnd](std::string_view line) { return IsFrontEnd(line) == frontEnd; };
    ExpectNoDifference(Client::Tests::DifferencesFromTheRecorded(file("quads"), CasesOf(drawn), part));
    ExpectNoDifference(Client::Tests::DifferencesFromTheRecorded(file("handoff"), HandOffsOf(drawn), part));
    ExpectNoDifference(Client::Tests::DifferencesFromTheRecorded(file("after"), AfterOf(drawn), part));
}

// The banner's three files.
void CompareTheBanners(const std::vector<Drawn>& drawn)
{
    ExpectNoDifference(CompareOrRecord(Data("map-banner", "quads.txt"), CasesOf(drawn), QuadsHeader));
    ExpectNoDifference(CompareOrRecord(Data("map-banner", "handoff.txt"), HandOffsOf(drawn), BannerHandOffHeader));
    ExpectNoDifference(CompareOrRecord(Data("map-banner", "after.txt"), AfterOf(drawn), AfterHeader));
}

const Drawn* Find(const std::vector<Drawn>& drawn, std::string_view state, PixelSize screen)
{
    const auto found = std::ranges::find_if(drawn, [state, screen](const Drawn& one)
                                            { return one.state == state && one.screen == screen; });
    return found == drawn.end() ? nullptr : &*found;
}

std::vector<std::vector<Client::Tests::DrawnVertex>> QuadsOf(const Drawn& state)
{
    std::vector<std::vector<Client::Tests::DrawnVertex>> quads;
    for (const DrawnPiece& piece : state.frame.pieces)
        quads.push_back(piece.drawn.vertices);
    return quads;
}

// Each state differs from its twin and draws as the state it repeats, at the screen.
void EachStateDiffersFromItsNeighbour(std::span<const CursorState> states, const std::vector<Drawn>& drawn,
                                      PixelSize screen)
{
    for (const CursorState& state : states)
    {
        const Drawn* own = Find(drawn, state.name, screen);
        ASSERT_NE(own, nullptr) << state.name;
        if (!state.twin.empty())
        {
            const Drawn* twin = Find(drawn, state.twin, screen);
            ASSERT_NE(twin, nullptr) << state.twin;
            EXPECT_NE(QuadsOf(*own), QuadsOf(*twin))
                << state.name << " draws as its twin " << state.twin << " at " << screen.width;
        }
        if (!state.sameAs.empty())
        {
            const Drawn* same = Find(drawn, state.sameAs, screen);
            ASSERT_NE(same, nullptr) << state.sameAs;
            EXPECT_EQ(QuadsOf(*own), QuadsOf(*same))
                << state.name << " does not draw as " << state.sameAs << " at " << screen.width;
        }
    }
}

// The game draws its cursor twice a frame, around the dialog's item; the front end once.
void TheTwoCursorsOfAFrameAreTheSame(const std::vector<Drawn>& drawn)
{
    for (const Drawn& state : drawn)
    {
        const bool frontEnd = IsFrontEnd(state.state);
        ASSERT_EQ(state.frame.pieces.size(), frontEnd ? 1u : 2u) << state.state << ' ' << state.screen.width;
        if (!frontEnd)
        {
            EXPECT_EQ(state.frame.pieces[0].drawn.vertices, state.frame.pieces[1].drawn.vertices)
                << state.state << ' ' << state.screen.width;
        }
    }
}

// The dialog's item is drawn between the two cursors, and nothing else is.
void OnlyTheDialogsDrawBetweenTheCursors(const std::vector<Drawn>& drawn)
{
    for (const Drawn& state : drawn)
        EXPECT_EQ(state.frame.modelsBetween, state.state.starts_with("dialogo"))
            << state.state << ' ' << state.screen.width;
}

struct Named
{
    std::string_view state;
    std::string_view art;
    std::vector<std::string_view> probe;
};

void ExpectTheLineToHold(const Drawn& drawn, std::string_view part)
{
    EXPECT_NE(drawn.frame.after.find(part), std::string::npos)
        << drawn.state << ' ' << drawn.screen.width << " without " << part << ": " << drawn.frame.after;
}

// The line from the probe on: the step's half also names onUi and the panels, read before the draw.
std::string_view ProbeHalf(std::string_view line)
{
    const std::size_t probe = line.find("| targets=");
    return probe == std::string_view::npos ? std::string_view{} : line.substr(probe);
}

// What a state is named for, read from the probe: a state that lost its pick would record the plain cursor.
void EachStateReachesWhatItIsNamedFor(const std::vector<Drawn>& drawn, PixelSize screen)
{
    const std::vector<Named> named{
        {"normal", "slot 2", {"targets=-1,-1,-1,-1,", "onUi=0 dialog=0"}},
        {"apretado", "slot 3", {"targets=-1,-1,-1,-1,", "push=0"}},
        {"a-mano-no-mover", "slot a", {"push=1"}},
        {"recoger", "slot 5", {"targets=5,-1,-1,-1,"}},
        {"hablar-0", "slot 6", {"targets=-1,0,-1,-1,"}},
        {"apoyarse", "slot 8", {"targets=-1,-1,-1,20,"}},
        {"sentarse", "slot 9", {"targets=-1,-1,-1,38,"}},
        {"atacar", "slot 4", {"targets=-1,-1,0,-1,", "safe=0"}},
        {"atacar-asedio", "slot 68d", {"targets=-1,-1,0,-1,", "safe=0"}},
        {"elegido-no-atacable", "slot 2", {"targets=-1,-1,0,-1,", "safe=0"}},
        {"elegido-sobre-la-ui", "slot 2", {"targets=-1,-1,0,-1,", "onUi=1", "safe=0"}},
        {"elegido-en-zona-segura", "slot 2", {"targets=-1,-1,0,-1,", "safe=1"}},
        {"comandos", "slot 65a", {"targets=-1,-1,-1,-1,", "panels=00000200"}},
        {"comandos-con-elegido", "slot 65a", {"targets=-1,-1,0,-1,", "panels=00000200"}},
        {"reparar", "slot 7", {"repair=1", "targets=-1,-1,-1,-1,"}},
        {"reparar-girado", "slot 7", {"repair=2", "onUi=1"}},
        {"reparar-derecho", "slot 7", {"repair=2", "onUi=1"}},
        {"dialogo", "slot 2", {"targets=-1,-1,-1,-1,", "onUi=1", "dialog=150 "}},
        {"dialogo-apretado", "slot 2", {"onUi=1", "dialog=150 "}},
        {"teclado-sobre-un-item", "slot 2", {"targets=5,-1,-1,-1,", "onUi=0", "keypad=4 "}},
    };
    for (const Named& one : named)
    {
        const Drawn* own = Find(drawn, one.state, screen);
        ASSERT_NE(own, nullptr) << one.state;
        ASSERT_FALSE(own->frame.pieces.empty()) << one.state;
        EXPECT_EQ(own->frame.pieces[0].drawn.vertices.front().texture, one.art) << one.state << ' ' << screen.width;
        for (const std::string_view part : one.probe)
            EXPECT_NE(ProbeHalf(own->frame.after).find(part), std::string_view::npos)
                << one.state << ' ' << screen.width << " without " << part << ": " << own->frame.after;
    }
}

// The fade's state each banner state is named for.
void EachBannerReachesWhatItIsNamedFor(const std::vector<Drawn>& drawn, PixelSize screen)
{
    const std::vector<Named> named{
        {"cartel-primer-paso", "", {"state=1 ", "map=0 "}},
        {"cartel-apareciendo", "", {"state=1 ", "map=0 "}},
        {"cartel-fijo", "", {"state=2 ", "alpha=3f800000", "panels=00000000"}},
        {"cartel-yendose", "", {"state=3 "}},
        {"cartel-apagado", "", {"state=0 ", "alpha=00000000"}},
        {"cartel-450", "", {"state=2 ", "panels=04000000"}},
        {"cartel-otro-mapa", "", {"state=1 ", "map=2 "}},
        {"cartel-ilegible", "", {"state=1 ", "map=2 "}},
        {"cartel-sin-imagen", "", {"failure=0x65dcb3"}},
        {"cartel-sesenta", "", {"state=1 ", "map=0 "}},
    };
    for (const Named& one : named)
    {
        const Drawn* own = Find(drawn, one.state, screen);
        ASSERT_NE(own, nullptr) << one.state;
        for (const std::string_view part : one.probe)
            ExpectTheLineToHold(*own, part);
    }
}

// 0x635560, 0x634980 and the game's end: the cursor is over everything else. The front end's states read theirs from
// the frame's end.
void TheCursorIsTheLastThingDrawn(const std::vector<Drawn>& drawn)
{
    for (const Drawn& state : drawn)
    {
        if (!IsFrontEnd(state.state))
        {
            EXPECT_TRUE(state.frame.cursorLast) << state.state << ' ' << state.screen.width;
        }
    }
}

// A part's states are drawn once for all that is asked of them: each case is a process of its own under ctest.
class CursorScenesScreenTest : public ::testing::TestWithParam<std::tuple<PixelSize, bool>>
{
};

TEST_P(CursorScenesScreenTest, TheRecordedCursorsAreThePortedOnes)
{
    const auto& [screen, frontEnd] = GetParam();
    const std::vector<CursorState> states = CursorStatesOf(frontEnd);
    const std::vector<Drawn> drawn = CursorsAt(screen, states);
    CompareTheCursors(screen, frontEnd, drawn);
    EachStateDiffersFromItsNeighbour(states, drawn, screen);
    TheTwoCursorsOfAFrameAreTheSame(drawn);
    OnlyTheDialogsDrawBetweenTheCursors(drawn);
    TheCursorIsTheLastThingDrawn(drawn);
    if (!frontEnd)
        EachStateReachesWhatItIsNamedFor(drawn, screen);
}

INSTANTIATE_TEST_SUITE_P(Screens, CursorScenesScreenTest,
                         ::testing::Combine(::testing::ValuesIn(CursorScreens), ::testing::Bool()),
                         [](const auto& part) {
                             return std::format("At{}{}", std::get<0>(part.param).width,
                                                std::get<1>(part.param) ? "FrontEnd" : "Game");
                         });

TEST(CursorScenesTest, TheRecordedBannersAreThePortedOnes)
{
    const std::vector<Drawn> drawn = Banners();
    CompareTheBanners(drawn);
    for (const PixelSize screen : CursorScreens)
    {
        EachStateDiffersFromItsNeighbour(Client::Tests::BannerStates(), drawn, screen);
        EachBannerReachesWhatItIsNamedFor(drawn, screen);
    }
}

// What each step of the game's script leaves, by what the code does in that frame.
void ExpectTheOutcomes(const std::vector<std::string>& lines)
{
    constexpr std::array<std::pair<std::string_view, std::string_view>, 18> Outcomes{{
        {"ground down ", "| sent c107d3"},
        {"monster move ", "targets=-1,-1,0,-1,"},
        {"monster down ", "| sent c107d3"},
        {"npc move ", "targets=-1,0,-1,-1,"},
        // Three cells away: it walks there first.
        {"npc down ", "| sent c107d3"},
        {"item move ", "targets=5,-1,-1,-1,"},
        {"item down ", "| sent c108d3"},
        {"lean move ", "targets=-1,-1,-1,20,"},
        {"lean down ", "| sent c107d3"},
        {"inventory release ", "panels=04000000"},
        {"repair down ", "repair=1"},
        // The worn sword's tooltip writes 2 while it is drawn; without an item under the mouse the draw writes 1 back.
        {"repair over the item ", "repair=2"},
        {"repair off move ", "repair=1"},
        {"repair off up ", "repair=0"},
        {"fruit up ", "dialog=150 "},
        {"dialog release ", "dialog=0 "},
        // I closes the inventory: the grids are as the character selection leaves them.
        {"closing release ", "panels=00000000"},
        {"commands move ", "cursor slot 65a@"},
    }};
    for (const auto& [label, part] : Outcomes)
    {
        const auto line =
            std::ranges::find_if(lines, [label](const std::string& one) { return one.starts_with(label); });
        ASSERT_NE(line, lines.end()) << label;
        const std::string_view half = part.starts_with("| sent") ? std::string_view{*line} : ProbeHalf(*line);
        EXPECT_NE(half.find(part), std::string_view::npos) << label << "without " << part << ": " << *line;
    }
    // Leaning on the object once the walk arrives (C1 05 18).
    EXPECT_TRUE(
        std::ranges::any_of(lines, [](const std::string& one)
                            { return one.starts_with("lean idle ") && one.find("c105180481") != std::string::npos; }));
}

TEST(CursorScenesTest, ThePressesDoWhatTheyDid)
{
    const std::vector<std::string> lines = Client::Tests::PlayedGameScript();
    ExpectTheOutcomes(lines);
    ExpectNoDifference(CompareOrRecord(Data("cursor", "presses.txt"), lines, GamePressesHeader));
}

TEST(CursorScenesTest, TheLoginPressesDoWhatTheyDid)
{
    ExpectNoDifference(CompareOrRecord(Data("cursor", "presses-login.txt"), Client::Tests::PlayedLoginScript(),
                                       FrontEndPressesHeader));
}

TEST(CursorScenesTest, TheSelectionPressesDoWhatTheyDid)
{
    ExpectNoDifference(CompareOrRecord(Data("cursor", "presses-selection.txt"), Client::Tests::PlayedSelectionScript(),
                                       FrontEndPressesHeader));
}
} // namespace
