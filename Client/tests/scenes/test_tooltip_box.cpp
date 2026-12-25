#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Gui/TooltipWindows.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Render/CanvasTransform.h"
#include "Tooltips/TooltipBox.h"
#include "Ui/TooltipView.h"
#include "Ui/UiCanvas.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/KeptViews.h"
#include "support/SkinDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The box of every tooltip (0x5af090): its view, what it leaves and the port that takes it. The boxes of the states,
// recorded before the view (tooltips Task 1, data/tooltips/box-*), are what the documents draw
// (tests/gui/test_season1_tooltips.cpp).
namespace
{
using Client::Tests::RecordedCase;
using Client::Tests::TooltipScene;
namespace Ui = Client::Ui;
namespace Tooltips = Client::Tooltips;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

// The recorded line of what `state` left besides its quads on `screen`.
std::string AfterOf(const std::vector<std::string>& after, std::string_view state, Client::Core::PixelSize screen)
{
    const std::string start = std::format("{} {}x{} ", state, screen.width, screen.height);
    const auto line = std::ranges::find_if(after, [&start](const std::string& one) { return one.starts_with(start); });
    EXPECT_NE(line, after.end()) << start;
    return line == after.end() ? std::string() : *line;
}

// For every state and size, what a ported piece after the box can read (the batch, the DC and the flags) is as the
// ported box left it; only the box's texts no longer pass through the text drawer. A state that drew a box starts from
// a tinted colour.
TEST(TooltipBoxTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("box-quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("box-after.txt"));
    const auto withoutTexts = [](const std::string& line) { return line.substr(0, line.find(" texts=")); };
    Client::Tests::KeptViews kept;
    for (const TooltipState& state : Client::Tests::BoxStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const RecordedCase& recorded = Client::Tests::CaseOf(quads, state.name, screen);
            const TooltipDrawn drawn = Client::Tests::DrawnTooltip(state, screen,
                                                                   [&](TooltipScene& scene)
                                                                   {
                                                                       if (!recorded.vertices.empty())
                                                                           Client::Tests::Tint(scene);
                                                                       scene.context.tooltips = &kept.ports;
                                                                       state.draw(scene);
                                                                   });
            EXPECT_EQ(drawn.quads.handOff, recorded.handOff);
            EXPECT_EQ(withoutTexts(drawn.after), withoutTexts(AfterOf(after, state.name, screen)));
        }
    }
}

// Lesson 13: two recorded states drew or left something different unless one says it repeats the other.
TEST(TooltipBoxTest, NoTwoStatesAreTwins)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("box-quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("box-after.txt"));
    const std::vector<TooltipState> states = Client::Tests::BoxStates();
    const auto looksAlike = [&](std::string_view one, std::string_view other)
    {
        return Client::Tests::DrawnAlike(quads, one, other) &&
               std::ranges::all_of(Client::Tests::TooltipScreens,
                                   [&](Client::Core::PixelSize screen)
                                   {
                                       const std::string a = AfterOf(after, one, screen);
                                       const std::string b = AfterOf(after, other, screen);
                                       return a.substr(a.find(" font=")) == b.substr(b.find(" font="));
                                   });
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            EXPECT_EQ(looksAlike(states[one].name, states[other].name), states[other].sameAs == states[one].name)
                << states[one].name << " and " << states[other].name;
        }
    }
}

constexpr Client::Core::PixelSize Screen640{640, 480};

Tooltips::TooltipBox BoxOf(const TooltipScene& scene)
{
    const Client::Tests::BoxCall& box = scene.box;
    return Tooltips::TooltipBox{.source = Ui::TooltipSource::Item,
                                .x = box.x,
                                .y = box.y,
                                .count = box.count,
                                .width = box.width,
                                .mode = box.mode,
                                .framed = box.framed,
                                .anchor = {.x = box.x, .top = box.y, .bottom = box.y}};
}

// The view of `box` over a scene's lines.
Ui::TooltipView ViewOf(TooltipScene& scene, const Tooltips::TooltipBox& box)
{
    auto view = Tooltips::FillTheTooltip(scene.context, box);
    EXPECT_TRUE(view.HasValue()) << view.Error();
    return view.HasValue() ? std::move(view).Value() : Ui::TooltipView{};
}

// At 640 x 480 a unit is a pixel: the plain lines' box is 150 (the longest) + 4 wide and four rows of the last line's
// 13 over 0.90909088 tall, and each line moves down 1.1 times its own height (15 the bold one's).
TEST(TooltipBoxTest, TheViewHoldsThePlaces)
{
    constexpr std::int32_t BoxColumns = 152;
    for (const std::int32_t mode : {1, 2, 3})
    {
        SCOPED_TRACE(mode);
        TooltipScene scene(Screen640);
        Client::Tests::PutLines(scene, Client::Tests::PlainLines());
        scene.box.mode = mode;
        Tooltips::TooltipBox box = BoxOf(scene);
        box.source = Ui::TooltipSource::Skill;
        box.anchor = {.x = 11, .top = 22, .bottom = 33};
        const Ui::TooltipView view = ViewOf(scene, box);
        EXPECT_EQ(view.source, Ui::TooltipSource::Skill);
        EXPECT_EQ(view.anchor, box.anchor);
        EXPECT_TRUE(view.framed);
        EXPECT_EQ(view.left, 243);
        EXPECT_EQ(view.top, 100);
        EXPECT_EQ(view.width, 154.0f);
        EXPECT_EQ(view.height, static_cast<float>(52.0 / static_cast<double>(0.90909088f)));
        EXPECT_TRUE(view.cells.empty());
        ASSERT_EQ(view.lines.size(), 4u);
        const std::array<std::int32_t, 4> tops{100, 116, 130, 145};
        const std::array<std::int32_t, 4> widths{49, 150, 114, 6};
        for (std::size_t i = 0; i < view.lines.size(); ++i)
        {
            SCOPED_TRACE(i);
            const Ui::TooltipLineView& line = view.lines[i];
            EXPECT_EQ(line.left, 244);
            EXPECT_EQ(line.top, tops[i]);
            EXPECT_EQ(line.bold, i == 0);
            const std::int32_t half = (BoxColumns - widths[i]) / 2;
            const std::array<std::pair<std::int32_t, std::int32_t>, 3> columns{
                {{0, BoxColumns}, {-half, widths[i] + 2 * half}, {widths[i] - BoxColumns, BoxColumns}}};
            EXPECT_EQ(line.firstColumn, columns[static_cast<std::size_t>(mode - 1)].first);
            EXPECT_EQ(line.columns, columns[static_cast<std::size_t>(mode - 1)].second);
        }
    }
}

TEST(TooltipBoxTest, EachColourIsItsKind)
{
    using enum Ui::TooltipKind;
    TooltipScene scene(Screen640);
    std::vector<Client::Tests::BoxLine> lines;
    for (std::int32_t color = 0; color <= Tooltips::TooltipOff; ++color)
        lines.push_back({"a line", color});
    lines.push_back({"gold", Tooltips::TooltipGold});
    // A gap lends nothing: the unknown colour keeps the kind of the drawn line above.
    lines.push_back({"\n", Tooltips::TooltipMissing});
    lines.push_back({"unknown", Tooltips::TooltipOff + 1});
    Client::Tests::PutLines(scene, lines);
    const Ui::TooltipView view = ViewOf(scene, BoxOf(scene));
    std::vector<Ui::TooltipKind> kinds;
    for (const Ui::TooltipLineView& line : view.lines)
        kinds.push_back(line.kind);
    EXPECT_EQ(kinds, (std::vector<Ui::TooltipKind>{Normal, Option, Missing, Gold, Excellent, Warning, Archangel, Note,
                                                   HeroRow, SetPiece, Off, Gold, Gold}));
}

TEST(TooltipBoxTest, TheGapCountsTheHalfRowsAbove)
{
    TooltipScene scene(Screen640);
    Client::Tests::PutLines(scene, {{"\n"}, {"\n"}, {"first"}, {" "}, {"second"}, {"third"}, {"\n"}});
    const Ui::TooltipView view = ViewOf(scene, BoxOf(scene));
    ASSERT_EQ(view.lines.size(), 3u);
    EXPECT_EQ(view.lines[0].gap, 2);
    EXPECT_EQ(view.lines[1].gap, 2);
    EXPECT_EQ(view.lines[2].gap, 0);
}

// Every byte of the code page reaches the box's document: the view decodes it and the document's letters encode it
// back.
TEST(TooltipBoxTest, EveryByteComesBackInTheDrawing)
{
    std::vector<Client::Tests::BoxLine> lines;
    for (int byte = 0x20; byte <= 0xff; ++byte)
    {
        if (byte % 16 == 0)
            lines.push_back({});
        lines.back().text.push_back(static_cast<char>(byte));
    }
    TooltipScene scene(Screen640);
    Client::Tests::PutLines(scene, lines);
    const Ui::TooltipView view = ViewOf(scene, BoxOf(scene));
    ASSERT_EQ(view.lines.size(), lines.size());
    for (std::size_t i = 0; i < lines.size(); ++i)
        EXPECT_EQ(view.lines[i].text, Client::Core::DecodeWindows1252(lines[i].text)) << i;

    Client::Tests::SkinDocuments documents(Screen640, Client::Tests::CodedLettersFor);
    ASSERT_NE(documents.host, nullptr);
    auto windows = Client::GameGui::TooltipWindows::Open(*documents.host);
    ASSERT_TRUE(windows.HasValue()) << windows.Error();
    const auto on = Client::Render::ScreenLayout::For(Screen640).Transform(Client::Render::Canvas::Hud);
    windows.Value()->Show(view, on);
    windows.Value()->Draw(view.source, on, documents.list);
    std::vector<std::string> bytes;
    for (const Client::Tests::BoxLine& line : lines)
        bytes.push_back(line.text);
    EXPECT_EQ(Client::Tests::DecodedGuiTexts(documents.list, documents.store), bytes);
}

// The port gets the box with its canvas. Whether it takes it or there is none, nothing is drawn into the batch, which
// is left as the recorded box left it.
TEST(TooltipBoxTest, ThePortTakesTheBox)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("box-quads.txt"));
    const RecordedCase& box = Client::Tests::CaseOf(recorded, "centro", {1920, 1080});
    for (const std::optional<bool> takes :
         {std::optional<bool>(true), std::optional<bool>(false), std::optional<bool>()})
    {
        SCOPED_TRACE(takes.has_value() ? (*takes ? "takes" : "refuses") : "no port");
        TooltipScene scene({1920, 1080});
        Client::Tests::PutLines(scene, Client::Tests::PlainLines());
        std::vector<Ui::TooltipView> shown;
        std::vector<Client::Render::CanvasTransform> canvases;
        const Ui::TooltipPorts ports{
            .show = [&](const Ui::TooltipView& view, const Client::Render::CanvasTransform& canvas)
            {
                shown.push_back(view);
                canvases.push_back(canvas);
                return *takes;
            }};
        if (takes.has_value())
            scene.context.tooltips = &ports;
        const Ui::HudCanvasScope right(scene.context, Client::Render::Canvas::Right);
        Client::Tests::Tint(scene);
        Client::Tests::TheBox(scene);
        ASSERT_EQ(shown.size(), takes.has_value() ? 1u : 0u);
        if (takes.has_value())
        {
            EXPECT_EQ(canvases[0], scene.sprites.ActiveCanvas());
            EXPECT_EQ(shown[0].lines.size(), 4u);
        }
        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), box.handOff);
        EXPECT_TRUE(scene.sprites.Vertices().empty());
    }
}

std::string ErrorOf(const Tooltips::TooltipBox& box)
{
    TooltipScene scene(Screen640);
    Client::Tests::KeptViews kept;
    scene.context.tooltips = &kept.ports;
    const auto put = Tooltips::PutTheTooltip(scene.context, box);
    EXPECT_FALSE(put.HasValue());
    EXPECT_TRUE(kept.views.empty());
    return put.HasValue() ? std::string() : put.Error();
}

class TooltipSceneTest : public Client::Tests::GuiScene
{
protected:
    [[nodiscard]] Ui::TooltipView ViewOfRows(std::int32_t left, const std::vector<std::string>& texts) const
    {
        Ui::TooltipView view{.source = Ui::TooltipSource::Item, .left = left, .top = 10, .width = 90, .height = 40};
        for (const std::string& text : texts)
        {
            const auto row = static_cast<std::int32_t>(view.lines.size());
            view.lines.push_back(
                {.text = text, .left = left + 1, .top = 10 + 15 * row, .firstColumn = 0, .columns = 80});
        }
        return view;
    }

    [[nodiscard]] bool Show(const Ui::TooltipView& view) const
    {
        const auto on = Client::Render::ScreenLayout::For(Screen()).Transform(Client::Render::Canvas::Hud);
        return m_scene->TooltipPort().show(view, on);
    }
};

// The port is there from Enter to Leave. Outside a frame's draw it takes no box.
TEST_F(TooltipSceneTest, TheSceneOpensAndClosesTheTooltips)
{
    const Ui::TooltipPorts& port = m_scene->TooltipPort();
    ASSERT_TRUE(static_cast<bool>(port.show));
    // After a frame's draw too: the frame's canvas is dropped with it.
    Run("drawn");
    EXPECT_FALSE(Show(ViewOfRows(10, {"una"})));
    m_scene->Leave();
    EXPECT_FALSE(static_cast<bool>(m_scene->TooltipPort().show));
    // Left already: TearDown leaves only a scene it is given.
    m_scene = nullptr;
}

// Inside a frame's draw: each box is at its own GUI point, so the second does not change the first.
TEST_F(TooltipSceneTest, TwoBoxesOfOneDocumentAreBothDrawnInAFrame)
{
    const Ui::TooltipView first = ViewOfRows(10, {"primera"});
    const Ui::TooltipView second = ViewOfRows(200, {"segunda", "caja"});
    const auto record = m_target.onGui;
    bool pending = true;
    m_target.onGui = [&](const Client::Render::GuiDrawList& list)
    {
        record(list);
        if (std::exchange(pending, false))
        {
            EXPECT_TRUE(Show(first));
            EXPECT_TRUE(Show(second));
        }
    };
    m_guiPoints.clear();
    Run("drawn");
    m_target.onGui = record;
    ASSERT_FALSE(pending);
    std::vector<std::vector<std::string>> boxes;
    for (const GuiPoint& point : m_guiPoints)
    {
        const bool ours = std::ranges::any_of(point.texts, [](const std::string& text)
                                              { return text == "primera" || text == "segunda"; });
        if (ours)
            boxes.push_back(point.texts);
    }
    ASSERT_EQ(boxes.size(), 2u);
    EXPECT_EQ(std::ranges::count(boxes[0], std::string("primera")), 1);
    EXPECT_EQ(std::ranges::count(boxes[0], std::string("segunda")), 0);
    EXPECT_EQ(boxes[1], (std::vector<std::string>{"segunda", "caja"}));
}

TEST(TooltipBoxTest, AModeTheOriginalLacksStops)
{
    EXPECT_EQ(ErrorOf({.count = 1, .mode = 4}), "0x5af471: la caja de los tooltips con el modo 4 de 0x467060");
}

TEST(TooltipBoxTest, MoreThanThirtyLinesStop)
{
    EXPECT_EQ(ErrorOf({.count = 31}), "0x5af0c5: la caja de 31 renglones lee más allá de los 30 (0x7879f80)");
}
} // namespace
