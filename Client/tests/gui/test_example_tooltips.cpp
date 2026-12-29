#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/TooltipWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Ui/TooltipView.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/HelpScenes.h"
#include "support/ItemTooltipScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkillTooltipScenes.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's help boxes: every box of the tooltips' recordings in the skin's own letters, whole on the screen
// and off what it names, with every line inside it and in the color of its kind.
namespace Client::GameGui
{
namespace
{
using Tests::TooltipHost;
using Tests::TooltipState;
using Ui::TooltipKind;
using Ui::TooltipSource;

constexpr Core::PixelSize Xga{1024, 768};
constexpr std::array<Core::PixelSize, 4> Screens{{Xga, {1280, 720}, {1920, 1080}, {2560, 1440}}};
constexpr std::array<int, 4> Percents{75, 100, 150, 200};
constexpr Box Screen{0.0f, 0.0f, 640.0f, 480.0f};
constexpr std::array<std::string_view, 4> Documents{"ayuda-objeto", "ayuda-habilidad", "ayuda-conjunto", "ayudas"};
// How far the panel's shadow goes past the box's edge.
constexpr float Shadow = 10.0f;

struct NamedView
{
    std::string name;
    Render::Canvas canvas = Render::Canvas::Hud;
    Ui::TooltipView view;
};

// The boxes that the pieces of the recordings put, at 1024 x 768, where the fake letters are about as tall as the
// game's.
std::vector<NamedView> RecordedViews()
{
    std::vector<NamedView> views;
    const auto addAll = [&views](std::span<const TooltipState> states)
    {
        for (const TooltipState& state : states)
        {
            Ui::TooltipPorts ports{
                .show = [&views, &state](const Ui::TooltipView& view, const Render::CanvasTransform& on)
                { views.push_back({std::string(state.name), on.canvas, view}); }};
            static_cast<void>(Tests::DrawnTooltip(state, Xga,
                                                  [&state, &ports](Tests::TooltipScene& scene)
                                                  {
                                                      scene.context.tooltips = &ports;
                                                      state.draw(scene);
                                                  }));
        }
    };
    addAll(Tests::ItemTooltipStates());
    addAll(Tests::SkillTooltipStates());
    addAll(Tests::HelpStates());
    return views;
}

Ui::TooltipLineView LineOf(std::string text, TooltipKind kind = TooltipKind::Normal, bool bold = false,
                           std::int32_t gap = 0)
{
    return {.text = std::move(text), .kind = kind, .bold = bold, .gap = gap};
}

// An item's box of `rows` lines, its name first, hanging from an item of two cells at the bottom of the inventory's
// grid.
NamedView TallBox(std::size_t rows)
{
    NamedView tall{.name = std::format("a box of {} lines", rows), .canvas = Render::Canvas::Right, .view = {}};
    tall.view = {.source = TooltipSource::Item, .anchor = {.x = 585, .top = 320, .bottom = 360}};
    tall.view.lines.push_back(LineOf("The longest of the names +13", TooltipKind::SetPiece, true));
    for (std::size_t row = 1; row < rows; ++row)
        tall.view.lines.push_back(
            LineOf("Increases the attack success rate +10", TooltipKind::Option, false, row % 6 == 1 ? 2 : 0));
    return tall;
}

// The letter portrait's help, as Messenger/LetterPortrait.cpp hangs it from the picture's foot.
NamedView PortraitHelp()
{
    NamedView help{.name = "the portrait's", .canvas = Render::Canvas::Left, .view = {}};
    help.view = {.source = TooltipSource::Portrait, .anchor = {.x = 400, .top = 270, .bottom = 270}};
    for (const std::string_view text :
         {"Giro de Camera: Zoom In/Out", "Clique esquerdo: Rotacao", "Clique direito: Basico"})
        help.view.lines.push_back(LineOf(std::string(text)));
    return help;
}

// `one` as the game would measure it on `screen`, whose letters are the design width's: the box's height and, for one
// that hangs over what it names, its top, which goes under with no room.
Ui::TooltipView MeasuredOn(const NamedView& one, Core::PixelSize screen, const Render::CanvasTransform& on)
{
    Ui::TooltipView view = one.view;
    std::int32_t halves = 0;
    for (const Ui::TooltipLineView& line : view.lines)
        halves += 2 + line.gap;
    constexpr float RowsApart = 1.1f;
    const auto letter = static_cast<float>(
        Render::Text::FontHeightFor(Render::Text::FontKind::Normal, Render::ScreenLayout::For(screen)));
    const float row = on.ToReference({0.0f, letter * RowsApart}).y - on.ToReference({0.0f, 0.0f}).y;
    view.height = static_cast<float>(halves) * row / 2.0f;
    if (view.source == TooltipSource::FunctionHelp || view.source == TooltipSource::ItemHelp ||
        view.source == TooltipSource::Portrait)
        return view;
    const std::int32_t above = view.anchor.top - static_cast<std::int32_t>(view.height);
    view.top = above >= 0 ? above : view.anchor.bottom;
    return view;
}

// What the documents drew of a box, in its canvas's units: the panel with its shadow, and the edge inside it.
struct ShownBox
{
    DrawnWindow drawn;
    Box edge{};
};

ShownBox ShowOn(TooltipHost& host, const Ui::TooltipView& view, const Render::CanvasTransform& on)
{
    static const std::vector<Data::Textures::Texture> Art = ExampleArt();
    host.ports.show(view, on);
    ShownBox shown{.drawn = ReadTheList(host.documents, on, {}, Art)};
    const auto panel = std::ranges::max_element(shown.drawn.art, {}, [](const DrawnPiece& piece)
                                                { return piece.box.Width() * piece.box.Height(); });
    if (panel != shown.drawn.art.end())
        shown.edge = {panel->box.left + Shadow, panel->box.top + Shadow, panel->box.right - Shadow,
                      panel->box.bottom - Shadow};
    return shown;
}

bool SaysNothing(const Ui::TooltipLineView& line)
{
    return line.text.find_first_not_of(' ') == std::string::npos;
}

// The recordings' boxes and the two they have none of.
std::vector<NamedView> EveryView()
{
    std::vector<NamedView> views = RecordedViews();
    views.push_back(TallBox(30));
    views.push_back(PortraitHelp());
    return views;
}

// `view` with every text 40 % longer.
Ui::TooltipView Longer(Ui::TooltipView view)
{
    for (Ui::TooltipLineView& line : view.lines)
    {
        if (!SaysNothing(line))
            line.text += " " + line.text.substr(0, line.text.size() * 2 / 5);
    }
    return view;
}

TEST(ExampleTooltipsTest, EachDocumentIsTheExamples)
{
    const TooltipHost host(Xga, nullptr, "ejemplo");
    ASSERT_NE(host.windows, nullptr);
    ExpectTheExamplesOwnFiles(*host.documents.host, Documents);
}

// Each line and each cell that says something is a text, whole inside the edge, and nothing else is.
TEST(ExampleTooltipsTest, EveryLineIsInsideItsBox)
{
    TooltipHost host(Xga, nullptr, "ejemplo");
    ASSERT_NE(host.windows, nullptr);
    const std::vector<NamedView> views = EveryView();
    ASSERT_GT(views.size(), 20u);
    for (const NamedView& one : views)
    {
        const Render::CanvasTransform on = Render::ScreenLayout::For(Xga).Transform(one.canvas);
        const Ui::TooltipView measured = MeasuredOn(one, Xga, on);
        for (const Ui::TooltipView& view : {measured, Longer(measured)})
        {
            SCOPED_TRACE(one.name);
            const ShownBox shown = ShowOn(host, view, on);
            const auto lines =
                view.lines.size() - static_cast<std::size_t>(std::ranges::count_if(view.lines, SaysNothing));
            EXPECT_EQ(shown.drawn.texts.size(), lines + view.cells.size());
            for (const DrawnPiece& text : shown.drawn.texts)
                EXPECT_TRUE(!view.framed || IsInside(text.seen, shown.edge, HalfAPixel))
                    << ::testing::PrintToString(text.seen) << " in " << ::testing::PrintToString(shown.edge);
            ExpectTextsApart(shown.drawn);
        }
    }
    for (std::size_t line = 0; line < host.documents.sink.lines.size(); ++line)
        EXPECT_FALSE(IsProblem(host.documents.sink.levels[line])) << host.documents.sink.lines[line];
}

// The whole box is on the screen, at every size of the window and of the interface, also with longer texts.
TEST(ExampleTooltipsTest, EveryBoxIsWholeOnTheScreen)
{
    const std::vector<NamedView> views = EveryView();
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            const Tests::ScopedInterfaceScale scale(percent);
            TooltipHost host(screen, nullptr, "ejemplo");
            ASSERT_NE(host.windows, nullptr);
            for (const NamedView& one : views)
            {
                const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(one.canvas);
                const Ui::TooltipView measured = MeasuredOn(one, screen, on);
                for (const Ui::TooltipView& view : {measured, Longer(measured)})
                {
                    SCOPED_TRACE(std::format("{} on {}x{} at {} %", one.name, screen.width, screen.height, percent));
                    const ShownBox shown = ShowOn(host, view, on);
                    EXPECT_TRUE(!view.framed || IsInside(shown.edge, Screen, HalfAPixel))
                        << ::testing::PrintToString(shown.edge);
                }
            }
        }
    }
}

// The item under the mouse is seen: its box is over it, under it or beside it. A skill's is over it.
TEST(ExampleTooltipsTest, NoBoxCoversWhatItNames)
{
    const std::vector<NamedView> views = EveryView();
    for (const Core::PixelSize screen : Screens)
    {
        TooltipHost host(screen, nullptr, "ejemplo");
        ASSERT_NE(host.windows, nullptr);
        for (const NamedView& one : views)
        {
            const Ui::TooltipSource source = one.view.source;
            if (source != TooltipSource::Item && source != TooltipSource::Skill && source != TooltipSource::Order)
                continue;
            SCOPED_TRACE(std::format("{} on {}x{}", one.name, screen.width, screen.height));
            const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(one.canvas);
            const Ui::TooltipView view = MeasuredOn(one, screen, on);
            const ShownBox shown = ShowOn(host, view, on);
            const auto x = static_cast<float>(view.anchor.x);
            const Box named{x - 5.0f, static_cast<float>(view.anchor.top) + 0.5f, x + 5.0f,
                            static_cast<float>(std::max(view.anchor.bottom, view.anchor.top + 1))};
            EXPECT_FALSE(Overlap(shown.edge, named))
                << ::testing::PrintToString(shown.edge) << " over " << ::testing::PrintToString(named);
        }
    }
}

// A skill of the list may be off the bar's canvas on a wide screen: its help starts at its cell, not at the canvas's
// edge, and with its letters.
TEST(ExampleTooltipsTest, AHelpOffTheCanvasStartsAtItsSkill)
{
    constexpr Core::PixelSize Wide{1920, 1080};
    TooltipHost host(Wide, nullptr, "ejemplo");
    ASSERT_NE(host.windows, nullptr);
    NamedView help{.name = "a skill's", .canvas = Render::Canvas::Hud, .view = {}};
    help.view = {.source = TooltipSource::Skill, .anchor = {.x = -103, .top = 370, .bottom = 370}};
    help.view.lines = {LineOf("Poison", TooltipKind::Option, true), LineOf("Mana: 42")};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Wide).Transform(help.canvas);

    const ShownBox shown = ShowOn(host, MeasuredOn(help, Wide, on), on);

    EXPECT_NEAR(shown.edge.left, -103.0f - 16.0f, HalfAPixel);
    EXPECT_LE(shown.edge.bottom, 370.0f);
    EXPECT_EQ(shown.drawn.texts.size(), help.view.lines.size());
}

// The height that caja-ayuda.rml places a box by, `height + 17`, is never less than the box's.
TEST(ExampleTooltipsTest, ABoxIsNoTallerThanTheGamesAndItsMargin)
{
    constexpr float Margin = 17.0f;
    const std::vector<NamedView> views = EveryView();
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            const Tests::ScopedInterfaceScale scale(percent);
            TooltipHost host(screen, nullptr, "ejemplo");
            ASSERT_NE(host.windows, nullptr);
            for (const NamedView& one : views)
            {
                if (one.view.source == TooltipSource::ItemHelp)
                    continue;
                SCOPED_TRACE(std::format("{} on {}x{} at {} %", one.name, screen.width, screen.height, percent));
                const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(one.canvas);
                const Ui::TooltipView view = MeasuredOn(one, screen, on);
                EXPECT_LE(ShowOn(host, view, on).edge.Height(), view.height + Margin + HalfAPixel);
            }
        }
    }
}

struct KindColor
{
    TooltipKind kind{};
    std::uint32_t color = 0; // red, green and blue
    bool onItsGround = false;
};

constexpr std::array<KindColor, 11> KindColors{{{TooltipKind::Normal, 0xece6d6},
                                                {TooltipKind::Option, 0x8fb8ff},
                                                {TooltipKind::Missing, 0xff705c},
                                                {TooltipKind::Gold, 0xf5c451},
                                                {TooltipKind::Excellent, 0x5fe59a},
                                                {TooltipKind::Warning, 0xfff1ea, true},
                                                {TooltipKind::Archangel, 0xf58cf5},
                                                {TooltipKind::Note, 0xeef1ff, true},
                                                {TooltipKind::HeroRow, 0xfff6e0, true},
                                                {TooltipKind::SetPiece, 0x63f07c, true},
                                                {TooltipKind::Off, 0x8f8a7d}}};

std::uint32_t RgbOf(const glm::vec4& color)
{
    const auto channel = [](float value) { return static_cast<std::uint32_t>(std::lround(value * 255.0f)); };
    return channel(color.r) << 16 | channel(color.g) << 8 | channel(color.b);
}

// Each kind has its color, as a name and as a line, and those with a ground in the game have one from edge to edge.
TEST(ExampleTooltipsTest, EachKindHasItsColor)
{
    TooltipHost host(Xga, nullptr, "ejemplo");
    ASSERT_NE(host.windows, nullptr);
    const Render::CanvasTransform on = Render::ScreenLayout::For(Xga).Transform(Render::Canvas::Right);
    for (const KindColor& kind : KindColors)
    {
        SCOPED_TRACE(WordOf(kind.kind));
        NamedView one{.name = "", .canvas = Render::Canvas::Right, .view = {}};
        one.view = {.source = TooltipSource::Item, .anchor = {.x = 500, .top = 300, .bottom = 320}};
        one.view.lines = {LineOf("A name", kind.kind, true), LineOf("A line of it", kind.kind, false, 1)};
        const ShownBox shown = ShowOn(host, MeasuredOn(one, Xga, on), on);
        ASSERT_EQ(shown.drawn.texts.size(), 2u);
        for (const DrawnPiece& text : shown.drawn.texts)
        {
            EXPECT_EQ(std::format("{:06x}", RgbOf(text.color)), std::format("{:06x}", kind.color));
            const auto isItsGround = [&text, &shown](const DrawnPiece& ground)
            {
                constexpr float Near = 1.0f;
                return IsInside(text.box, ground.box, Near) && ground.box.Height() < 25.0f &&
                       std::abs(ground.box.left - shown.edge.left) < Near &&
                       std::abs(ground.box.right - shown.edge.right) < Near;
            };
            EXPECT_EQ(std::ranges::any_of(shown.drawn.flats, isItsGround), kind.onItsGround);
        }
    }
}

// The castle battle's skill can have no name in the installation, and then its tooltip has no line.
TEST(ExampleTooltipsTest, ATooltipWithoutALineHasNoBox)
{
    TooltipHost host(Xga, nullptr, "ejemplo");
    const Render::CanvasTransform on = Render::ScreenLayout::For(Xga).Transform(Render::Canvas::Hud);
    Ui::TooltipView view{.source = TooltipSource::Skill, .anchor = {.x = 39, .top = 73, .bottom = 73}};
    EXPECT_TRUE(ShowOn(host, view, on).drawn.art.empty());
    view.lines.push_back(LineOf("Stern"));
    EXPECT_FALSE(ShowOn(host, view, on).drawn.art.empty());
}

// The portrait's help stays on the picture, 106 units wide, over the letter's buttons, 11 under its anchor.
TEST(ExampleTooltipsTest, ThePortraitsHelpStaysOnThePicture)
{
    TooltipHost host(Xga, nullptr, "ejemplo");
    ASSERT_NE(host.windows, nullptr);
    const NamedView help = PortraitHelp();
    const Render::CanvasTransform on = Render::ScreenLayout::For(Xga).Transform(help.canvas);
    const Ui::TooltipView view = MeasuredOn(help, Xga, on);
    const auto x = static_cast<float>(view.anchor.x);
    const auto y = static_cast<float>(view.anchor.top);
    const Box picture{x - 53.0f, y - 95.0f, x + 53.0f, y + 11.0f};
    for (const Ui::TooltipView& one : {view, Longer(view)})
    {
        const ShownBox shown = ShowOn(host, one, on);
        EXPECT_TRUE(IsInside(shown.edge, picture, HalfAPixel)) << ::testing::PrintToString(shown.edge);
    }
}
} // namespace
} // namespace Client::GameGui
