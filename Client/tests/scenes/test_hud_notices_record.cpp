#include "Chat/ChatBubbleDraw.h"
#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Hud/HealthBars.h"
#include "Kernel/ActorState.h"
#include "PersonalShop/ShopSigns.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/PanelRegistry.h"
#include "Party/PartyView.h"
#include "Render/PackedColor.h"
#include "Social/DuelView.h"
#include "Social/PersonalShopTitles.h"
#include "Kernel/HudState.h"
#include "Input/Key.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Kernel/WorldState.h"
#include "Render/ReferenceScreen.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "Ui/SlideBanner.h"
#include "Ui/GameText.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/HudNoticeScenes.h"

#include <glm/ext/vector_float2.hpp>
#include <bit>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <format>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The HUD's notices and what is drawn over the heads, before they move to RmlUi (interface step 6, family 5, chat Task
// 2): the status icons, the hero's warnings, the macro time and the slide banner (data/hud-notices/), and the chat
// bubbles and the personal shop signs (data/heads/), as the ported drawing makes them, recorded with
// MU_RECORD_GUI_DATA=1 as test data so that the check outlives the ported drawing.
namespace
{
using Client::Tests::DrawnHud;
using Client::Tests::HudLayer;
using Client::Tests::HudState;
using Client::Tests::RecordedCase;

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / folder / name;
}

std::string HexOf(std::string_view bytes)
{
    std::string hex;
    for (const char letter : bytes)
        hex += std::format("{:02x}", static_cast<std::uint8_t>(letter));
    return hex;
}

bool Has(const std::string& line, std::string_view part)
{
    return line.find(part) != std::string::npos;
}

constexpr std::string_view NoticesQuadsHeader =
    "chat Task 2, Step 2: the quads of each state of support/HudNoticeStates.cpp at 1024 x 768 and 1920 x 1080, as the "
    "ported\n"
    "drawing made them (claude/chat-t1-record, 65f91a09 + this branch). A status icon, a warning, the macro time and "
    "the\n"
    "bubbles and signs are what the HUD's frame drew between the party's life bars (stage 3) and the duel's score "
    "(stage\n"
    "14); the banner is what it drew between the duel's score and the bar's background (stage 15). A status help is "
    "only\n"
    "its box (the vertices the hovered frame has more than the one with the mouse away). A text is a textured quad "
    "named\n"
    "by its pixels (the fake rasterizer: 6 columns a letter).";
constexpr std::string_view HeadsQuadsHeader =
    "chat Task 2, Step 2: the quads of each state of support/HeadStates.cpp at 1024 x 768 and 1920 x 1080: the chat "
    "bubbles\n"
    "(stage 12) and the personal shop signs (stage 13), cut as the notices are (the flat projection puts a character "
    "at "
    "the\n"
    "center of the screen minus its x and plus its y).";
constexpr std::string_view HandOffHeader =
    "The batch each state of quads.txt hands over, twice per state: \"<name> in\" is what the piece got when it "
    "started\n"
    "drawing and \"<name> out\" what the next one gets (lesson 17, rulings R5 and R11). Where each is read:\n"
    "- icons, warnings, macro (stages 6 to 10): in = the batch at the party's life bars (stage 3, after the party's "
    "show);\n"
    "  stages 4 and 5 leave it as it is (no switch holders, an empty health bar queue: a test runs both). out = the "
    "batch\n"
    "  at the duel's score (stage 14); stage 11 sets the colour white before the event object, so the colour the next\n"
    "  piece gets is white whatever the macro leaves, and the blend, alpha test and texture survive the idle stages 11 "
    "to 13.\n"
    "- bubbles and signs (stages 12 and 13): in = the batch at the duel's score of a frame with the heads idle (the "
    "batch\n"
    "  after stages 6 to 11; a test runs the idle stages 12 and 13 and finds the batch as it was), out = the batch at "
    "the\n"
    "  duel's score of the state's own frame. For a bubble that out is the in of stage 13 (no sign is idle-drawn), and "
    "for a\n"
    "  sign the in of stage 13 is the in of stage 12 (no bubble).\n"
    "- banner (stage 15): in = the batch at the duel's score; out = the batch after a call of DrawTheSlides on copies "
    "of the\n"
    "  batch, the queues and the DC taken at that cut, which is the call the frame makes next (no seam of the frame "
    "sits\n"
    "  between stage 15 and the log's); a test checks that the quads of that call are the ones the frame drew.";
constexpr std::string_view AfterHeader =
    "chat Task 2, Step 2: per state and size, what the ported drawing left besides its quads: the rand() state; "
    "duel[...]\n"
    "= the DC's font, text colors, the durability flag (0x77f3b66) and the last text's size (0x77f31b8, 0x77f31bc) as\n"
    "stages 6 to 13 left them at the duel's score; banner[...] = the DC after the banner's stage (15), taken on the\n"
    "copies of the replay; end[...] = the same as stage 20 and after left them (the bar resets them); the probe\n"
    "(durability flags, macro, summon, party, the bubbles' boxes (+0x278..+0x284) and clocks, the signs' places "
    "(+0x48,\n"
    "+0x4c) and blink, the slide queues), the tooltip's seven lines (color/bold:bytes in hex) and every text the "
    "frame\n"
    "drew in draw order (mode D draw, C clipped at the left, K columns, P columns at pixels, B boxed; the font; the "
    "bytes\n"
    "in hex).";

class HudRecordTest : public Client::Tests::GoldenDataTest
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

    std::vector<DrawnHud> Drawn(std::span<const HudState> states)
    {
        std::vector<DrawnHud> drawn;
        for (const HudState& state : states)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
                drawn.push_back(Client::Tests::DrawnHudState(state, screen, m_data));
        }
        return drawn;
    }

    // The text of Text.bmd, in hex, for what a state must have drawn.
    std::string TextHex(std::size_t index) const
    {
        const auto text = Client::Ui::TextAt(&*m_data.text, index);
        // What the help writes into its line (0x5a6888: the text through sprintf, so that a "%%" comes out as "%").
        return text ? HexOf(Client::Crt::Sprintf(*text)) : std::string("no-text-") + std::to_string(index);
    }

    // The states' cases: a state's own vertices, its hand-off as "<name> out" and the one it was given as "<name> in".
    static std::vector<RecordedCase> HandOffsOf(const std::vector<DrawnHud>& drawn)
    {
        std::vector<RecordedCase> cases;
        for (const DrawnHud& one : drawn)
        {
            RecordedCase in{
                .name = one.drawn.name + " in", .screen = one.drawn.screen, .vertices = {}, .handOff = one.in};
            RecordedCase out{.name = one.drawn.name + " out",
                             .screen = one.drawn.screen,
                             .vertices = {},
                             .handOff = one.drawn.handOff};
            cases.push_back(std::move(in));
            cases.push_back(std::move(out));
        }
        return cases;
    }

    // Records the states' quads, hand-offs and afters, or compares them with the recording.
    void RecordOrCompare(std::string_view folder, std::string_view quadsHeader, const std::vector<DrawnHud>& drawn)
    {
        std::vector<RecordedCase> cases;
        std::vector<std::string> afters;
        for (const DrawnHud& one : drawn)
        {
            cases.push_back(one.drawn);
            afters.push_back(
                std::format("{} {}x{} {}", one.drawn.name, one.drawn.screen.width, one.drawn.screen.height, one.after));
        }
        const std::vector<RecordedCase> handOffs = HandOffsOf(drawn);
        if (Client::Tests::RecordingGuiData())
        {
            Client::Tests::WriteRecordedCases(DataOf(folder, "quads.txt"), cases, quadsHeader);
            Client::Tests::WriteRecordedCases(DataOf(folder, "handoff.txt"), handOffs, HandOffHeader);
            static_cast<void>(Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader));
            Client::Tests::FailBecauseRecorded(DataOf(folder, "quads.txt"));
            return;
        }
        const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf(folder, "quads.txt"));
        const std::vector<RecordedCase> recordedHandOffs =
            Client::Tests::ReadRecordedCases(DataOf(folder, "handoff.txt"));
        ASSERT_EQ(quads.size(), cases.size());
        ASSERT_EQ(recordedHandOffs.size(), handOffs.size());
        for (std::size_t at = 0; at < cases.size(); ++at)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", cases[at].name, cases[at].screen.width, cases[at].screen.height));
            EXPECT_EQ(quads[at].name, cases[at].name);
            EXPECT_EQ(quads[at].screen, cases[at].screen);
            Client::Tests::ExpectTheSameVertices(cases[at].vertices, quads[at].vertices);
            EXPECT_EQ(cases[at].handOff, quads[at].handOff);
        }
        for (std::size_t at = 0; at < handOffs.size(); ++at)
        {
            EXPECT_EQ(recordedHandOffs[at].name, handOffs[at].name);
            EXPECT_EQ(recordedHandOffs[at].handOff, handOffs[at].handOff) << handOffs[at].name;
        }
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader))
            ADD_FAILURE() << differ;
    }

    const DrawnHud* Find(const std::vector<DrawnHud>& drawn, std::string_view name,
                         Client::Core::PixelSize screen) const
    {
        for (const DrawnHud& one : drawn)
        {
            if (one.drawn.name == name && one.drawn.screen == screen)
                return &one;
        }
        return nullptr;
    }

    // The after line without the rand() state, which counts the frames a state played (a state with more warm frames
    // leaves another one) and says nothing about what it shows.
    static std::string WithoutRand(const std::string& after)
    {
        const std::size_t end = after.find(' ');
        return after.starts_with("rand=") && end != std::string::npos ? after.substr(end) : after;
    }

    static bool Declares(const HudState& one, const HudState& other, Client::Core::PixelSize screen)
    {
        const bool widthFits = one.sameOnlyAtWidth == 0 || one.sameOnlyAtWidth == screen.width;
        return widthFits && (one.sameAs == other.name || one.sameQuadsAs == other.name);
    }

    // What a state must show beyond its quads (lesson 13): each named state differs from its plain twin, draws what the
    // brief names (or nothing, where it names that), no two states draw the same quads unless the names declare it
    // (sameAs: the quads and the after line are the same; sameQuadsAs: the quads are the same and the after line is
    // not), and what a state cannot show through its quads is in the after line.
    void ExpectTheStatesShowWhatTheyName(std::span<const HudState> states, const std::vector<DrawnHud>& drawn)
    {
        static const std::vector<std::string> NothingDrawn{"banner-slides-off", "durability-healthy",
                                                           "durability-requirements", "durability-trade-open"};
        for (const HudState& state : states)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
            {
                SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
                const DrawnHud* one = Find(drawn, state.name, screen);
                ASSERT_NE(one, nullptr);
                EXPECT_EQ(one->strayBefore, 0u) << "something else drew before the state's own piece";
                if (!state.windows)
                {
                    EXPECT_EQ(one->strayAfter, 0u) << "something else drew after the state's own piece";
                }
                const bool none = std::ranges::find(NothingDrawn, state.name) != NothingDrawn.end();
                EXPECT_EQ(one->drawn.vertices.empty(), none) << "vertices " << one->drawn.vertices.size();
                if (state.twin.empty())
                    continue;
                const DrawnHud* twin = Find(drawn, state.twin, screen);
                ASSERT_NE(twin, nullptr) << "no twin " << state.twin;
                const bool differs = one->drawn.vertices != twin->drawn.vertices || one->after != twin->after;
                EXPECT_TRUE(differs) << state.name << " is its twin " << state.twin;
            }
        }
        ExpectNoSilentTwins(states, drawn);
    }

    // A declared pair is what it says: sameAs draws the same quads and has the same after line, sameQuadsAs the same
    // quads and another after line, each at the width it names (and other quads at the other).
    void ExpectTheDeclaredPairs(const HudState& state, const DrawnHud& one, const std::vector<DrawnHud>& drawn,
                                Client::Core::PixelSize screen)
    {
        const std::string note = std::format(" ({} on {} x {})", state.name, screen.width, screen.height);
        const bool applies = state.sameOnlyAtWidth == 0 || state.sameOnlyAtWidth == screen.width;
        for (const std::string* name : {&state.sameAs, &state.sameQuadsAs})
        {
            if (name->empty())
                continue;
            const DrawnHud* other = Find(drawn, *name, screen);
            ASSERT_NE(other, nullptr) << *name;
            const bool quads = one.drawn.vertices == other->drawn.vertices;
            const bool after = WithoutRand(one.after) == WithoutRand(other->after);
            if (name == &state.sameAs)
                EXPECT_EQ(quads && after, applies) << state.name << (applies ? " is not " : " is ") << *name << note;
            else
            {
                EXPECT_EQ(quads, applies)
                    << state.name << (applies ? " draws other quads than " : " draws the quads of ") << *name << note;
                EXPECT_FALSE(applies && after) << state.name << " has the after line of " << *name << note;
            }
        }
    }

    void ExpectNoSilentTwins(std::span<const HudState> states, const std::vector<DrawnHud>& drawn)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            for (std::size_t first = 0; first < states.size(); ++first)
            {
                const DrawnHud* one = Find(drawn, states[first].name, screen);
                ASSERT_NE(one, nullptr);
                ExpectTheDeclaredPairs(states[first], *one, drawn, screen);
                if (one->drawn.vertices.empty())
                    continue;
                for (std::size_t second = first + 1; second < states.size(); ++second)
                {
                    const DrawnHud* other = Find(drawn, states[second].name, screen);
                    ASSERT_NE(other, nullptr);
                    if (one->drawn.vertices != other->drawn.vertices)
                        continue;
                    const bool declared = Declares(states[first], states[second], screen) ||
                                          Declares(states[second], states[first], screen);
                    EXPECT_TRUE(declared)
                        << states[first].name << " and " << states[second].name << " on " << screen.width << " x "
                        << screen.height << " draw the same quads and no state says so";
                }
            }
        }
    }

    Client::Tables::GameData m_data;
};

// A state's after line shows each of `parts`.
void ExpectAfter(const DrawnHud& one, std::initializer_list<std::string> parts)
{
    for (const std::string& part : parts)
        EXPECT_TRUE(Has(one.after, part)) << one.drawn.name << " lacks " << part << " in " << one.after;
}

// The twelve slots' warnings the probe prints, with `value` in `slot` and 0 in the rest.
std::string Warnings(std::size_t slot, int value)
{
    std::string text = "warn[";
    for (std::size_t at = 0; at < 12; ++at)
        text += std::format("{},", at == slot ? value : 0);
    return text + "]";
}

// ---- the quads --------------------------------------------------------------------------------------------------

TEST_F(HudRecordTest, TheNoticesQuadsAreTodays)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HudNoticeStates());
    if (!Client::Tests::RecordingGuiData())
        ExpectTheStatesShowWhatTheyName(Client::Tests::HudNoticeStates(), drawn);
    RecordOrCompare("hud-notices", NoticesQuadsHeader, drawn);
}

TEST_F(HudRecordTest, TheHeadsQuadsAreTodays)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HeadStates());
    if (!Client::Tests::RecordingGuiData())
        ExpectTheStatesShowWhatTheyName(Client::Tests::HeadStates(), drawn);
    RecordOrCompare("heads", HeadsQuadsHeader, drawn);
}

// What each warning state names, in what the frame left (the durability flags of each slot, the macro, the summon) and
// in the texts it drew.
TEST_F(HudRecordTest, TheWarningsReachTheLevelsTheirNamesSay)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HudNoticeStates());
    const Client::Core::PixelSize screen = Client::Tests::HudScreens[1];
    const auto state = [&](std::string_view name) -> const DrawnHud&
    {
        const DrawnHud* one = Find(drawn, name, screen);
        EXPECT_NE(one, nullptr) << name;
        static const DrawnHud Empty;
        return one != nullptr ? *one : Empty;
    };
    ExpectAfter(state("durability-broken"), {Warnings(0, 8)});
    ExpectAfter(state("durability-20"), {Warnings(2, 7)});
    ExpectAfter(state("durability-30"), {Warnings(3, 6)});
    ExpectAfter(state("durability-50"), {Warnings(4, 5)});
    ExpectAfter(state("durability-requirements"), {Warnings(6, 3)});
    ExpectAfter(state("durability-transformation-ring"), {Warnings(10, 7), HexOf("(40/200)")});
    ExpectAfter(state("durability-healthy"), {Warnings(0, 0)});
    ExpectAfter(state("durability-trade-open"), {Warnings(0, 0)});
    ExpectAfter(state("macro-100"), {" macro=100 ", HexOf("Macro Time")});
    ExpectAfter(state("macro-51"), {" macro=51 ", HexOf("Macro Time")});
    ExpectAfter(state("macro-1"), {" macro=1 ", HexOf("Macro Time")});
    ExpectAfter(state("summon-100"), {" summon=100 "});
    ExpectAfter(state("summon-37"), {" summon=37 "});
    ExpectAfter(state("arrows-party-open"), {" party=1 "});
    ExpectAfter(state("arrows-party-closed"), {" party=1 "});
    ExpectAfter(state("banner-mouse-over-the-band"), {"p=bf800000"});
    ExpectAfter(state("banner-normal-scrolling"), {"p=3f800000"});
}

// The helps of the icons that have a text (Text.bmd 1466 to 1471, 0xcc's three lines) are what their boxes carry.
TEST_F(HudRecordTest, TheStatusHelpsCarryTheirTexts)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HudNoticeStates());
    const Client::Core::PixelSize screen = Client::Tests::HudScreens[1];
    const std::array<std::pair<std::string_view, std::vector<std::size_t>>, 7> helps{{{"200", {1467}},
                                                                                      {"800", {1466}},
                                                                                      {"1000", {1468}},
                                                                                      {"2000", {1469}},
                                                                                      {"4000", {1470}},
                                                                                      {"8000", {1471}},
                                                                                      {"10000", {1638, 1639, 1472}}}};
    for (const auto& [bit, texts] : helps)
    {
        const DrawnHud* one = Find(drawn, std::format("help-icon-{}", bit), screen);
        ASSERT_NE(one, nullptr) << bit;
        for (const std::size_t text : texts)
            EXPECT_TRUE(Has(one->after, TextHex(text))) << bit << " lacks text " << text;
        EXPECT_FALSE(one->drawn.vertices.empty()) << bit;
    }
}

// A status help is the icons' own quads with the box added right after the hovered icon's (0x42a735): the frame with
// the mouse over, without its box, is the frame with the mouse away.
TEST_F(HudRecordTest, TheStatusHelpIsTheIconsWithABoxAfterTheHoveredOne)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HudNoticeStates());
    for (const HudState& state : Client::Tests::HudNoticeStates())
    {
        if (state.layer != HudLayer::StatusHelp)
            continue;
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const DrawnHud* one = Find(drawn, state.name, screen);
            ASSERT_NE(one, nullptr);
            ASSERT_GE(one->whole.size(), one->plain.size());
            const std::size_t extra = one->whole.size() - one->plain.size();
            EXPECT_EQ(one->drawn.vertices.size(), extra);
            const std::size_t first = (state.iconIndex + 1) * 6;
            ASSERT_LE(first + extra, one->whole.size());
            std::vector<Client::Tests::DrawnVertex> rebuilt(one->whole.begin(),
                                                            one->whole.begin() + static_cast<std::ptrdiff_t>(first));
            rebuilt.insert(rebuilt.end(), one->whole.begin() + static_cast<std::ptrdiff_t>(first + extra),
                           one->whole.end());
            Client::Tests::ExpectTheSameVertices(rebuilt, one->plain);
            EXPECT_GT(extra, 0u);
        }
    }
}

// The banner's stage run on copies of the batch, the queues and the DC at the duel's cut (what the hand-off and the
// DC of the banner are read from, because no seam of the frame sits after it) adds the quads the frame drew between
// the duel's score and the bar's background: the replay is the stage the frame ran.
TEST_F(HudRecordTest, TheBannerReplayIsTheBannerOfTheFrame)
{
    const std::vector<DrawnHud> drawn = Drawn(Client::Tests::HudNoticeStates());
    for (const HudState& state : Client::Tests::HudNoticeStates())
    {
        if (state.layer != HudLayer::Banner)
            continue;
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const DrawnHud* one = Find(drawn, state.name, screen);
            ASSERT_NE(one, nullptr);
            EXPECT_FALSE(one->replayed.empty() && !one->drawn.vertices.empty());
            Client::Tests::ExpectTheSameVertices(one->replayed, one->drawn.vertices);
        }
    }
}

// ---- what the pieces leave ---------------------------------------------------------------------------------------

// The value of `key=` in a line, up to the next space or bracket ("" when it is not there).
std::string FieldOf(const std::string& line, std::string_view key, std::size_t from = 0)
{
    const std::size_t at = line.find(std::string(key) + "=", from);
    if (at == std::string::npos)
        return {};
    const std::size_t start = at + key.size() + 1;
    return line.substr(start, line.find_first_of(" ,]|", start) - start);
}

// The part of an after line between "<tag>[" and "]".
std::string BracketOf(const std::string& line, std::string_view tag)
{
    const std::size_t at = line.find(std::string(tag) + "[");
    if (at == std::string::npos)
        return {};
    const std::size_t start = at + tag.size() + 1;
    return line.substr(start, line.find(']', start) - start);
}

// What the frame had left in the DC, the measure and the durability flag at the duel's cut is in the after line,
// because stage 20 resets them (FillTheBottomBar): the end of the frame has the durability flag at 0 and the DC's
// colours of the bar, never the pieces'.
TEST_F(HudRecordTest, TheDuelCutHoldsWhatTheNoticesLeaveInTheDcAndTheFlags)
{
    const std::vector<DrawnHud> notices = Drawn(Client::Tests::HudNoticeStates());
    const std::vector<DrawnHud> heads = Drawn(Client::Tests::HeadStates());
    const Client::Core::PixelSize screen = Client::Tests::HudScreens[1];
    const auto duel = [&](const std::vector<DrawnHud>& from, std::string_view name) -> std::string
    {
        const DrawnHud* one = Find(from, name, screen);
        EXPECT_NE(one, nullptr) << name;
        return one != nullptr ? BracketOf(one->after, "duel") : std::string();
    };
    for (const std::vector<DrawnHud>* all : {&notices, &heads})
    {
        for (const DrawnHud& one : *all)
            EXPECT_TRUE(Has(BracketOf(one.after, "end"), "durability=0")) << one.drawn.name;
    }
    // A worn item at 20 %, 30 % and 50 % leaves its colour in the DC, and a broken one the flag; a healthy one neither.
    std::vector<std::string> colors;
    for (const std::string_view name : {"durability-20", "durability-30", "durability-50"})
    {
        const std::string leaves = duel(notices, name);
        EXPECT_TRUE(Has(leaves, "durability=1")) << name << ": " << leaves;
        EXPECT_FALSE(Has(leaves, "text=ffffffff")) << name << ": " << leaves;
        colors.push_back(FieldOf(leaves, "text"));
    }
    EXPECT_EQ(colors, (std::vector<std::string>{"ff0a0aff", "ff009cff", "ff00e4ff"}));
    EXPECT_TRUE(Has(duel(notices, "durability-broken"), "durability=1")) << duel(notices, "durability-broken");
    EXPECT_TRUE(Has(duel(notices, "durability-healthy"), "text=ffffffff")) << duel(notices, "durability-healthy");
    EXPECT_TRUE(Has(duel(notices, "durability-healthy"), "durability=0")) << duel(notices, "durability-healthy");
    // The macro and the arrows leave the size of their last text (0x77f31b8, 0x77f31bc).
    for (const std::string_view name : {"macro-100", "arrows-100"})
        EXPECT_FALSE(Has(duel(notices, name), "measure=0x0")) << name << ": " << duel(notices, name);
    // A bubble writes the clamp flag (0x77f3b66 at 1) and leaves its own text colours and its size.
    const std::string bubble = duel(heads, "bubble-one");
    EXPECT_TRUE(Has(bubble, "durability=1")) << bubble;
    EXPECT_FALSE(Has(bubble, "text=ffffffff")) << bubble;
    EXPECT_FALSE(Has(bubble, "measure=0x0")) << bubble;
    // The banner leaves its own font and colour, and the DC at its cut is the one before it.
    const DrawnHud* normal = Find(notices, "banner-normal-scrolling", screen);
    const DrawnHud* bold = Find(notices, "banner-bold-clipped-at-left", screen);
    ASSERT_NE(normal, nullptr);
    ASSERT_NE(bold, nullptr);
    EXPECT_TRUE(Has(normal->bannerLeaves, "font=0")) << normal->bannerLeaves;
    EXPECT_TRUE(Has(bold->bannerLeaves, "font=1")) << bold->bannerLeaves;
    EXPECT_FALSE(Has(normal->bannerLeaves, "text=ffffffff")) << normal->bannerLeaves;
    EXPECT_NE(normal->bannerLeaves, normal->duelLeaves);
}

// The hero's own bubble has colours of its own and the hover swap skips his name: with the mouse over his bubble, the
// chat open and the hero in the safe zone, nothing swaps (the same quads as without the mouse), while another's bubble
// swaps its colours under the same conditions (the control).
TEST_F(HudRecordTest, TheHeroSBubbleKeepsItsColoursUnderTheMouse)
{
    const std::vector<DrawnHud> heads = Drawn(Client::Tests::HeadStates());
    const Client::Core::PixelSize screen = Client::Tests::HudScreens[1];
    const auto quads = [&](std::string_view name) -> std::vector<Client::Tests::DrawnVertex>
    {
        const DrawnHud* one = Find(heads, name, screen);
        EXPECT_NE(one, nullptr) << name;
        return one != nullptr ? one->drawn.vertices : std::vector<Client::Tests::DrawnVertex>{};
    };
    EXPECT_NE(quads("bubble-hover-swap"), quads("bubble-hover-away"));
    EXPECT_EQ(quads("bubble-hero-hover"), quads("bubble-hero-guild"));
    EXPECT_NE(quads("bubble-hero"), quads("bubble-one"));
    for (const std::string_view name : {"bubble-hero", "bubble-hero-guild", "bubble-hero-hover"})
    {
        const DrawnHud* one = Find(heads, name, screen);
        ASSERT_NE(one, nullptr) << name;
        EXPECT_FALSE(one->drawn.vertices.empty()) << name;
        EXPECT_TRUE(Has(one->after, HexOf("Halcon"))) << name;
    }
    EXPECT_TRUE(Has(Find(heads, "bubble-hero-guild", screen)->after, HexOf("Aves")));
}

// The banner's chunk state shows a dropped chunk: its queue holds fewer bytes than the state that has only faded in, by
// whole chunks (DropTheChunk), and the scroll shows where the front went.
TEST_F(HudRecordTest, TheChunkStateHasDroppedWholeChunks)
{
    const std::vector<DrawnHud> notices = Drawn(Client::Tests::HudNoticeStates());
    for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
    {
        const DrawnHud* chunk = Find(notices, "banner-chunk-dropped", screen);
        const DrawnHud* faded = Find(notices, "banner-normal-fading-in", screen);
        ASSERT_NE(chunk, nullptr);
        ASSERT_NE(faded, nullptr);
        const std::size_t at = chunk->after.find("slides[normal");
        const std::size_t atFaded = faded->after.find("slides[normal");
        ASSERT_NE(at, std::string::npos);
        ASSERT_NE(atFaded, std::string::npos);
        const int chunkText = std::stoi(FieldOf(chunk->after, "text", at));
        const int fadedText = std::stoi(FieldOf(faded->after, "text", atFaded));
        const int chunkBytes = std::stoi(FieldOf(chunk->after, "chunk", at));
        ASSERT_GT(chunkBytes, 0);
        EXPECT_LT(chunkText, fadedText) << "no chunk dropped between the two";
        EXPECT_EQ((fadedText - chunkText) % chunkBytes, 0) << "the queue lost " << fadedText - chunkText << " bytes";
    }
}

// An idle stage 12 or 13 (no bubble, no sign) leaves the batch as it finds it, so "in" of stage 13 and the batch at the
// duel's score of a frame with idle heads are the batch after stage 11 (handoff.txt's header). Stages 4 and 5 are idle
// the same way: no castle siege info and no health bar in the queue.
TEST_F(HudRecordTest, TheIdleStagesBetweenTheCutsLeaveTheBatchAsTheyFindIt)
{
    for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
    {
        Client::Tests::HudScene scene(m_data, screen);
        Client::Tests::StartTheHudScene(scene);
        Client::Kernel::HudState& hud = scene.world.Hud();
        scene.sprites.Begin(screen);
        // A batch unlike the one a frame starts with.
        scene.sprites.SetBlend(Client::Render::BlendMode::Additive);
        scene.sprites.SetColor(Client::Render::Color{0.25f, 0.5f, 0.75f, 0.5f});
        const Client::Tests::BatchHandOff before = Client::Tests::HandOffOf(scene.sprites);
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Chat::ChatBubbleDrawContext bubbles{.world = scene.world,
                                                    .chat = scene.world.States().chat,
                                                    .projection = &scene.projection,
                                                    .sprites = scene.sprites,
                                                    .text = scene.tap,
                                                    .dcFont = hud.dcFont,
                                                    .textColors = hud.textColors,
                                                    .clampBoxes = hud.durabilityWarning,
                                                    .boxWidth = hud.arrowsTextWidth,
                                                    .boxHeight = hud.arrowsTextHeight,
                                                    .mouse = scene.mouse,
                                                    .blink = hud.messageFrame.areaBlink,
                                                    .texts = &*m_data.text};
        EXPECT_TRUE(Client::Chat::DrawTheChatBubbles(bubbles).HasValue());
        Client::PersonalShop::ShopSignDrawContext signs{.world = scene.world,
                                                        .panels = panels,
                                                        .projection = &scene.projection,
                                                        .sprites = scene.sprites,
                                                        .text = scene.tap,
                                                        .dcFont = hud.dcFont,
                                                        .texts = &*m_data.text};
        EXPECT_TRUE(Client::PersonalShop::DrawTheShopSigns(signs).HasValue());
        EXPECT_TRUE(scene.sprites.Vertices().empty());
        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), before);
        // Stage 4 reads the castle siege info (none) and stage 5 the health bar queue (empty).
        EXPECT_FALSE(scene.world.States().castleSiege.castleSiegeInfo.has_value());
        EXPECT_TRUE(
            Client::Hud::DrawTheHealthBars(scene.world.HealthBars(), &scene.projection, scene.sprites).HasValue());
        EXPECT_TRUE(scene.sprites.Vertices().empty());
        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), before);
    }
}

// ---- the crowd ---------------------------------------------------------------------------------------------------

// CrowdScene(40, 8), which the frame-time test measures: 40 players saying two-line messages in Lorencia, all in view,
// and 8 of them with a shop sign, drawn by the HUD's own frame.
class CrowdTest : public HudRecordTest
{
};

TEST_F(CrowdTest, TheCrowdIsAllInView)
{
    for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        const std::unique_ptr<Client::Tests::HudScene> crowd = Client::Tests::CrowdScene(40, 8, m_data, screen);
        Client::Tests::DrawTheCrowd(*crowd);
        std::size_t bubbles = 0;
        for (const Client::Chat::ChatBubble& bubble : crowd->world.States().chat.bubbles)
        {
            if (bubble.nameTime <= 0 && bubble.time1 <= 0)
                continue;
            ++bubbles;
            EXPECT_GE(bubble.x, -Client::Render::ReferenceWidth / 16);
            EXPECT_LT(bubble.x, Client::Render::ReferenceWidth);
            EXPECT_GE(bubble.y, -Client::Render::ReferenceHeight / 16);
            EXPECT_LT(bubble.y, Client::Render::ReferenceHeight);
            EXPECT_GT(bubble.time2, 0) << "a two-line message";
        }
        EXPECT_EQ(bubbles, 40u);
        const auto& signs = crowd->world.PersonalShop().titles;
        EXPECT_EQ(signs.size(), 8u);
        for (const auto& [index, sign] : signs)
        {
            EXPECT_TRUE(sign.visible) << index;
            EXPECT_GE(sign.x, 0);
            EXPECT_LT(sign.x, screen.width);
            EXPECT_GE(sign.y, 0);
            EXPECT_LT(sign.y, screen.height);
        }
        EXPECT_GT(crowd->sprites.Vertices().size(), 40u * 6u * 2u);
        // The same frame again draws the same quads: nothing in the crowd moves by itself.
        const auto name = [&crowd](std::optional<Client::Render::TextureSlot> slot)
        { return Client::Tests::HudTextureName(crowd->store, slot); };
        const std::vector<Client::Tests::DrawnVertex> first = Client::Tests::VerticesOf(crowd->sprites, name);
        Client::Tests::DrawTheCrowd(*crowd);
        const std::vector<Client::Tests::DrawnVertex> second = Client::Tests::VerticesOf(crowd->sprites, name);
        EXPECT_FALSE(first.empty());
        Client::Tests::ExpectTheSameVertices(second, first);
    }
}
// ---- the behavior script -------------------------------------------------------------------------------------------

constexpr std::string_view PressesHeader =
    "chat Task 2, Step 3: each frame of the presses on the HUD's notices and heads (test_hud_notices_record.cpp's "
    "stretches) at\n"
    "1920 x 1080, with the ported drawing (claude/chat-t1-record, 65f91a09 + this branch): the note of the press, then "
    "the\n"
    "frame's after line (rand, DC, the probe of the durability flags, macro, summon, party, the bubbles' boxes and "
    "clocks, "
    "the\n"
    "signs, the slide queues, the tooltip, and every text drawn in hex) and, where the press has one, what it left "
    "(the "
    "whisper\n"
    "buffer, the sound, the packets). Every press is followed by an idle frame.";

// The help texts of the eight icons, in the order they are drawn when all are on (0x400 has none).
const std::array<std::vector<std::size_t>, 8> IconHelpTexts{
    {{1467}, {}, {1466}, {1468}, {1469}, {1470}, {1471}, {1638, 1639, 1472}}};

// One frame of a stretch: what the press does to the scene before the frame, and what the frame must show or not.
struct PressFrame
{
    std::string note;
    std::function<void(Client::Tests::HudScene&)> press{};
    // Substrings that must be in the frame's line, and ones that must not (each already in hex where it is a text).
    std::vector<std::string> reaches{};
    std::vector<std::string> absent{};
    // What the press left, appended to the line.
    std::function<std::string(Client::Tests::HudScene&)> left{};
};

struct PressStretch
{
    std::string name;
    std::function<void(Client::Tests::HudScene&)> prepare{};
    std::vector<PressFrame> frames;
};

class HudPressTest : public HudRecordTest
{
protected:
    // The two characters of the bubbles' stretch.
    static constexpr std::size_t First = 20;
    static constexpr std::size_t Second = 21;

    // The frames of a stretch on a fresh scene at 1920 x 1080, and the line of each.
    std::vector<std::string> Played(const PressStretch& stretch)
    {
        const Client::Core::PixelSize screen = Client::Tests::HudScreens[1];
        Client::Tests::HudScene scene(m_data, screen);
        Client::Tests::StartTheHudScene(scene);
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        if (stretch.prepare)
            stretch.prepare(scene);
        for (const PressFrame& frame : stretch.frames)
        {
            scene.mouse = Client::Tests::HudAway;
            if (frame.press)
                frame.press(scene);
            std::string line = Client::Tests::DrawTheHudFrame(scene);
            if (frame.left)
                line += " | " + frame.left(scene);
            for (const std::string& part : frame.reaches)
                EXPECT_TRUE(Has(line, part)) << stretch.name << " / " << frame.note << " did not reach " << part;
            // What the frame drew is its texts; the tooltip's lines stay as the last help wrote them (Q-C597).
            const std::string drawn = line.substr(std::min(line.size(), line.find("texts[")));
            for (const std::string& part : frame.absent)
                EXPECT_FALSE(Has(drawn, part)) << stretch.name << " / " << frame.note << " still draws " << part;
            lines.push_back(std::format("{} | {}", frame.note, line));
        }
        return lines;
    }

    static PressFrame Idle(std::string note = "idle")
    {
        return PressFrame{.note = std::move(note)};
    }

    static Client::Tests::HudWorld WorldOf(Client::Tests::HudScene& scene)
    {
        return scene.AsWorld();
    }

    // The mouse over an icon of the status row (0x42a735: its x to its x + 20, from 1 to 25).
    static Client::Ui::Point OverIcon(std::size_t index)
    {
        return Client::Ui::Point{180 + 25 * static_cast<int>(index) + 10, 13};
    }

    PressStretch Icons()
    {
        PressStretch stretch{.name = "icons", .prepare = {}, .frames = {}};
        // Hand-written: all eight status flags of the hero (+0x78), which the viewport packets bring.
        stretch.prepare = [](Client::Tests::HudScene& scene)
        { scene.world.Hero().flags78 = 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000 | 0x10000; };
        for (std::size_t index = 0; index < IconHelpTexts.size(); ++index)
        {
            PressFrame hover{.note = std::format("hover-icon-{}", index)};
            hover.press = [index](Client::Tests::HudScene& scene) { scene.mouse = OverIcon(index); };
            PressFrame idle = Idle(std::format("idle-after-icon-{}", index));
            for (const std::size_t text : IconHelpTexts[index])
            {
                hover.reaches.push_back(TextHex(text));
                idle.absent.push_back(TextHex(text));
            }
            // An icon without a text keeps the line the earlier help wrote (Q-C597).
            if (IconHelpTexts[index].empty())
                hover.reaches.push_back(TextHex(IconHelpTexts[index - 1].front()));
            stretch.frames.push_back(std::move(hover));
            stretch.frames.push_back(std::move(idle));
        }
        return stretch;
    }

    // What the banner's queue gets from the notice 0x0D of type 10 (Chat/In/ChatReceive) and the UI step.
    static void QueueTheNotice(Client::Tests::HudScene& scene, int type, std::string_view text)
    {
        constexpr std::uint32_t Now = 1000;
        const auto speed = static_cast<float>(static_cast<double>(25) * static_cast<double>(0.1f));
        Client::Kernel::HudState& hud = scene.world.Hud();
        Client::Ui::QueueTheSlide(hud.slides, 1, 0, text, type - 10, speed, Client::Render::PackedColor{0xff8cdcffu});
        const auto stepped = Client::Ui::StepTheSlides(
            hud.slides, Client::Ui::SlideStepContext{
                            .measure = &scene.tap, .dcFont = hud.dcFont, .screen = scene.screen, .now = Now});
        EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
    }

    PressStretch Banner()
    {
        PressStretch stretch{.name = "banner", .prepare = {}, .frames = {}};
        stretch.prepare = [](Client::Tests::HudScene& scene)
        { Client::Ui::ResetTheSlideQueues(scene.world.Hud().slides, 1000); };
        stretch.frames.push_back(PressFrame{.note = "notice-arrives", .press = [](Client::Tests::HudScene& scene) {
                                                QueueTheNotice(scene, 10,
                                                               "Aviso del servidor para todos los jugadores");
                                            }});
        for (int at = 0; at < 8; ++at)
            stretch.frames.push_back(Idle("fading-in"));
        PressFrame hover{.note = "mouse-over-the-band"};
        hover.press = [](Client::Tests::HudScene& scene)
        {
            const Client::Ui::SlideQueue& queue = scene.world.Hud().slides.normal;
            scene.mouse = Client::Ui::Point{queue.x + 20, queue.y + queue.lineHeight / 2};
        };
        hover.reaches = {"p=bf800000"};
        stretch.frames.push_back(hover);
        stretch.frames.push_back(hover);
        PressFrame away = Idle("idle-after-the-band");
        away.reaches = {"p=3f800000"};
        stretch.frames.push_back(away);
        stretch.frames.push_back(Idle());
        // The bold notice arrives while the normal one scrolls: the normal one fades out and the bold one waits.
        stretch.frames.push_back(PressFrame{.note = "bold-notice-arrives", .press = [](Client::Tests::HudScene& scene) {
                                                QueueTheNotice(scene, 13, "Aviso grueso");
                                            }});
        for (int at = 0; at < 9; ++at)
            stretch.frames.push_back(Idle("bold-takes-over"));
        return stretch;
    }

    // The macro brake: what SayTheMacros leaves (Ui::MacroLockSteps) and the game's steps run it out (0x637d44).
    PressStretch Macro()
    {
        PressStretch stretch{.name = "macro", .prepare = {}, .frames = {}};
        const auto wait = [](int steps)
        {
            return [steps](Client::Tests::HudScene& scene)
            {
                Client::Tests::HudWorld world = scene.AsWorld();
                for (int step = 0; step < steps; ++step)
                {
                    const auto stepped = Client::Chat::StepTheMessageClocks(world.world, world.world.States().chat,
                                                                            world.measure, world.screen);
                    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
                }
            };
        };
        const std::string text = HexOf("Macro Time");
        // Hand-written: the brake as 0x5a1ea1 leaves it after a macro is said.
        stretch.frames.push_back(PressFrame{.note = "macro-said",
                                            .press = [](Client::Tests::HudScene& scene)
                                            { scene.world.Hud().macroTime = Client::Ui::MacroLockSteps; },
                                            .reaches = {" macro=100 ", text}});
        stretch.frames.push_back(Idle());
        stretch.frames.push_back(PressFrame{.note = "49-steps", .press = wait(49), .reaches = {" macro=51 ", text}});
        stretch.frames.push_back(Idle());
        stretch.frames.push_back(PressFrame{.note = "50-steps", .press = wait(50), .reaches = {" macro=1 ", text}});
        stretch.frames.push_back(Idle());
        stretch.frames.push_back(
            PressFrame{.note = "runs-out", .press = wait(1), .reaches = {" macro=0 "}, .absent = {text}});
        stretch.frames.push_back(Idle());
        return stretch;
    }

    // The right click on another's bubble, with the chat open and the hero in the safe zone: the name goes to the
    // whisper field and its buffer and 0x19 sounds.
    static std::string WhisperOf(Client::Tests::HudScene& scene)
    {
        const Client::Ui::ChatInputState& input = scene.world.ChatInput();
        const auto sound = scene.world.LastSoundId();
        return std::format("whisper='{}' right={} sound={} safe={} open={}",
                           Client::Tests::Escaped(std::string(input.whisper.text.Value())),
                           static_cast<int>(scene.world.GameUi().rightClick), sound ? sound->Value() : -1,
                           static_cast<int>(scene.world.Hero().safeZone),
                           static_cast<int>(scene.world.GameUi().chatOpen));
    }

    // A right click at (x, y) in the bubbles' reference units, as the game's step (0x557650) takes it.
    static void RightClickAt(Client::Tests::HudScene& scene, Client::Ui::Point at)
    {
        scene.mouse = at;
        scene.world.GameUi().rightClick = true;
        const auto stepped = Client::Chat::StepTheChatBubbles(
            scene.world, scene.world.States().chat,
            Client::Chat::ChatBubbleStepInput{.mouseX = at.x, .mouseY = at.y, .screen = scene.screen});
        EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
    }

    static Client::Ui::Point InsideBubble(Client::Tests::HudScene& scene, std::size_t owner)
    {
        for (const Client::Chat::ChatBubble& bubble : scene.world.States().chat.bubbles)
        {
            if (bubble.owner == owner && (bubble.nameTime > 0 || bubble.time1 > 0))
                return Client::Ui::Point{bubble.x + 2, bubble.y + 2};
        }
        ADD_FAILURE() << "no bubble of " << owner;
        return Client::Tests::HudAway;
    }

    PressStretch Bubbles()
    {
        PressStretch stretch{.name = "bubbles", .prepare = {}, .frames = {}};
        stretch.prepare = [](Client::Tests::HudScene& scene)
        {
            Client::Tests::HudWorld world = scene.AsWorld();
            const auto at = [&scene](double x) { return static_cast<int>(scene.screen.width * x); };
            const int y = scene.screen.height / 2;
            Client::Tests::MakeAHudTalker(world, First, "Zorzal", at(0.4), y);
            Client::Tests::MakeAHudTalker(world, Second, "Hornero", at(0.405), y);
            for (const auto& [slot, name] : {std::pair<std::size_t, std::string_view>{First, "Zorzal"},
                                             std::pair<std::size_t, std::string_view>{Second, "Hornero"}})
            {
                const auto said = Client::Chat::AddChatBubble(
                    scene.world, scene.world.States().chat,
                    Client::Chat::ChatBubbleMeasure{
                        .measure = scene.tap, .screen = scene.screen, .texts = &*scene.data.text},
                    name, "Hola a todos, vamos a Lorencia ahora mismo", slot, Client::Chat::ChatBubbleMode::Chat);
                EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
            }
            // Hand-written: the chat field open, the hero in the safe zone and in no guild.
            scene.world.GameUi().chatOpen = true;
            scene.world.Hero().safeZone = 1;
            scene.world.Hero().word1f2 = 0xfffe;
        };
        const auto click = [](std::size_t owner)
        { return [owner](Client::Tests::HudScene& scene) { RightClickAt(scene, InsideBubble(scene, owner)); }; };
        PressFrame place = Idle("bubbles-placed");
        place.left = WhisperOf;
        place.reaches = {"whisper=''"};
        stretch.frames.push_back(std::move(place));
        // The pair overlaps, so the first one was moved up: its click is where it was moved to, and the second's is
        // where the second stands.
        PressFrame moved{.note = "right-click-the-bubble-the-overlap-moved", .press = click(First), .left = WhisperOf};
        moved.reaches = {"whisper='Zorzal'", "sound=25"};
        stretch.frames.push_back(std::move(moved));
        stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
        PressFrame other{.note = "right-click-the-other-bubble", .press = click(Second), .left = WhisperOf};
        other.reaches = {"whisper='Hornero'"};
        stretch.frames.push_back(std::move(other));
        stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
        // Out of the safe zone a right click does nothing: the whisper field keeps the other's name.
        stretch.frames.push_back(
            PressFrame{.note = "leave-the-safe-zone",
                       .press = [](Client::Tests::HudScene& scene) { scene.world.Hero().safeZone = 0; },
                       .left = WhisperOf});
        PressFrame outside{.note = "right-click-outside-the-safe-zone", .press = click(First), .left = WhisperOf};
        outside.reaches = {"whisper='Hornero'"};
        stretch.frames.push_back(std::move(outside));
        stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
        return stretch;
    }
};

TEST_F(HudPressTest, TheNoticesPressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const PressStretch& stretch : {Icons(), Banner(), Macro()})
    {
        for (std::string& line : Played(stretch))
            played.push_back(std::move(line));
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("hud-notices", "presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}

TEST_F(HudPressTest, TheBubblesPressesDoWhatTheyDid)
{
    std::vector<std::string> played = Played(Bubbles());
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("heads", "presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}

// ---- the real game frames ---------------------------------------------------------------------------------------

constexpr std::string_view RealHandOffHeader =
    "chat Task 2 (lesson 17): the batch a real game frame (the game scene of the harness at 1920 x 1080, with the GUI "
    "host and the\n"
    "panels' owners) hands over at the cuts of the HUD's frame, after each state the real world can play, as "
    "support/HudNoticeScenes.cpp's\n"
    "cuts give them. Each cut is read after the port's own show has run (the party's, the duel's), which is when the "
    "next piece starts.\n"
    "The notices: party-cut is the in of the icons, the warnings and the macro (stage 3, with stages 4 and 5 idle) and "
    "duel-cut is their\n"
    "out (stage 14). \"idle-heads\" is the duel's cut of a frame with nothing over the heads: the in of stages 12 and "
    "13. "
    "\"sign\" and\n"
    "\"bubble\" are a character standing beside the hero with a shop sign or a bubble from the game's openers (the "
    "flat "
    "projection of the\n"
    "recording cannot be used on the real camera): their duel-cut is the out of stage 13 and 12. The banner's in is "
    "the "
    "duel's cut\n"
    "(stage 15); its out is read by the replay of the recording (no seam of the real frame sits after the banner).";

constexpr std::string_view SignPressesHeader =
    "chat Task 2, Step 3: the click on a personal shop sign, in the game scene of the harness at 1920 x 1080: the "
    "commands window\n"
    "opened by the panel registry, its shop command (2) chosen with a left click on its button (from the box the "
    "window "
    "places), then a\n"
    "right click with the character beside the hero chosen as the target (the mouse's pick: hand-written): the step "
    "sends the C1 10 3F 05\n"
    "(his key and name; the GameServer received it decoded), the window closes, and the idle step after it asks "
    "nothing more "
    "(it sends the hero's turn, C1 05 18).";

std::string HandOffLine(const Client::Tests::BatchHandOff& handOff)
{
    return std::format(
        "blend={} alphaTest={} texture={} color={:08x},{:08x},{:08x},{:08x}", static_cast<int>(handOff.blend),
        handOff.alphaTest, handOff.texture, std::bit_cast<std::uint32_t>(handOff.color.red),
        std::bit_cast<std::uint32_t>(handOff.color.green), std::bit_cast<std::uint32_t>(handOff.color.blue),
        std::bit_cast<std::uint32_t>(handOff.color.alpha));
}

class HudRealTest : public Client::Tests::GuiScene
{
protected:
    // The world as a state starts: the pieces the notices read, as the entry leaves them.
    void StartAfresh()
    {
        for (int step = 0; step < 6; ++step)
            Run("settle");
        Client::Kernel::WorldState& world = *m_world;
        world.OwnCharacter().ClearEquipmentForEntry();
        world.Hero().flags78 = 0;
        world.Hero().pet.model = 0xffff;
        world.Hud().macroTime = 0;
        world.Hud().summonLife = 0;
        world.Hud().partyCount = 0;
        world.Panels().party = 0;
        world.Panels().trade = 0;
        world.PersonalShop().titles.clear();
        for (Client::Chat::ChatBubble& bubble : world.States().chat.bubbles)
            bubble = Client::Chat::ChatBubble{};
        Run("settle");
    }

    // The batch at the two cuts of the HUD's frame in a real frame: the party's life bars (after the party's own show)
    // and the duel's score (after the duel's own show).
    struct RealCuts
    {
        std::optional<Client::Tests::BatchHandOff> party;
        std::optional<Client::Tests::BatchHandOff> duel;
    };

    RealCuts PlayedOnTheRealScene(const std::function<void(Client::Tests::HudWorld&)>& setUp,
                                  Client::Tests::HudScene& ruler)
    {
        StartAfresh();
        Client::Crt::CrtRandom random;
        Client::Tests::HudWorld world{.world = *m_world,
                                      .random = random,
                                      .data = *m_data,
                                      .log = m_log,
                                      .measure = ruler.tap,
                                      .screen = Screen(),
                                      .projection = nullptr};
        if (setUp)
            setUp(world);
        RealCuts cuts;
        const Client::Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Client::Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        auto& ports = m_world->States();
        const auto party = ports.partyWindow.ports.show;
        const auto duel = ports.social.duelPorts.show;
        ports.partyWindow.ports.show = [&](Client::Party::PartyLayer layer, const Client::Party::PartyView& view)
        {
            if (party)
                party(layer, view);
            if (layer == Client::Party::PartyLayer::Life && batch != nullptr)
                cuts.party = Client::Tests::HandOffOf(*batch);
        };
        ports.social.duelPorts.show = [&](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
        {
            if (duel)
                duel(layer, view);
            if (layer == Client::Social::DuelLayer::Score && batch != nullptr)
                cuts.duel = Client::Tests::HandOffOf(*batch);
        };
        Run("measured");
        ports.partyWindow.ports.show = party;
        ports.social.duelPorts.show = duel;
        m_target.onFlush = {};
        return cuts;
    }

    // A character standing beside the hero (the 12 packets bring him), who is in view on the real camera.
    static void StandBesideTheHero(Client::Kernel::WorldState& world, std::size_t slot, std::string_view name)
    {
        Client::Kernel::ActorState& other = world.Actors()[slot];
        const Client::Kernel::ActorState& hero = world.Hero();
        other.alive = true;
        other.seen = true;
        other.kind = Client::Kernel::PlayerKind;
        other.type = 0x20a;
        other.key = 0x0456;
        other.word1f2 = 0xffff;
        other.cellX = hero.cellX;
        other.cellY = hero.cellY;
        other.position = hero.position;
        other.name.fill(std::byte{0});
        for (std::size_t at = 0; at < name.size(); ++at)
            other.name[at] = static_cast<std::byte>(name[at]);
    }

    static void ExpectTheLine(std::vector<std::string>& lines, std::string_view name, const RealCuts& real,
                              const Client::Tests::BatchHandOff* in, const Client::Tests::BatchHandOff* out)
    {
        ASSERT_TRUE(real.party.has_value()) << name;
        ASSERT_TRUE(real.duel.has_value()) << name;
        if (in != nullptr)
        {
            EXPECT_EQ(*in, *real.party) << name << " in";
        }
        if (out != nullptr)
        {
            EXPECT_EQ(*out, *real.duel) << name << " out";
        }
        lines.push_back(
            std::format("{} party-cut=[{}] duel-cut=[{}]", name, HandOffLine(*real.party), HandOffLine(*real.duel)));
    }
};

// What a real game frame hands over at the cuts (lesson 17): the "in" and the "out" of each state of the notices that
// the real world can play are the batch the recording says (data/hud-notices/handoff.txt), in the frame of the real
// scene; the banner's in is the duel's cut; the bubbles' and the signs' in is the idle frame's and their out the
// character's beside the hero, whose drawing must differ from the idle one's (it did draw).
TEST_F(HudRealTest, TheRealFramesHandOverTheRecordedBatchAtTheCuts)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Tables::GameData& data = loaded.Value();
    Client::Tests::HudScene ruler(data, Screen());
    std::vector<std::string> lines;
    const auto find = [](std::span<const HudState> states, std::string_view name) -> const HudState&
    {
        const auto found = std::ranges::find_if(states, [name](const HudState& one) { return one.name == name; });
        EXPECT_NE(found, states.end()) << name;
        return *found;
    };
    for (const std::string_view name :
         std::array<std::string_view, 12>{"icon-bit-200", "icons-all", "arrows-100", "arrows-and-bolts",
                                          "helper-fenrir", "summon-100", "durability-broken", "durability-20",
                                          "durability-every-slot", "macro-100", "macro-1", "helper-with-arrows"})
    {
        const HudState& state = find(Client::Tests::HudNoticeStates(), name);
        const RealCuts real = PlayedOnTheRealScene(state.setUp, ruler);
        const DrawnHud recorded = Client::Tests::DrawnHudState(state, Screen(), data);
        ExpectTheLine(lines, name, real, &recorded.in, &recorded.drawn.handOff);
    }
    // The banner (stage 15): its in is the duel's cut, which the real frame reads after the duel's show.
    for (const std::string_view name : {"banner-normal-fading-in", "banner-slides-off"})
    {
        const HudState& state = find(Client::Tests::HudNoticeStates(), name);
        const RealCuts real = PlayedOnTheRealScene(state.setUp, ruler);
        const DrawnHud recorded = Client::Tests::DrawnHudState(state, Screen(), data);
        ASSERT_TRUE(real.duel.has_value()) << name;
        EXPECT_EQ(*real.duel, recorded.in) << name << " in";
        lines.push_back(std::format("{} duel-cut=[{}]", name, HandOffLine(*real.duel)));
    }
    // The heads (stages 12 and 13).
    const DrawnHud bubble =
        Client::Tests::DrawnHudState(find(Client::Tests::HeadStates(), "bubble-one"), Screen(), data);
    const DrawnHud sign = Client::Tests::DrawnHudState(find(Client::Tests::HeadStates(), "sign-one"), Screen(), data);
    const RealCuts idle = PlayedOnTheRealScene({}, ruler);
    ASSERT_TRUE(idle.duel.has_value());
    EXPECT_EQ(bubble.in, sign.in);
    EXPECT_EQ(*idle.duel, bubble.in) << "idle heads: the in of stages 12 and 13";
    lines.push_back(std::format("idle-heads duel-cut=[{}]", HandOffLine(*idle.duel)));
    const RealCuts signed_ = PlayedOnTheRealScene(
        [&](Client::Tests::HudWorld& world)
        {
            const std::size_t slot = world.world.HeroIndex() + 1;
            StandBesideTheHero(world.world, slot, "Zorzal");
            Client::Social::AddShopTitle(world.world, world.world.Actors()[slot].key, slot, "Vendo armas");
        },
        ruler);
    ASSERT_TRUE(signed_.duel.has_value());
    EXPECT_EQ(*signed_.duel, sign.drawn.handOff) << "sign out";
    // The sign leaves the batch in the state it found it (alpha, white, alpha test on, texture on), so the hand-off
    // does not show that it drew: the sign's own place (+0x48, +0x4c) written by the draw does.
    for (const auto& [index, placed] : m_world->PersonalShop().titles)
        EXPECT_TRUE(placed.visible && (placed.x != 0 || placed.y != 0)) << "the sign of " << index << " was not drawn";
    EXPECT_FALSE(m_world->PersonalShop().titles.empty());
    lines.push_back(std::format("sign duel-cut=[{}]", HandOffLine(*signed_.duel)));
    const RealCuts spoke = PlayedOnTheRealScene(
        [&](Client::Tests::HudWorld& world)
        {
            const std::size_t slot = world.world.HeroIndex() + 1;
            StandBesideTheHero(world.world, slot, "Zorzal");
            const auto said = Client::Chat::AddChatBubble(
                world.world, world.world.States().chat,
                Client::Chat::ChatBubbleMeasure{.measure = ruler.tap, .screen = Screen(), .texts = &*data.text},
                "Zorzal", "hola", slot, Client::Chat::ChatBubbleMode::Chat);
            EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
        },
        ruler);
    ASSERT_TRUE(spoke.duel.has_value());
    EXPECT_EQ(*spoke.duel, bubble.drawn.handOff) << "bubble out";
    // As the sign, the bubble leaves the batch as it found it: its box (+0x278..+0x284) written by the draw says it
    // drew.
    const auto live = std::ranges::count_if(m_world->States().chat.bubbles, [](const Client::Chat::ChatBubble& one)
                                            { return (one.nameTime > 0 || one.time1 > 0) && one.width > 0; });
    EXPECT_EQ(live, 1) << "the bubble was not drawn";
    lines.push_back(std::format("bubble duel-cut=[{}]", HandOffLine(*spoke.duel)));
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("hud-notices", "real-handoff.txt"), lines, RealHandOffHeader))
        ADD_FAILURE() << differ;
}

// The click on a shop sign (0x406b02), through the scene's own steps: the commands window opens from the panel
// registry, a left click on the shop command's button chooses it, and a right click with the character beside the hero
// chosen sends the C1 10 3F 05 with his key and name; the click that chose the command and the idle step after send
// nothing.
TEST_F(HudRealTest, AClickOnAShopSignAsksForItsItems)
{
    StartAfresh();
    Client::Kernel::WorldState& world = *m_world;
    const std::size_t slot = world.HeroIndex() + 1;
    // Hand-written: a player next to the hero (the 12 packets bring it); the sign comes from its opener.
    StandBesideTheHero(world, slot, "Zorzal");
    Client::Social::AddShopTitle(world, world.Actors()[slot].key, slot, "Vendo armas");
    {
        Client::Crt::CrtRandom scratch;
        Client::Ui::PanelRegistry panels(world, scratch);
        const auto opened = panels.Open(Client::Ui::CommandsPanel);
        ASSERT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
        ASSERT_TRUE(opened.Value());
    }
    std::vector<std::string> lines{"stretch sign-click"};
    lines.push_back(FrameLine("commands-open", {}));
    ASSERT_NE(world.Panels().delegated.commands, 0);
    EXPECT_NE(world.Panels().delegated.commandsWindow.chosen, 2) << "the shop command is chosen already";
    // The left click on the button of command 2, from the box the window placed.
    const Client::Kernel::HudState& hud = world.Hud();
    const Client::Kernel::LayoutBox& box = hud.commandsLayout.buttons[2];
    const glm::vec2 center{static_cast<float>(hud.commandsX + box.left) + static_cast<float>(box.width) * 0.5f,
                           static_cast<float>(hud.commandsY + box.top) + static_cast<float>(box.height) * 0.5f};
    for (std::string& line : Play(Client::Tests::ScenePress{.gesture = Client::Tests::Gesture::Left,
                                                            .canvas = Client::Render::Canvas::Right,
                                                            .reference = center,
                                                            .note = "choose-the-shop-command"}))
        lines.push_back(std::move(line));
    EXPECT_EQ(world.Panels().delegated.commandsWindow.chosen, 2) << "the left click did not choose the command";
    for (std::size_t at = 1; at < lines.size(); ++at)
        EXPECT_NE(lines[at].find(" | sent -"), std::string::npos) << "the left click sent something: " << lines[at];
    // The right click with the target chosen (hand-written: the mouse's pick, 0x6c8e30, which the step reads).
    world.SelectedTargets()[2] = static_cast<std::int32_t>(slot);
    MoveTo(center.x, center.y, Client::Render::Canvas::Right);
    Button(Client::Input::MouseButton::Right, true);
    const std::string click = FrameLine("right-click-the-target", {});
    Button(Client::Input::MouseButton::Right, false);
    const std::string idle = FrameLine("idle", {});
    lines.push_back(click);
    lines.push_back(idle);
    // The bytes the GameServer received, decoded: C1, 16 bytes, 0x3f 0x05, the key (BE) and the name (10 bytes).
    const std::string expected = " c1103f050456" + HexOf("Zorzal") + "00000000";
    EXPECT_NE(click.find(expected), std::string::npos) << "the right click did not send the shop request: " << click;
    EXPECT_EQ(click.find("3f05", click.find(expected) + expected.size()), std::string::npos) << "sent twice: " << click;
    // The command closes its window (CloseAfterTheCommand) and the idle step asks nothing more: the only packet it
    // sends is the hero's turn toward the target (C1 05 18), which the click set up.
    EXPECT_EQ(world.Panels().delegated.commands, 0) << "the command left its window open";
    EXPECT_EQ(idle.find("3f05"), std::string::npos) << "the idle step asked again: " << idle;
    EXPECT_NE(idle.find(" | sent c10518"), std::string::npos) << idle;
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("heads", "presses-sign.txt"), lines, SignPressesHeader))
        ADD_FAILURE() << differ;
}
} // namespace
