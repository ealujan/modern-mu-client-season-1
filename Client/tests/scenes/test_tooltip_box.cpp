#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Tooltips/TooltipBox.h"
#include "Ui/TooltipView.h"
#include "Ui/UiCanvas.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/TooltipScenes.h"

#include "Gui/TooltipWindows.h"
#include "Render/GuiDrawList.h"
#include <algorithm>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The box of every tooltip (0x5af090), recorded before its view (tooltips Task 1) and drawn again from the view.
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

constexpr std::string_view QuadsHeader =
    "tooltips Task 1, Step 1: the quads of each box state of support/TooltipScenes.h at 1024 x 768 and 1920 x 1080,\n"
    "as 0x5af090 drew them before it had a view (Tooltips/GameTooltips.cpp), with the batch's hand-off after each.\n"
    "At 1024 x 768 \"al-150\" is byte for byte \"centro\" (150 % does not fit there), and each edge's three canvases\n"
    "are one picture; they differ at 1920 x 1080.";

constexpr std::string_view AfterHeader =
    "tooltips Task 1, Step 1: per box state and size, what 0x5af090 left besides its quads: the DC's font and colors,\n"
    "0x77f31b8's pair, the flags, the lines' next and halves, the access counts, the rand(), the packets, each\n"
    "drawn text's bytes (hex) in draw order, and the text cache's entries and used slots.";

// Every state at both sizes, drawn by `draw` (the state's own without one).
std::vector<TooltipDrawn> Everywhere(const std::function<void(Client::Tests::TooltipScene&)>& draw = {})
{
    std::vector<TooltipDrawn> drawn;
    for (const TooltipState& state : Client::Tests::BoxStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Client::Tests::DrawnTooltip(state, screen, draw ? draw : state.draw));
    }
    return drawn;
}

void ExpectTheRecording(const std::vector<TooltipDrawn>& drawn)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const TooltipDrawn& one : drawn)
    {
        quads.push_back(one.quads);
        after.push_back(one.after + " " + one.cache);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("box-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("box-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

TEST(TooltipBoxTest, TodaysBoxDrawsTheRecording)
{
    ExpectTheRecording(Everywhere());
}

// Lesson 13: two states draw or leave something different unless one says it repeats the other.
TEST(TooltipBoxTest, NoTwoStatesAreTwins)
{
    const std::vector<TooltipState> states = Client::Tests::BoxStates();
    const std::vector<TooltipDrawn> drawn = Everywhere();
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    const auto looksAlike = [&drawn](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < sizes; ++size)
        {
            const TooltipDrawn& a = drawn[one * sizes + size];
            const TooltipDrawn& b = drawn[other * sizes + size];
            if (a.quads.vertices != b.quads.vertices ||
                a.after.substr(a.after.find(" font=")) != b.after.substr(b.after.find(" font=")))
                return false;
        }
        return true;
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            EXPECT_EQ(looksAlike(one, other), states[other].sameAs == states[one].name)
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

void PutTheBox(TooltipScene& scene)
{
    const auto put = Tooltips::PutTheTooltip(scene.context, BoxOf(scene));
    EXPECT_TRUE(put.HasValue()) << put.Error();
}

// The view of `box` over a scene's lines.
Ui::TooltipView ViewOf(TooltipScene& scene, const Tooltips::TooltipBox& box)
{
    auto view = Tooltips::FillTheTooltip(scene.context, box);
    EXPECT_TRUE(view.HasValue()) << view.Error();
    return view.HasValue() ? std::move(view).Value() : Ui::TooltipView{};
}

TEST(TooltipBoxTest, TheViewDrawsTheRecording)
{
    if (Client::Tests::RecordingGuiData())
        GTEST_SKIP() << "the recording is today's box's";
    ExpectTheRecording(Everywhere(PutTheBox));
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
    for (std::int32_t color = 0; color <= Tooltips::TooltipGray; ++color)
        lines.push_back({"a line", color});
    lines.push_back({"gold", Tooltips::TooltipGold});
    // A gap lends nothing: the unknown colour keeps the kind of the drawn line above.
    lines.push_back({"\n", Tooltips::TooltipRed});
    lines.push_back({"unknown", Tooltips::TooltipGray + 1});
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

TEST(TooltipBoxTest, EveryByteComesBackInTheDrawing)
{
    std::vector<Client::Tests::BoxLine> lines;
    for (int byte = 0x20; byte <= 0xff; ++byte)
    {
        if (byte % 16 == 0)
            lines.push_back({});
        lines.back().text.push_back(static_cast<char>(byte));
    }
    TooltipScene today(Screen640);
    Client::Tests::PutLines(today, lines);
    Client::Tests::TheBoxAsToday(today);
    TooltipScene scene(Screen640);
    Client::Tests::PutLines(scene, lines);
    const Ui::TooltipView view = ViewOf(scene, BoxOf(scene));
    ASSERT_EQ(view.lines.size(), lines.size());
    for (std::size_t i = 0; i < lines.size(); ++i)
        EXPECT_EQ(view.lines[i].text, Client::Core::DecodeWindows1252(lines[i].text)) << i;
    Tooltips::ShowTheTooltip(scene.context, view);
    EXPECT_EQ(scene.text.Drawn(), today.text.Drawn());
}

std::vector<Client::Tests::DrawnVertex> DrawnOf(TooltipScene& scene)
{
    return Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                     { return Client::Tests::InventoryTextureName(scene.store, slot); });
}

TEST(TooltipBoxTest, ThePortTakesTheBox)
{
    for (const bool takes : {true, false})
    {
        SCOPED_TRACE(takes);
        TooltipScene today({1920, 1080});
        TooltipScene scene({1920, 1080});
        Client::Tests::PutLines(today, Client::Tests::PlainLines());
        Client::Tests::PutLines(scene, Client::Tests::PlainLines());
        std::vector<Ui::TooltipView> shown;
        std::vector<Client::Render::CanvasTransform> canvases;
        const Ui::TooltipPorts ports{
            .show = [&](const Ui::TooltipView& view, const Client::Render::CanvasTransform& canvas)
            {
                shown.push_back(view);
                canvases.push_back(canvas);
                return takes;
            }};
        scene.context.tooltips = &ports;
        {
            const Ui::HudCanvasScope before(today.context, Client::Render::Canvas::Right);
            Client::Tests::TheBoxAsToday(today);
        }
        const Ui::HudCanvasScope right(scene.context, Client::Render::Canvas::Right);
        Client::Tests::Tint(scene);
        PutTheBox(scene);
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(canvases[0], scene.sprites.ActiveCanvas());
        EXPECT_EQ(shown[0].lines.size(), 4u);
        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), Client::Tests::HandOffOf(today.sprites));
        // One that does not take it leaves the ported drawing.
        if (takes)
            EXPECT_TRUE(scene.sprites.Vertices().empty());
        else
            Client::Tests::ExpectTheSameVertices(DrawnOf(scene), DrawnOf(today));
    }
}

// F1's item help draws its columns as frameless boxes of their own after the framed one: the cells are drawn so.
TEST(TooltipBoxTest, TheCellsAreDrawnAsBoxesOfTheirOwn)
{
    const std::vector<Client::Tests::BoxLine> plain = Client::Tests::PlainLines();
    const std::vector<Client::Tests::BoxLine> rows(plain.begin(), plain.begin() + 2);
    const std::vector<Client::Tests::BoxLine> columns(plain.begin() + 2, plain.end());
    TooltipScene today(Screen640);
    Client::Tests::PutLines(today, rows);
    Client::Tests::TheBoxAsToday(today);
    Client::Tests::PutLines(today, columns);
    today.box.framed = false;
    Client::Tests::TheBoxAsToday(today);
    TooltipScene scene(Screen640);
    Client::Tests::PutLines(scene, rows);
    Ui::TooltipView view = ViewOf(scene, BoxOf(scene));
    Client::Tests::PutLines(scene, columns);
    scene.box.framed = false;
    view.cells = ViewOf(scene, BoxOf(scene)).lines;
    Tooltips::ShowTheTooltip(scene.context, view);
    Client::Tests::ExpectTheSameVertices(DrawnOf(scene), DrawnOf(today));
}

std::string ErrorOf(const Tooltips::TooltipBox& box)
{
    TooltipScene scene(Screen640);
    const auto put = Tooltips::PutTheTooltip(scene.context, box);
    EXPECT_FALSE(put.HasValue());
    EXPECT_TRUE(scene.sprites.Vertices().empty());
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
    constexpr std::array<Client::GameGui::TooltipDocument, 1> Items{Client::GameGui::TooltipDocument::Item};
    const auto opened = m_scene->OpenTheTooltips(Items);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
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
