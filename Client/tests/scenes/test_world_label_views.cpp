#include "Ui/FramePaint.h"
#include "Hud/WorldLabelsView.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252BestFit.h"
#include "Hud/GameHover.h"
#include "Hud/HealthBars.h"
#include "Hud/WorldTexts.h"
#include "Kernel/QueuedHealthBar.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldTextQueue.h"
#include "Maps/MapId.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Tooltips/FloorItemNames.h"
#include "Ui/GameHudContext.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/LabelViewDrawing.h"
#include "support/HudNoticeScenes.h"
#include "support/WorldLabelScenes.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The labels over the world fill views (over the world Task 3): every state of support/WorldLabelScenes.h, at both
// sizes, against the recordings of data/world-labels, which the code before the split drew.
namespace
{
namespace Hud = Client::Hud;
namespace Tooltips = Client::Tooltips;
namespace Kernel = Client::Kernel;
namespace Render = Client::Render;
using Client::Core::PixelSize;
using Client::Tests::DrawnLabels;
using Client::Tests::DrawnLabelState;
using Client::Tests::HudScene;
using Client::Tests::LabelLayer;
using Client::Tests::LabelPorts;
using Client::Tests::LabelScreens;
using Client::Tests::LabelState;
using Tooltips::FloorNameKind;

// The one recorded state that stops: a piece that stops shows nothing, so the name drawn before the bad one is gone.
constexpr std::string_view StoppedState = "piso-sin-nombre";
// The states with floor names, at both sizes: the floor ones and the monster over two names.
constexpr int LookedAt = 78;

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

std::string NameOf(std::string_view state, PixelSize screen)
{
    return std::format("{} {}x{}", state, screen.width, screen.height);
}

// A recorded line by the state and size it starts with.
std::map<std::string, std::string> RecordedLines(std::string_view file, std::string_view after)
{
    std::map<std::string, std::string> lines;
    for (const std::string& line : Client::Tests::ReadLines(Data(file)))
    {
        const std::size_t end = line.find(after);
        if (end != std::string::npos)
            lines.emplace(line.substr(0, end), line);
    }
    return lines;
}

// The recorded line's texts[...], without the brackets.
std::string RecordedTexts(const std::string& after)
{
    const std::size_t begin = after.find("texts[");
    if (begin == std::string::npos || after.empty())
        return "no texts in the line";
    return after.substr(begin + 6, after.size() - begin - 7);
}

// A text as the recordings have it: its font and its Windows-1252 bytes in hex; empty for an empty text, not drawn.
std::string Recorded(Render::Text::FontKind font, std::string_view utf8)
{
    const std::optional<std::string> bytes = Client::Core::EncodeWindows1252Xp(utf8);
    EXPECT_TRUE(bytes.has_value()) << utf8;
    if (!bytes || bytes->empty())
        return {};
    std::string text = std::format("{}:", Client::Tests::FontName(font));
    for (const char byte : *bytes)
        text += std::format("{:02x}", static_cast<unsigned>(static_cast<unsigned char>(byte)));
    return text;
}

Render::Text::FontKind FontOf(bool bold)
{
    return bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal;
}

std::vector<std::string> TextsOf(const Drawn& one)
{
    std::vector<std::string> texts;
    if (one.state.layer == LabelLayer::Texts)
    {
        for (const Hud::WorldTextView& text : one.labels.texts.texts)
            texts.push_back(Recorded(FontOf(true), text.text));
    }
    if (one.state.layer == LabelLayer::Names)
    {
        const Hud::MonsterNameView& monster = one.labels.names.monster;
        if (monster.shown)
            texts.push_back(Recorded(FontOf(monster.bold), monster.text));
        for (const Tooltips::FloorNameView& name : one.labels.names.floor)
            texts.push_back(Recorded(FontOf(name.bold), name.text));
    }
    std::erase(texts, std::string());
    return texts;
}

std::string Joined(const std::vector<std::string>& texts)
{
    std::string joined;
    for (const std::string& text : texts)
        joined += (joined.empty() ? "" : ";") + text;
    return joined;
}

class WorldLabelViewsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    [[nodiscard]] std::vector<Drawn> All(LabelPorts ports = LabelPorts::Kept) const
    {
        std::vector<Drawn> all;
        for (const LabelState& state : Client::Tests::LabelStates())
        {
            for (const PixelSize screen : LabelScreens)
                all.push_back({state, screen, DrawnLabelState(state, screen, m_data, ports)});
        }
        return all;
    }

    [[nodiscard]] DrawnLabels State(std::string_view name, PixelSize screen = LabelScreens[0]) const
    {
        for (const LabelState& state : Client::Tests::LabelStates())
        {
            if (state.name == name)
                return DrawnLabelState(state, screen, m_data);
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    Client::Tables::GameData m_data;
};

// Each view holds the texts that the ported code drew, in its order and with its fonts, and is shown once.
TEST_F(WorldLabelViewsTest, TheViewsHoldWhatTheLabelsDraw)
{
    const auto after = RecordedLines("after.txt", ":");
    for (const Drawn& one : All())
    {
        SCOPED_TRACE(NameOf(one.state.name, one.screen));
        EXPECT_EQ(one.labels.shows, 1);
        if (one.state.layer == LabelLayer::LifeBars || one.state.name == StoppedState)
            continue;
        const auto line = after.find(NameOf(one.state.name, one.screen));
        ASSERT_NE(line, after.end());
        std::string recorded = RecordedTexts(line->second);
        std::string held = Joined(TextsOf(one));
        // The cache draws the first 256 of the crowd's 300; the line has every text asked for.
        EXPECT_EQ(held, recorded);
    }
}

// The life bars' places are those of the gauges' frames, after their clamps.
TEST_F(WorldLabelViewsTest, TheLifeBarsViewHoldsEachClampedBar)
{
    const DrawnLabels inside = State("barra-3");
    ASSERT_EQ(inside.bars.bars.size(), 1u);
    EXPECT_EQ(inside.bars.bars[0].fill, 30);
    EXPECT_EQ(State("barra-derecha-611").bars.bars.at(0).left, 586.0f);
    EXPECT_EQ(State("barra-derecha-612").bars.bars.at(0).left, 585.0f);
    EXPECT_EQ(State("barra-abajo-416").bars.bars.at(0).top, 426.0f);
    EXPECT_EQ(State("barra-izquierda-24").bars.bars.at(0).left, 0.0f);
    EXPECT_EQ(State("barras-tres").bars.bars.size(), 2u);
    EXPECT_EQ(State("barras-tres-segundo").bars.bars.size(), 1u);
}

TEST_F(WorldLabelViewsTest, TheMonstersNameCarriesTheFontItFinds)
{
    const DrawnLabels bold = State("monstruo");
    const DrawnLabels normal = State("monstruo-normal");
    ASSERT_TRUE(bold.names.monster.shown);
    ASSERT_TRUE(normal.names.monster.shown);
    EXPECT_TRUE(bold.names.monster.bold);
    EXPECT_FALSE(normal.names.monster.bold);
    EXPECT_EQ(bold.names.monster.center, 320);
    EXPECT_EQ(State("monstruo-450").names.monster.center, 225);
}

std::string GlobalsLine(const Drawn& one)
{
    return std::format("{} in {} | out {}", NameOf(one.state.name, one.screen),
                       Client::Tests::GlobalsText(one.labels.inGlobals),
                       Client::Tests::GlobalsText(one.labels.outGlobals));
}

// Without ports everything is read and written, the DC too, and nothing is shown.
TEST_F(WorldLabelViewsTest, WithoutPortsTheQueuesStillEmpty)
{
    const auto recorded = RecordedLines("handoff.txt", " in ");
    for (const Drawn& one : All(LabelPorts::None))
    {
        SCOPED_TRACE(NameOf(one.state.name, one.screen));
        EXPECT_TRUE(one.labels.drawn.vertices.empty());
        EXPECT_EQ(one.labels.shows, 0);
        const auto line = recorded.find(NameOf(one.state.name, one.screen));
        ASSERT_NE(line, recorded.end());
        EXPECT_EQ(GlobalsLine(one), line->second);
        if (one.state.name == "texto-tres")
        {
            EXPECT_NE(one.labels.after.find("queued=3/0 left=0/0"), std::string::npos) << one.labels.after;
        }
        if (one.state.name == "barras-tres")
        {
            EXPECT_NE(one.labels.after.find("queued=0/3 left=0/1"), std::string::npos) << one.labels.after;
        }
    }
}

// A set's item's tint is White's: its letters and background, which are LabelViewDrawing's (the documents' are held by
// the gui test's piso-conjunto), set it apart.
TEST_F(WorldLabelViewsTest, EachKindHasItsOwnColour)
{
    constexpr std::array Kinds{FloorNameKind::White,       FloorNameKind::Gold,      FloorNameKind::Archangel,
                               FloorNameKind::Excellent,   FloorNameKind::LevelZero, FloorNameKind::LowLevel,
                               FloorNameKind::MiddleLevel, FloorNameKind::HighLevel, FloorNameKind::SetItem};
    std::set<std::tuple<float, float, float, std::uint32_t, std::uint32_t>> colours;
    for (const FloorNameKind kind : Kinds)
    {
        const Render::Color tint = Client::Tests::FloorNameTint(kind);
        const Render::Text::TextColors text = Client::Tests::FloorNameColors(kind);
        colours.insert({tint.red, tint.green, tint.blue, Render::BitsOf(text.text), Render::BitsOf(text.background)});
    }
    EXPECT_EQ(colours.size(), Kinds.size());
}

// The colour of the last quad that the code before the split drew for a state's names (quads.txt) is the one of the
// last name's kind.
TEST_F(WorldLabelViewsTest, TheLastNamesKindIsTheRecordedColour)
{
    const std::vector<Client::Tests::RecordedCase> recorded =
        Client::Tests::ReadRecordedCases(Client::Tests::RecordedDataDir() / "world-labels" / "quads.txt");
    int looked = 0;
    for (const Drawn& one : All())
    {
        if (one.state.layer != LabelLayer::Names || one.labels.names.floor.empty())
            continue;
        SCOPED_TRACE(NameOf(one.state.name, one.screen));
        const auto drawn = std::ranges::find_if(recorded, [&one](const Client::Tests::RecordedCase& each)
                                                { return each.name == one.state.name && each.screen == one.screen; });
        ASSERT_NE(drawn, recorded.end());
        ASSERT_FALSE(drawn->vertices.empty());
        const Render::Color tint = Client::Tests::FloorNameTint(one.labels.names.floor.back().kind);
        const std::array<std::uint32_t, 4> expected{
            std::bit_cast<std::uint32_t>(tint.red), std::bit_cast<std::uint32_t>(tint.green),
            std::bit_cast<std::uint32_t>(tint.blue), std::bit_cast<std::uint32_t>(tint.alpha)};
        EXPECT_EQ(drawn->vertices.back().color, expected);
        ++looked;
    }
    // Every floor state at both sizes and the monster over two names.
    EXPECT_EQ(looked, LookedAt);
}

TEST_F(WorldLabelViewsTest, ANameWithoutAColourTakesTheLast)
{
    for (const LabelState& state : Client::Tests::LabelStates())
    {
        if (!state.name.starts_with("piso-hereda-"))
            continue;
        SCOPED_TRACE(state.name);
        const DrawnLabels drawn = State(state.name);
        ASSERT_EQ(drawn.names.floor.size(), 2u);
        EXPECT_EQ(drawn.names.floor[0].kind, FloorNameKind::Gold);
        EXPECT_EQ(drawn.names.floor[1].kind, FloorNameKind::Gold);
    }
    const DrawnLabels first = State("piso-blanco");
    ASSERT_EQ(first.names.floor.size(), 1u);
    EXPECT_EQ(first.names.floor[0].kind, FloorNameKind::White);
}

// The code of the first armor of ItemSetType.bmd that belongs to a set, as the state piso-conjunto drops.
std::uint16_t FirstSetArmor(const Client::Tables::GameData& data)
{
    for (std::uint16_t index = 0; index < 32; ++index)
    {
        const auto code =
            static_cast<std::uint16_t>(Client::Tables::ItemCodeOf(Client::Tables::ItemGroup::Armors, index));
        const auto record = data.itemSets->types.Record(code);
        const int set = record ? std::to_integer<int>((*record)[0]) : 0;
        if (set != 0 && set != 0xff)
            return code;
    }
    ADD_FAILURE() << "no armor of a set in ItemSetType.bmd";
    return 0;
}

// A set item paints white on its own background: the name after it that paints nothing is white, not a set's.
TEST_F(WorldLabelViewsTest, ANameAfterASetItemIsOfTheWhiteKind)
{
    HudScene scene(m_data, LabelScreens[0]);
    Client::Tests::StartTheHudScene(scene);
    Client::Ui::GameHudContext context = scene.Context();
    context.setOptions = &m_data.itemSets->options;
    context.setTypes = &m_data.itemSets->types;
    Client::Tests::HudWorld world = scene.AsWorld();
    const std::array items{
        Client::Tests::DroppedItem{.item = FirstSetArmor(m_data), .x = 40, .y = 30, .ancient = 1},
        Client::Tests::DroppedItem{.item = Client::Tables::Word(Client::Tables::ItemCodes::Heart), .x = 80, .y = 60}};
    Client::Tests::DropFloorItems(world, items);
    FloorNameKind inForce = FloorNameKind::Gold;

    const auto set = Tooltips::FloorItemNameOf(context, scene.world.DrawTail().floorItems[0], true, inForce);
    const auto heart = Tooltips::FloorItemNameOf(context, scene.world.DrawTail().floorItems[1], true, inForce);

    ASSERT_TRUE(set.HasValue()) << set.Error();
    ASSERT_TRUE(heart.HasValue()) << heart.Error();
    EXPECT_EQ(set.Value().kind, FloorNameKind::SetItem);
    EXPECT_EQ(heart.Value().kind, FloorNameKind::White);
}

// The entry's 64 bytes without a '\0', the last one an accented letter.
TEST_F(WorldLabelViewsTest, ANameOfAFullEntryIsUtf8)
{
    HudScene scene(m_data, LabelScreens[0]);
    Client::Tests::StartTheHudScene(scene);
    scene.sprites.Begin(scene.screen);
    const std::string bytes = std::string(63, 'a') + "\xF1";
    Kernel::QueueWorldText(scene.world.WorldTexts(), bytes, glm::vec3{0.0f, 0.0f, -370.0f});
    Hud::WorldTextContext texts{.queue = scene.world.WorldTexts(),
                                .projection = &scene.projection,
                                .screen = scene.sprites.Screen(),
                                .measure = scene.tap,
                                .hud = scene.world.Hud()};
    Hud::WorldTextsView shown;
    const Hud::WorldLabelPorts ports{.showTheTexts = [&shown](const Hud::WorldTextsView& view) { shown = view; }};

    ASSERT_TRUE(Hud::ShowTheWorldTexts(texts, &ports).HasValue());

    ASSERT_EQ(shown.texts.size(), 1u);
    EXPECT_EQ(shown.texts[0].text, std::string(63, 'a') + "\xC3\xB1");
}

// A piece that stops shows nothing of itself; what it had already written stays written.
TEST_F(WorldLabelViewsTest, AStoppedPieceShowsNothing)
{
    const auto after = RecordedLines("after.txt", ":");
    for (const PixelSize screen : LabelScreens)
    {
        SCOPED_TRACE(screen.width);
        const DrawnLabels stopped = State(StoppedState, screen);
        EXPECT_EQ(stopped.shows, 1);
        EXPECT_EQ(stopped.names, Hud::WorldNamesView{});
        EXPECT_TRUE(stopped.drawn.vertices.empty());
        const auto line = after.find(NameOf(StoppedState, screen));
        ASSERT_NE(line, after.end());
        std::string recorded = line->second;
        recorded.erase(recorded.find("texts[") + 6, RecordedTexts(recorded).size());
        EXPECT_EQ(std::format("{}: {}", NameOf(StoppedState, screen), stopped.after), recorded);
    }
}

// Without the world pass's projection the queued texts and bars stop: their ports are still called, with empty views.
TEST_F(WorldLabelViewsTest, APieceThatStopsShowsAnEmptyView)
{
    HudScene scene(m_data, LabelScreens[0]);
    Client::Tests::StartTheHudScene(scene);
    scene.sprites.Begin(scene.screen);
    Kernel::QueueWorldText(scene.world.WorldTexts(), "Puerta", glm::vec3{});
    scene.world.HealthBars().push_back(Kernel::QueuedHealthBar{});
    Hud::WorldTextContext texts{.queue = scene.world.WorldTexts(),
                                .screen = scene.sprites.Screen(),
                                .measure = scene.tap,
                                .hud = scene.world.Hud()};
    int shows = 0;
    const Hud::WorldLabelPorts ports{.showTheTexts =
                                         [&shows](const Hud::WorldTextsView& view)
                                     {
                                         ++shows;
                                         EXPECT_TRUE(view.texts.empty());
                                     },
                                     .showTheLifeBars =
                                         [&shows](const Hud::LifeBarsView& view)
                                     {
                                         ++shows;
                                         EXPECT_TRUE(view.bars.empty());
                                     }};

    EXPECT_FALSE(Hud::ShowTheWorldTexts(texts, &ports).HasValue());
    Client::Ui::FramePaint paint;
    EXPECT_FALSE(Hud::ShowTheHealthBars(scene.world.HealthBars(), nullptr, paint, &ports).HasValue());
    EXPECT_EQ(shows, 2);
}

// An empty bar queue is shown once, empty: last frame's bars do not stay.
TEST_F(WorldLabelViewsTest, AnEmptyBarQueueShowsAnEmptyView)
{
    HudScene scene(m_data, LabelScreens[0]);
    Client::Tests::StartTheHudScene(scene);
    scene.sprites.Begin(scene.screen);
    int shows = 0;
    const Hud::WorldLabelPorts ports{.showTheLifeBars = [&shows](const Hud::LifeBarsView& view)
                                     {
                                         ++shows;
                                         EXPECT_TRUE(view.bars.empty());
                                     }};

    Client::Ui::FramePaint paint;
    ASSERT_TRUE(Hud::ShowTheHealthBars(scene.world.HealthBars(), &scene.projection, paint, &ports).HasValue());

    EXPECT_EQ(shows, 1);
}

// Chaos Castle's early return with an NPC picked empties the names: last frame's do not stay.
TEST_F(WorldLabelViewsTest, TheEarlyReturnShowsNoNames)
{
    HudScene scene(m_data, LabelScreens[0]);
    Client::Tests::StartTheHudScene(scene);
    scene.sprites.Begin(scene.screen);
    scene.world.CurrentMap() = Client::Maps::MapId{18};
    std::array<std::int32_t, 5> targets{-1, 3, -1, -1, -1};
    std::int32_t latch = 0;
    std::uint8_t altNames = 1;
    Hud::GameHoverContext hover{.world = scene.world,
                                .chat = scene.world.States().chat,
                                .tail = scene.world.DrawTail(),
                                .random = scene.random,
                                .targets = targets,
                                .hud = scene.world.Hud(),
                                .altLatch = latch,
                                .altNames = altNames,
                                .canvas = scene.sprites.ActiveCanvas(),
                                .measure = scene.tap};
    int shows = 0;
    const Hud::WorldLabelPorts ports{.showTheNames = [&shows](const Hud::WorldNamesView& view)
                                     {
                                         ++shows;
                                         EXPECT_EQ(view, Hud::WorldNamesView{});
                                     }};

    ASSERT_TRUE(Hud::ShowTheHover(hover, &ports).HasValue());

    EXPECT_EQ(shows, 1);
}
} // namespace
