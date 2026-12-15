#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ActorState.h"
#include "Party/PartyView.h"
#include "Render/PackedColor.h"
#include "Social/DuelView.h"
#include "Social/PersonalShopTitles.h"
#include "Kernel/HudState.h"
#include "Kernel/PersonalShopState.h"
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
    "The batch each state of quads.txt hands over, twice per state: \"<name> in\" is what the group's first ported "
    "piece\n"
    "got (the batch at the party's life bars; for the banner, at the duel's score) and \"<name> out\" what the next "
    "one\n"
    "gets (at the duel's score, the state after the shop signs; for the banner, from DrawTheSlides alone on the same\n"
    "canvas, because the bar's own layer hides what the log leaves at stage 20).";
constexpr std::string_view AfterHeader =
    "chat Task 2, Step 2: per state and size, what the ported drawing left besides its quads: the rand() state, the "
    "DC's\n"
    "font and text colors, the last text's size (0x77f31b8, 0x77f31bc), the probe (durability flags, macro, summon, "
    "party,\n"
    "the bubbles' boxes (+0x278..+0x284) and clocks, the signs' places (+0x48, +0x4c) and blink, the slide queues), "
    "the\n"
    "tooltip's seven lines (color/bold:bytes in hex) and every text the frame drew in draw order (mode D draw, C "
    "clipped\n"
    "at the left, K columns, P columns at pixels, B boxed; the font; the bytes in hex).";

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

    // What a state must show beyond its quads (lesson 13): each named state differs from its plain twin, draws what the
    // brief names (or nothing, where it names that), and what it cannot show through its quads is in the after line.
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

// The banner drawn by itself on its canvas is what the frame drew between the duel's score and the bar's background.
TEST_F(HudRecordTest, TheBannerAloneIsTheBannerOfTheFrame)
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
            Client::Tests::ExpectTheSameVertices(one->alone, one->drawn.vertices);
        }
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
    "chat Task 2: the batch a real game frame (the game scene of the harness at 1920 x 1080, with the GUI host and the "
    "panels'\n"
    "owners) hands over at the cuts of the HUD's frame, after each state of the notices that the real world can play "
    "(the\n"
    "banner needs the text measure of the real fonts and the heads need the real camera: they are only recorded with "
    "the\n"
    "flat projection). \"in\" is what the HUD's first piece of the group got (the party's life bars, stage 3) and "
    "\"out\" what\n"
    "the duel's score got (stage 14), as support/HudNoticeScenes.cpp's cuts give them.";

constexpr std::string_view SignPressesHeader =
    "chat Task 2, Step 3: the click on a personal shop sign, in the game scene of the harness at 1920 x 1080: the shop "
    "command\n"
    "of the commands window chosen (2) on a character with a sign who stands next to the hero, the step that sends the "
    "C1 10 3F 05\n"
    "(his key and name, in C3) and the idle step after it.";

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
        Run("settle");
    }

    // The batch at the two cuts of the HUD's frame in a real frame: the party's life bars and the duel's score.
    struct RealCuts
    {
        std::optional<Client::Tests::BatchHandOff> in;
        std::optional<Client::Tests::BatchHandOff> out;
    };

    RealCuts PlayedOnTheRealScene(const HudState& state, Client::Tests::HudScene& ruler)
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
        state.setUp(world);
        RealCuts cuts;
        const Client::Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Client::Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        auto& ports = m_world->States();
        const auto party = ports.partyWindow.ports.show;
        const auto duel = ports.social.duelPorts.show;
        ports.partyWindow.ports.show = [&](Client::Party::PartyLayer layer, const Client::Party::PartyView& view)
        {
            if (layer == Client::Party::PartyLayer::Life && batch != nullptr)
                cuts.in = Client::Tests::HandOffOf(*batch);
            if (party)
                party(layer, view);
        };
        ports.social.duelPorts.show = [&](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
        {
            if (layer == Client::Social::DuelLayer::Score && batch != nullptr)
                cuts.out = Client::Tests::HandOffOf(*batch);
            if (duel)
                duel(layer, view);
        };
        Run("measured");
        ports.partyWindow.ports.show = party;
        ports.social.duelPorts.show = duel;
        m_target.onFlush = {};
        return cuts;
    }
};

// What a real game frame hands over at the cuts (lesson 17): the "in" and the "out" of each state of the notices that
// the real world can play are the batch the recording says (data/hud-notices/handoff.txt), in the frame of the real
// scene.
TEST_F(HudRealTest, TheRealFramesHandOverTheRecordedBatchAtTheCuts)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Tables::GameData& data = loaded.Value();
    Client::Tests::HudScene ruler(data, Screen());
    constexpr std::array<std::string_view, 12> Played{"icon-bit-200",      "icons-all",     "arrows-100",
                                                      "arrows-and-bolts",  "helper-fenrir", "summon-100",
                                                      "durability-broken", "durability-20", "durability-every-slot",
                                                      "macro-100",         "macro-1",       "helper-with-arrows"};
    std::vector<std::string> lines;
    for (const std::string_view name : Played)
    {
        const auto state = std::ranges::find_if(Client::Tests::HudNoticeStates(),
                                                [name](const HudState& one) { return one.name == name; });
        ASSERT_NE(state, Client::Tests::HudNoticeStates().end()) << name;
        const RealCuts real = PlayedOnTheRealScene(*state, ruler);
        const DrawnHud recorded = Client::Tests::DrawnHudState(*state, Screen(), data);
        ASSERT_TRUE(real.in.has_value()) << name;
        ASSERT_TRUE(real.out.has_value()) << name;
        EXPECT_EQ(*real.in, recorded.in) << name << " in";
        EXPECT_EQ(*real.out, recorded.drawn.handOff) << name << " out";
        lines.push_back(std::format("{} in=[{}] out=[{}]", name, HandOffLine(*real.in), HandOffLine(*real.out)));
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("hud-notices", "real-handoff.txt"), lines, RealHandOffHeader))
        ADD_FAILURE() << differ;
}

// The click on a shop sign: with the shop command chosen on a character with a sign who stands next to the hero, the
// step sends the C1 10 3F 05 with his key and name, in C3 (0x406b02); the idle step after it sends nothing.
TEST_F(HudRealTest, AClickOnAShopSignAsksForItsItems)
{
    for (int step = 0; step < 6; ++step)
        Run("settle");
    Client::Kernel::WorldState& world = *m_world;
    const std::size_t slot = world.HeroIndex() + 1;
    Client::Kernel::ActorState& other = world.Actors()[slot];
    const Client::Kernel::ActorState& hero = world.Hero();
    // Hand-written: a player next to the hero (the 12 packets bring it) and the chosen target and command (the mouse's
    // pick and the window's button).
    other.alive = true;
    other.kind = Client::Kernel::PlayerKind;
    other.type = 0x20a;
    other.key = 0x0456;
    other.cellX = hero.cellX;
    other.cellY = hero.cellY;
    other.position = hero.position;
    const std::string_view name = "Zorzal";
    for (std::size_t at = 0; at < name.size(); ++at)
        other.name[at] = static_cast<std::byte>(name[at]);
    Client::Social::AddShopTitle(world, other.key, slot, "Vendo armas");
    world.Panels().delegated.commands = 1;
    world.Panels().delegated.commandsWindow.chosen = 2;
    world.SelectedTargets()[2] = static_cast<std::int32_t>(slot);
    std::vector<std::string> lines{"stretch sign-click"};
    lines.push_back(FrameLine("click", {}));
    lines.push_back(FrameLine("idle", {}));
    EXPECT_NE(lines[1].find(" | sent"), std::string::npos);
    EXPECT_EQ(lines[1].find(" | sent |"), std::string::npos) << "the click sent nothing: " << lines[1];
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("heads", "presses-sign.txt"), lines, SignPressesHeader))
        ADD_FAILURE() << differ;
}
} // namespace
