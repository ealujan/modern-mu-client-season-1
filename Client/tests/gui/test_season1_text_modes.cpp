#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "support/CodedLetters.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The four mu-text modes that the character, chat and dialogs families share (shared Task 1): `align="end"`,
// `left-box`, `clip-left` and `boxed` draw, through textos-modos.rml, the quads the ported text calls draw, vertex by
// vertex, with the fake letters' texts named by their pixels.
namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

// A screen, the interface's size, and the window's units: reference units on the Hud, or area pixels on the grown Scene
// canvas, which keeps the letters' pixels as the game's windows do.
struct Setting
{
    Core::PixelSize screen;
    int percent = 100;
    GuiUnits units = GuiUnits::Reference;
};

void PrintTo(const Setting& setting, std::ostream* out)
{
    *out << std::format("{}x{}_{}pct_{}", setting.screen.width, setting.screen.height, setting.percent,
                        setting.units == GuiUnits::Reference ? "Reference" : "AreaPixels");
}

std::string NameOf(const ::testing::TestParamInfo<Setting>& info)
{
    return std::format("{}x{}_{}pct_{}", info.param.screen.width, info.param.screen.height, info.param.percent,
                       info.param.units == GuiUnits::Reference ? "Reference" : "AreaPixels");
}

// What a text slot holds, by its letters and its pixels: a slot's number is the cache's.
Tests::TextureNamer NamerOf(const Tests::FakeTextureStore& store)
{
    return [&store](std::optional<Render::TextureSlot> slot) -> std::string
    {
        if (!slot.has_value())
            return {};
        const auto loaded = store.Find(*slot);
        if (!loaded.has_value())
            return std::format("slot {}", slot->value);
        const std::vector<std::uint8_t>& pixels = loaded->texture.pixels;
        const std::uint64_t hash = Tests::Fnv1a64(std::as_bytes(std::span(pixels)));
        return std::format("text '{}' {}x{} #{:016x}", Tests::DecodedText(loaded->texture), loaded->texture.width,
                           loaded->texture.height, hash);
    };
}

constexpr std::array<const char*, 13> Fields{"texto",
                                             "fuente",
                                             "alinear",
                                             "caja",
                                             "columnas",
                                             "cajaDesdeLaIzquierda",
                                             "recorte",
                                             "renglon",
                                             "columnasDelPrefijo",
                                             "colorDelPrefijo",
                                             "sujetarY",
                                             "izquierda",
                                             "arriba"};

// The text, as the document gets it (UTF-8) and as the ported call draws it (Windows-1252), and the mode's attributes,
// each as the document's string ("" is not set).
struct Line
{
    std::string utf8;
    std::string bytes;
    std::string font = "normal";
    int left = 100;
    int top = 50;
    std::string align;
    std::string box;
    std::string columns;
    std::string leftBox;
    std::string clipLeft;
    std::string boxed;
    std::string prefixColumns;
    std::string prefixColor;
    std::string clampY;

    [[nodiscard]] FontKind Font() const
    {
        return font == "bold" ? FontKind::Bold : FontKind::Normal;
    }
};

Line Plain(std::string text)
{
    Line line;
    line.utf8 = text;
    line.bytes = std::move(text);
    return line;
}

// The ported side: a batch on the canvas and the drawer, with the game's letters in CodedLetters.
struct PortedSide
{
    explicit PortedSide(const Render::CanvasTransform& canvas) : cache(letters, store), drawer(cache, batch, log)
    {
        batch.Begin(canvas.screen);
        batch.SetCanvas(canvas);
    }

    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Tests::CodedLetters letters;
    Tests::FakeTextureStore store;
    Render::SpriteBatch batch;
    Render::Text::TextCache cache;
    Render::Frame::TextCacheDrawer drawer;
};

// How the ported call is given a place: the windows' code passes a design place, converted from an area pixel in an
// area-pixel window; the bubbles' lines take the pixels as they are.
struct Place
{
    int x = 0;
    int y = 0;
};

class Season1TextModesTest : public ::testing::TestWithParam<Setting>
{
protected:
    void SetUp() override
    {
        m_scale.emplace(GetParam().percent);
        m_model.Bind("texto", &m_text);
        m_model.Bind("fuente", &m_font);
        m_model.Bind("alinear", &m_align);
        m_model.Bind("caja", &m_box);
        m_model.Bind("columnas", &m_columns);
        m_model.Bind("cajaDesdeLaIzquierda", &m_leftBox);
        m_model.Bind("recorte", &m_clipLeft);
        m_model.Bind("renglon", &m_boxed);
        m_model.Bind("columnasDelPrefijo", &m_prefixColumns);
        m_model.Bind("colorDelPrefijo", &m_prefixColor);
        m_model.Bind("sujetarY", &m_clampY);
        m_model.Bind("izquierda", &m_left);
        m_model.Bind("arriba", &m_top);
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
                                    GetParam().screen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        const auto window = m_host->Open("textos-modos", m_model, GetParam().units);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
    }

    void TearDown() override
    {
        m_host.reset();
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        const Render::ScreenLayout layout = Render::ScreenLayout::For(GetParam().screen);
        return GetParam().units == GuiUnits::Reference ? layout.Transform(Render::Canvas::Hud)
                                                       : layout.Grown(Render::Canvas::Scene);
    }

    // The document's drawing of `line`, as vertices.
    [[nodiscard]] std::vector<Tests::DrawnVertex> Drawn(const Line& line)
    {
        m_text = line.utf8;
        m_font = line.font;
        m_align = line.align;
        m_box = line.box;
        m_columns = line.columns;
        m_leftBox = line.leftBox;
        m_clipLeft = line.clipLeft;
        m_boxed = line.boxed;
        m_prefixColumns = line.prefixColumns;
        m_prefixColor = line.prefixColor;
        m_clampY = line.clampY;
        m_left = line.left;
        m_top = line.top;
        for (const char* field : Fields)
            m_model.Changed(field);
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, Canvas(), m_list);
        return Tests::VerticesOf(m_list, NamerOf(m_store));
    }

    // The ported call `ported` makes on a batch like the document's, as vertices, given where the line lands in
    // the design.
    [[nodiscard]] std::vector<Tests::DrawnVertex> Ported(const Line& line,
                                                         const std::function<void(PortedSide&, const Place&)>& ported)
    {
        PortedSide side(Canvas());
        const Core::PixelSize area = side.batch.Screen();
        Place design{line.left, line.top};
        if (GetParam().units == GuiUnits::AreaPixels)
            design = {Render::Text::DesignX(line.left, area), Render::Text::DesignY(line.top, area)};
        ported(side, design);
        return Tests::VerticesOf(side.batch, NamerOf(side.store));
    }

    // A box of `columns` reference columns, as the original brings it to pixels: area pixels in an area-pixel window.
    [[nodiscard]] int BoxPixels(const PortedSide& side, std::uint32_t columns) const
    {
        if (GetParam().units == GuiUnits::AreaPixels)
            return static_cast<int>(columns);
        return static_cast<int>(Render::PixelsFromReferenceX(columns, side.batch.Screen()));
    }

    // The document's drawing of `line` is `ported`'s, and the ported call drew something unless `empty`.
    void ExpectTheSame(const Line& line, const std::function<void(PortedSide&, const Place&)>& ported,
                       bool empty = false)
    {
        const std::vector<Tests::DrawnVertex> drawn = Drawn(line);
        const std::vector<Tests::DrawnVertex> expected = Ported(line, ported);
        EXPECT_EQ(expected.empty(), empty);
        Tests::ExpectTheSameVertices(drawn, expected);
        Tests::ExpectNoWarning(m_sink);
    }

    // 0x467060's mode 1 as WindowDrawing::DrawClipped draws it: `width` columns from x, whole background, and a wider
    // text shows from column cx − width, with an empty text measuring "0" (0x4670ba).
    static void DrawFromTheLeft(PortedSide& side, const Place& at, const Line& line, int width)
    {
        const Render::Text::TextStyle style{.font = line.Font(), .colors = {}};
        const int measured =
            side.drawer.Measure(line.Font(), line.bytes.empty() ? std::string_view("0") : line.bytes).width;
        side.drawer.DrawColumns(at.x, at.y, line.bytes, style, width < measured ? measured - width : 0, width);
    }

    static void DrawTheEnd(PortedSide& side, const Place& at, const Line& line)
    {
        const Render::Text::TextStyle style{.font = line.Font(), .colors = {}};
        const Render::Text::TextExtent extent = side.drawer.Measure(line.Font(), line.bytes);
        side.drawer.Draw(Render::Text::EndingAt(at.x, extent, side.batch.Screen()), at.y, line.bytes, style);
    }

    // 0x467060's mode 6 with a negative x, drawn from the element's left: the text shifts −x columns and shows cx + x
    // of them. DrawClippedAtLeft draws from the screen's left alone, so this is its DrawColumns twin at `at`.
    static void DrawClipped(PortedSide& side, const Place& at, const Line& line, int clip)
    {
        const Render::Text::TextStyle style{.font = line.Font(), .colors = {}};
        const int columns = side.drawer.Measure(line.Font(), line.bytes).width + clip;
        if (clip < 0 && columns > 0)
            side.drawer.DrawColumns(at.x, at.y, line.bytes, style, -clip, columns);
    }

    // 0x553e50 and 0x554000 take screen pixels: a reference window's left and top are scaled to them as DrawLabelled
    // does, and an area-pixel window's are the pixels.
    void DrawBoxed(PortedSide& side, const Line& line, const Render::Text::BoxShape& shape, bool clampY) const
    {
        const Render::Text::TextStyle style{.font = line.Font(), .colors = {}};
        const Core::PixelSize area = side.batch.Screen();
        const bool reference = GetParam().units == GuiUnits::Reference;
        const int left = reference ? static_cast<int>(Render::ScaleX(static_cast<float>(line.left), area)) : line.left;
        const int top = reference ? static_cast<int>(Render::ScaleY(static_cast<float>(line.top), area)) : line.top;
        side.drawer.DrawBoxed(left, top, line.bytes, style, shape, clampY);
    }

    // The document's own models and what they hold, before the host, which they outlive.
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    Gui::FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    std::optional<Tests::ScopedInterfaceScale> m_scale;
    Render::GuiDrawList m_list;
    GuiModel m_model{"modos"};
    std::string m_text;
    std::string m_font = "normal";
    std::string m_align;
    std::string m_box;
    std::string m_columns;
    std::string m_leftBox;
    std::string m_clipLeft;
    std::string m_boxed;
    std::string m_prefixColumns;
    std::string m_prefixColor;
    std::string m_clampY;
    int m_left = 0;
    int m_top = 0;
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

const std::vector<Setting> Settings{{Xga, 100, GuiUnits::Reference},  {FullHd, 100, GuiUnits::Reference},
                                    {Xga, 150, GuiUnits::Reference},  {FullHd, 150, GuiUnits::Reference},
                                    {Xga, 100, GuiUnits::AreaPixels}, {FullHd, 100, GuiUnits::AreaPixels},
                                    {Xga, 150, GuiUnits::AreaPixels}, {FullHd, 150, GuiUnits::AreaPixels}};

INSTANTIATE_TEST_SUITE_P(Screens, Season1TextModesTest, ::testing::ValuesIn(Settings), NameOf);

// The helper's name "Ángel guardián" and the raven's name at _ftol(x) + 50, ending at their place; an empty text draws
// nothing.
TEST_P(Season1TextModesTest, AnEndAlignedTextEndsWhereTheDrawerEndsIt)
{
    Line helper;
    helper.utf8 = "\xc3\x81ngel guardi\xc3\xa1n";
    helper.bytes = "\xc1ngel guardi\xe1n";
    helper.left = 320;
    helper.top = 40;
    helper.align = "end";
    Line raven = Plain("Razor");
    raven.left = 262 + 50;
    raven.top = 12;
    raven.align = "end";
    raven.font = "bold";
    for (const Line& line : {helper, raven})
    {
        SCOPED_TRACE(line.bytes);
        ExpectTheSame(line, [&](PortedSide& side, const Place& at) { DrawTheEnd(side, at, line); });
    }
    Line empty = Plain("");
    empty.left = 320;
    empty.align = "end";
    ExpectTheSame(empty, [&](PortedSide& side, const Place& at) { DrawTheEnd(side, at, empty); }, true);
}

// DrawClipped(x, y, text, BoxWidth(145)): the box's columns from the left with the whole background, and a text wider
// than it showing its end.
TEST_P(Season1TextModesTest, ALeftBoxShowsTheEndOfAWideText)
{
    constexpr std::uint32_t Columns = 145;
    for (const std::string& text : {std::string("Ana"), std::string(100, 'w')})
    {
        SCOPED_TRACE(text.size());
        Line line = Plain(text);
        line.leftBox = std::to_string(Columns);
        ExpectTheSame(line, [&](PortedSide& side, const Place& at)
                      { DrawFromTheLeft(side, at, line, BoxPixels(side, Columns)); });
    }
}

// An empty text measures "0" in the box (0x4670ba), so a box narrower than one letter still cuts as for that.
TEST_P(Season1TextModesTest, AnEmptyTextInALeftBoxMeasuresZero)
{
    for (const std::uint32_t columns : {145u, 2u})
    {
        SCOPED_TRACE(columns);
        Line line = Plain("");
        line.leftBox = std::to_string(columns);
        ExpectTheSame(line, [&](PortedSide& side, const Place& at)
                      { DrawFromTheLeft(side, at, line, BoxPixels(side, columns)); });
    }
}

// 0x5542f0's mode 6 with a negative x: the text shifts −x columns and draws from the element's left with cx + x of
// them, wherever the left is, in either unit kind.
TEST_P(Season1TextModesTest, AClippedTextDrawsFromTheElementsLeft)
{
    for (const std::string& font : {std::string("normal"), std::string("bold")})
    {
        for (const int left : {0, 37, 100})
        {
            SCOPED_TRACE(std::format("{} {}", font, left));
            Line line = Plain("Welcome to MU");
            line.font = font;
            line.left = left;
            line.top = 100;
            line.clipLeft = "-37";
            ExpectTheSame(line, [&](PortedSide& side, const Place& at) { DrawClipped(side, at, line, -37); });
        }
    }
}

// A clip that cuts nothing past the text (the text is narrower than −x) draws nothing, as the original's width of 0.
TEST_P(Season1TextModesTest, AClipWiderThanTheTextDrawsNothing)
{
    Line line = Plain("MU");
    line.left = 100;
    line.clipLeft = "-400";
    ExpectTheSame(line, [&](PortedSide& side, const Place& at) { DrawClipped(side, at, line, -400); }, true);
}

// With x of 0 or more, clip-left changes nothing: the element draws as the same element without it, in whatever mode
// it has, and at its left.
TEST_P(Season1TextModesTest, AClipOfZeroOrMoreDrawsAsWithoutIt)
{
    for (const std::string& clip : {std::string("0"), std::string("12")})
    {
        for (const char* mode : {"plain", "box", "columns", "end"})
        {
            SCOPED_TRACE(clip + " " + mode);
            Line without = Plain("Welcome to MU");
            without.left = 60;
            without.top = 100;
            if (std::string_view(mode) == "box")
                without.box = "77";
            else if (std::string_view(mode) == "columns")
                without.columns = "3 20";
            else if (std::string_view(mode) == "end")
                without.align = "end";
            Line with = without;
            with.clipLeft = clip;
            const std::vector<Tests::DrawnVertex> expected = Drawn(without);
            EXPECT_FALSE(expected.empty());
            Tests::ExpectTheSameVertices(Drawn(with), expected);
            Tests::ExpectNoWarning(m_sink);
        }
    }
}

// A bubble's or a sign's line (0x553e50 and 0x554000): its box at the pixel the window's units give, the prefix's
// color on its first columns, and the background alone for an empty text.
TEST_P(Season1TextModesTest, ABoxedLineDrawsAsDrawBoxed)
{
    constexpr Render::PackedColor Prefix{0xff00ffc8u};
    struct Case
    {
        std::string name;
        std::string text;
        Render::Text::BoxShape shape;
        bool clampY;
    };
    const Render::Text::BoxShape guildLine{.width = 118, .rows = 2, .prefixColumns = 40, .prefixColor = Prefix};
    const std::vector<Case> cases{
        {"TwoRowsWithAPrefix", "Guild name", guildLine, false},
        {"ClampedY", "Guild name", guildLine, true},
        {"Empty", "", guildLine, false},
        {"A1280ColumnBox", std::string(40, 'm'), {.width = 1280, .rows = 1}, false},
    };
    for (const Case& boxed : cases)
    {
        SCOPED_TRACE(boxed.name);
        Line line = Plain(boxed.text);
        line.left = 100;
        line.top = 30;
        line.boxed = std::format("{} {}", boxed.shape.width, boxed.shape.rows);
        if (boxed.shape.prefixColumns != 0)
        {
            line.prefixColumns = std::to_string(boxed.shape.prefixColumns);
            line.prefixColor = "ff00ffc8";
        }
        line.clampY = boxed.clampY ? "1" : "0";
        ExpectTheSame(line, [&](PortedSide& side, const Place&) { DrawBoxed(side, line, boxed.shape, boxed.clampY); });
    }
}

// Where an element sets two modes, the first of the order draws alone: boxed, clip-left, columns, box, left-box,
// align. Each neighbouring pair gives what its winner gives.
TEST_P(Season1TextModesTest, TheModesWinInTheirOrder)
{
    const Render::Text::BoxShape shape{.width = 118, .rows = 2};
    const Line base = Plain("Ana Perez");
    const auto with = [&base](auto set)
    {
        Line line = base;
        line.top = 60;
        set(line);
        return line;
    };
    // boxed over clip-left.
    Line line = with(
        [](Line& set)
        {
            set.boxed = "118 2";
            set.clipLeft = "-5";
        });
    ExpectTheSame(line, [&](PortedSide& side, const Place&) { DrawBoxed(side, line, shape, false); });
    // clip-left over columns.
    line = with(
        [](Line& set)
        {
            set.left = 20;
            set.clipLeft = "-5";
            set.columns = "3 20";
        });
    ExpectTheSame(line, [&](PortedSide& side, const Place& at) { DrawClipped(side, at, line, -5); });
    // columns over box.
    line = with(
        [](Line& set)
        {
            set.columns = "3 20";
            set.box = "77";
        });
    ExpectTheSame(line, [&](PortedSide& side, const Place& at)
                  { side.drawer.DrawColumns(at.x, at.y, line.bytes, Render::Text::TextStyle{}, 3, 20); });
    // box over left-box.
    line = with(
        [](Line& set)
        {
            set.box = "77";
            set.leftBox = "30";
        });
    ExpectTheSame(line,
                  [&](PortedSide& side, const Place& at)
                  {
                      const Render::Text::TextStyle style{};
                      const Render::Text::CenteredInBox placed =
                          Render::Text::CenterInBox(side.drawer, FontKind::Normal, line.bytes, BoxPixels(side, 77));
                      side.drawer.DrawColumns(at.x, at.y, line.bytes, style, -placed.textColumn, placed.width);
                  });
    // left-box over align="end".
    line = with(
        [](Line& set)
        {
            set.leftBox = "30";
            set.align = "end";
        });
    ExpectTheSame(line,
                  [&](PortedSide& side, const Place& at) { DrawFromTheLeft(side, at, line, BoxPixels(side, 30)); });
}
} // namespace
} // namespace Client::Gui
