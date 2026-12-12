#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr std::string_view DocumentName = "season1.rml";
// Every test's element: 64 × 48 at (100, 50) of the reference, in dp.
constexpr std::string_view Place = "left: 100dp; top: 50dp; width: 64dp; height: 48dp;";
constexpr float PlaceX = 100.0f;
constexpr float PlaceY = 50.0f;
constexpr float PlaceWidth = 64.0f;
constexpr float PlaceHeight = 48.0f;
// op1_stone.OZJ's buffer, as RmlUi is told its size.
constexpr std::string_view Stone = "Data/Interface/op1_stone.jpg";
constexpr float StoneSide = 128.0f;
constexpr int NormalLetter = 6;
constexpr int BoldLetter = 7;
// "Gráficos" as the document has it, in UTF-8, and as the game's fonts draw it, in Windows-1252.
constexpr std::string_view GraficosUtf8 = "Gr\xc3\xa1"
                                          "ficos";
constexpr std::string_view GraficosWindows1252 = "Gr\xe1"
                                                 "ficos";
// A button's label and its box in reference columns.
constexpr std::string_view Label = "Cerrar";
constexpr std::uint32_t LabelBox = 77;

// Normal letters 6 columns wide, bold ones 7, and the cell as tall as the layout's font: a placement shows the font
// and the screen it was measured with. No ink: the tests look at the quads, and at the column each box's text starts
// at (TextOutA's −firstColumn) if given where to write it.
class LayoutFont final : public Render::Text::IGlyphRasterizer
{
public:
    explicit LayoutFont(const Render::ScreenLayout& layout, std::vector<int>* inkColumns = nullptr)
        : m_layout(layout), m_inkColumns(inkColumns)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind font, std::string_view text) const override
    {
        const int letter = Render::Text::IsBold(font) ? BoldLetter : NormalLetter;
        return {static_cast<int>(text.size()) * letter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(FontKind /*font*/, std::string_view /*text*/, int firstColumn,
                 Render::Text::InkMask /*ink*/) const override
    {
        if (m_inkColumns != nullptr)
        {
            m_inkColumns->push_back(-firstColumn);
        }
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<int>* m_inkColumns;
};

Render::Frame::RasterizerFactory LayoutFonts(std::vector<int>* inkColumns)
{
    return [inkColumns](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<LayoutFont>(layout, inkColumns)); };
}

Render::CanvasTransform CenterOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Center);
}

Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

// A vertex where it lands on the screen, y from the top, and its UV.
struct DrawnVertex
{
    glm::vec2 position;
    glm::vec2 uv;

    friend bool operator==(const DrawnVertex&, const DrawnVertex&) = default;
};

void PrintTo(const DrawnVertex& vertex, std::ostream* out)
{
    *out << std::format("({:.9g}, {:.9g}) uv ({:.9g}, {:.9g})", vertex.position.x, vertex.position.y, vertex.uv.x,
                        vertex.uv.y);
}

// Each command's triangles in index order, moved by its translation.
std::vector<DrawnVertex> Drawn(const Render::GuiDrawList& list)
{
    std::vector<DrawnVertex> drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        for (const std::uint32_t index : list.Indices(command.mesh))
        {
            drawn.push_back({vertices[index].position + command.translation, vertices[index].uv});
        }
    }
    return drawn;
}

// The batch's triangles as the GUI draws them: its y is GL's, from the screen's bottom.
std::vector<DrawnVertex> FromTheTop(const Render::SpriteBatch& batch)
{
    const auto height = static_cast<float>(batch.PixelScreen().height);
    std::vector<DrawnVertex> drawn;
    for (const Render::SpriteVertex& vertex : batch.Vertices())
    {
        drawn.push_back({{vertex.x, height - vertex.y}, {vertex.u, vertex.v}});
    }
    return drawn;
}

// The ported batch on `canvas`, as a quad of the original starts it.
Render::SpriteBatch BatchOn(const Render::CanvasTransform& canvas)
{
    Render::SpriteBatch batch;
    batch.Begin(canvas.screen);
    batch.SetCanvas(canvas);
    return batch;
}

void QuadOf(Render::SpriteBatch& batch, Render::Text::TextExtent extent, int x, int y)
{
    for (const Render::Text::TextPiece& piece : Render::Text::TextPieces(x, y, extent, batch.Screen()))
    {
        batch.Quad(piece.quad);
    }
}

std::uint32_t PackedRgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    constexpr std::uint32_t GreenShift = 8;
    constexpr std::uint32_t BlueShift = 16;
    constexpr std::uint32_t AlphaShift = 24;
    return std::uint32_t{red} | std::uint32_t{green} << GreenShift | std::uint32_t{blue} << BlueShift |
           std::uint32_t{alpha} << AlphaShift;
}

bool IsGuiTextSlot(std::optional<Render::TextureSlot> slot)
{
    return slot.has_value() && slot->value >= Render::FirstGuiTextTextureSlot.value &&
           slot->value < Render::FirstGuiTextTextureSlot.value + Render::GuiTextTextureSlotCount;
}

class Season1ElementsTest : public ::testing::Test
{
protected:
    // `body` alone in a season1 document, opened by a host for `screen` and drawn once on its `canvas`.
    [[nodiscard]] bool Draw(Core::PixelSize screen, std::string_view body,
                            Render::Canvas canvas = Render::Canvas::Center)
    {
        m_canvas = canvas;
        WriteDocument(body);
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = LayoutFonts(&m_inkColumns)},
                                    screen);
        if (!host.HasValue())
        {
            ADD_FAILURE() << host.Error();
            return false;
        }
        m_host = std::move(host).Value();
        auto window = m_host->OpenDocument(DocumentName);
        if (!window.HasValue())
        {
            ADD_FAILURE() << window.Error();
            return false;
        }
        m_window = window.Value();
        DrawAgain(screen);
        return true;
    }

    void DrawAgain(Core::PixelSize screen)
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, Render::ScreenLayout::For(screen).Transform(m_canvas), m_list);
    }

    void WriteDocument(std::string_view body) const
    {
        std::ofstream file(m_folder.Path() / DocumentName);
        file << "<rml><head><style>body { width: 640dp; height: 480dp; } "
                "mu-img, mu-text, mu-rect { position: absolute; display: block; }</style></head><body>"
             << body << "</body></rml>";
    }

    [[nodiscard]] std::size_t LinesWith(std::string_view text) const
    {
        return static_cast<std::size_t>(std::ranges::count_if(m_sink.lines, [text](const std::string& line)
                                                              { return line.find(text) != std::string::npos; }));
    }

    Tests::TemporaryFolder m_folder{"season1-elements"};
    FolderSkinFiles m_skins{m_folder.Path()};
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    // Where each text the host's fonts rasterized starts in its box; before the host, which writes it.
    std::vector<int> m_inkColumns;
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
    Render::Canvas m_canvas = Render::Canvas::Center;
};

// A mu-img's attributes besides its place, and the same quad through the ported batch.
struct ImageCase
{
    std::string name;
    Core::PixelSize screen;
    std::string attributes;
    std::function<void(Render::SpriteBatch&)> ported;
};

void PrintTo(const ImageCase& image, std::ostream* out)
{
    *out << image.name;
}

class Season1ImageTest : public Season1ElementsTest, public ::testing::WithParamInterface<ImageCase>
{
};

TEST_P(Season1ImageTest, MuImageGivesTheSpriteBatchQuad)
{
    const ImageCase& image = GetParam();
    ASSERT_TRUE(Draw(image.screen, std::format(R"(<mu-img src="{}" {} style="{}"/>)", Stone, image.attributes, Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(image.screen));
    image.ported(batch);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_TRUE(m_list.Commands().front().texture.has_value());
}

// 0x647650's image as a front-end button draws it: the 800 × 600 design's factors on `screen`, its frame at row 48.
ImageCase UiImageOn(std::string name, Core::PixelSize screen)
{
    const float scaleX = Render::DesignScale(screen.width, 800);
    const float scaleY = Render::DesignScale(screen.height, 600);
    return ImageCase{
        .name = std::move(name),
        .screen = screen,
        .attributes = std::format(R"(shape="ui-image {} {} 64 128 0 0 48 0 -1")", scaleX, scaleY),
        .ported =
            [scaleX, scaleY](Render::SpriteBatch& batch)
        {
            batch.Image(Render::UiImage{.slot = Render::TextureSlot{},
                                        .x = static_cast<int>(PlaceX),
                                        .y = static_cast<int>(PlaceY),
                                        .width = static_cast<int>(PlaceWidth),
                                        .height = static_cast<int>(PlaceHeight),
                                        .textureWidth = 64.0f,
                                        .textureHeight = 128.0f,
                                        .scaleX = scaleX,
                                        .scaleY = scaleY,
                                        .frameTop = 48});
        },
    };
}

INSTANTIATE_TEST_SUITE_P(
    Shapes, Season1ImageTest,
    ::testing::Values(
        ImageCase{.name = "Rect",
                  .screen = FullHd,
                  .attributes = R"(rect="16 32 64 48")",
                  .ported =
                      [](Render::SpriteBatch& batch)
                  {
                      batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight, 16.0f / StoneSide,
                                                    32.0f / StoneSide, 64.0f / StoneSide, 48.0f / StoneSide));
                  }},
        ImageCase{
            .name = "Uv",
            .screen = FullHd,
            .attributes = R"(uv="0.1 0.2 0.3 0.4")",
            .ported = [](Render::SpriteBatch& batch)
            { batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight, 0.1f, 0.2f, 0.3f, 0.4f)); }},
        ImageCase{.name = "Mirrored",
                  .screen = FullHd,
                  .attributes = R"(rect="80 32 -64 48")",
                  .ported =
                      [](Render::SpriteBatch& batch)
                  {
                      batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight, 80.0f / StoneSide,
                                                    32.0f / StoneSide, -64.0f / StoneSide, 48.0f / StoneSide));
                  }},
        ImageCase{.name = "Pixels",
                  .screen = FullHd,
                  .attributes = R"(shape="pixels")",
                  .ported =
                      [](Render::SpriteBatch& batch) {
                          batch.Quad(Render::OriginalQuad{
                              .x = PlaceX, .y = PlaceY, .width = PlaceWidth, .height = PlaceHeight});
                      }},
        ImageCase{.name = "Rotated30",
                  .screen = FullHd,
                  .attributes = R"(shape="rotated 30")",
                  .ported = [](Render::SpriteBatch& batch)
                  { batch.RotatedQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight, 30.0f); }},
        UiImageOn("UiImageAt1024x768", Xga), UiImageOn("UiImageAt1920x1080", FullHd)),
    [](const ::testing::TestParamInfo<ImageCase>& instance) { return instance.param.name; });

TEST_F(Season1ElementsTest, MuImageDrawsOnTheCanvasItNames)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{}" canvas="left" style="{}"/>)", Stone, Place)));

    Render::SpriteBatch batch = BatchOn(Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Left));
    batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, ATintIsThePremultipliedVertexColor)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{}" tint="1 0.5 0.25 0.5" style="{}"/>)", Stone, Place)));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    // Each channel times the alpha, 0.5: 127.5, 63.75 and 31.875 of 255, rounded.
    const std::uint32_t tint = PackedRgba(128, 64, 32, 128);
    for (const Render::GuiVertex& vertex : m_list.Vertices(m_list.Commands().front().mesh))
    {
        EXPECT_EQ(vertex.premultipliedRgba, tint);
    }
}

TEST_F(Season1ElementsTest, MuTextPlacesTheTextLikeTextPieces)
{
    // Fifty normal letters are two 256-column boxes; the bold text, one.
    const std::string longText(50, 'a');
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-text text="{}" style="left: 100dp; top: 50dp;"/>)"
                                         R"(<mu-text text="Bold" font="bold" style="left: 120dp; top: 80dp;"/>)",
                                         longText)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    const LayoutFont font(Render::ScreenLayout::For(FullHd));
    QuadOf(batch, font.Measure(FontKind::Normal, longText), 100, 50);
    QuadOf(batch, font.Measure(FontKind::Bold, "Bold"), 120, 80);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 3u);
    for (const Render::GuiDrawCommand& command : m_list.Commands())
    {
        EXPECT_TRUE(IsGuiTextSlot(command.texture));
    }
}

TEST_F(Season1ElementsTest, MuTextDrawsWithTheNewScreensFonts)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/>)"));

    m_host->Resize(FullHd);
    DrawAgain(FullHd);

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, "Hello"), 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, MuRectIsTheUntexturedQuad)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect color="1 0.5 0 0.5" style="{}"/>)", Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.ColorQuad(PlaceX, PlaceY, PlaceWidth, PlaceHeight);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_FALSE(m_list.Commands().front().texture.has_value());
    // 127.5 and 63.75 of 255, rounded.
    EXPECT_EQ(m_list.Vertices(m_list.Commands().front().mesh).front().premultipliedRgba, PackedRgba(128, 64, 0, 128));
}

TEST_F(Season1ElementsTest, AnUnsupportedModeIsLoggedOnceAndDrawnAsAlpha)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect mode="additive" style="{}"/>)", Place)));
    DrawAgain(FullHd);

    EXPECT_EQ(LinesWith(R"(mu-rect mode="additive")"), 1u);
    EXPECT_EQ(m_list.Commands().size(), 1u);
}
TEST_F(Season1ElementsTest, MuTextIsDrawnInWindows1252)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-text text="{}" style="left: 100dp; top: 50dp;"/>)", GraficosUtf8)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    const Render::Text::TextExtent extent =
        LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, GraficosWindows1252);
    ASSERT_EQ(extent.width, 8 * NormalLetter);
    QuadOf(batch, extent, 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, AMuTextThatIsNotUtf8IsLoggedAndNotDrawn)
{
    ASSERT_TRUE(
        Draw(FullHd, std::format(R"(<mu-text text="{}" style="left: 100dp; top: 50dp;"/>)", GraficosWindows1252)));
    DrawAgain(FullHd);

    EXPECT_EQ(LinesWith("mu-text text is not UTF-8"), 1u);
    EXPECT_TRUE(m_list.Commands().empty());
}

TEST_F(Season1ElementsTest, ALetterWindows1252DoesNotHaveIsLoggedAndDrawnAsAQuestionMark)
{
    // U+2192, the arrow to the right: XP's code page has neither its byte nor a best fit.
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="a &#x2192; b" style="left: 100dp; top: 50dp;"/>)"));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, "a ? b"), 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    EXPECT_EQ(LinesWith("Windows-1252"), 1u);
}

// A screen the Hud lays out on, by its name.
struct ScreenCase
{
    std::string_view name;
    Core::PixelSize screen;
};

void PrintTo(const ScreenCase& screen, std::ostream* out)
{
    *out << screen.name;
}

class Season1CenteredTextTest : public Season1ElementsTest, public ::testing::WithParamInterface<ScreenCase>
{
};

TEST_P(Season1CenteredTextTest, AlignCenterIsCenteredAt)
{
    const Core::PixelSize screen = GetParam().screen;
    ASSERT_TRUE(Draw(screen,
                     std::format(R"(<mu-text text="{}" align="center" style="left: 100dp; top: 50dp;"/>)", Label),
                     Render::Canvas::Hud));

    Render::SpriteBatch batch = BatchOn(HudOf(screen));
    const Render::Text::TextExtent extent =
        LayoutFont(Render::ScreenLayout::For(screen)).Measure(FontKind::Normal, Label);
    QuadOf(batch, extent, Render::Text::CenteredAt(100, extent, batch.Screen()), 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_P(Season1CenteredTextTest, ABoxIsCenterInBox)
{
    const Core::PixelSize screen = GetParam().screen;
    ASSERT_TRUE(Draw(screen,
                     std::format(R"(<mu-text text="{}" box="{}" style="left: 100dp; top: 50dp;"/>)", Label, LabelBox),
                     Render::Canvas::Hud));

    Render::SpriteBatch batch = BatchOn(HudOf(screen));
    const Render::Text::TextExtent extent =
        LayoutFont(Render::ScreenLayout::For(screen)).Measure(FontKind::Normal, Label);
    const auto boxPixels = static_cast<int>(Render::PixelsFromReferenceX(LabelBox, batch.Screen()));
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(boxPixels, extent.width);
    // The quad is the box, and the text starts textColumn columns into it.
    QuadOf(batch, {.width = placed.width, .height = extent.height}, 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    EXPECT_EQ(m_inkColumns, std::vector<int>{placed.textColumn});
}

INSTANTIATE_TEST_SUITE_P(Screens, Season1CenteredTextTest,
                         ::testing::Values(ScreenCase{"FullHd", FullHd}, ScreenCase{"Xga", Xga}),
                         [](const ::testing::TestParamInfo<ScreenCase>& screen)
                         { return std::string(screen.param.name); });

TEST_F(Season1ElementsTest, OnAGrownCanvasATextCentersAsThePortedWindowsDo)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(FullHd);
    const Render::CanvasTransform grown = layout.Grown(Render::Canvas::Hud);
    ASSERT_NE(grown.magnification, 1.0f);
    ASSERT_TRUE(
        Draw(FullHd,
             std::format(R"(<mu-text text="{0}" align="center" canvas="hud grown" style="left: 100dp; top: 50dp;"/>)"
                         R"(<mu-text text="{0}" box="{1}" canvas="hud grown" style="left: 100dp; top: 80dp;"/>)",
                         Label, LabelBox),
             Render::Canvas::Hud));

    // Ui::WindowDrawing's DrawCenteredText and DrawInBox: they measure through the drawer, which shrinks the measure.
    Render::SpriteBatch batch = BatchOn(grown);
    const LayoutFont font(layout);
    Tests::FakeTextureStore store;
    Render::Text::TextCache cache(font, store);
    Render::Frame::TextCacheDrawer drawer(cache, batch, m_log);
    const Render::Text::TextStyle style{};
    drawer.Draw(Render::Text::CenteredAt(100, drawer.Measure(FontKind::Normal, Label), batch.Screen()), 50, Label,
                style);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(
        drawer, FontKind::Normal, Label, static_cast<int>(Render::PixelsFromReferenceX(LabelBox, batch.Screen())));
    drawer.DrawColumns(100, 80, Label, style, -placed.textColumn, placed.width);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, AMuImageWhoseArtDoesNotLoadDrawsNothing)
{
    // A file the Data folder does not have, and a source outside it.
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="Data/Interface/missing.jpg" style="{0}"/>)"
                                         R"(<mu-img src="missing.png" tint="1 0 0 1" style="{0}"/>)",
                                         Place)));

    EXPECT_TRUE(m_list.Commands().empty());
}

TEST_F(Season1ElementsTest, AUiImageWithoutArtIsItsColor)
{
    ASSERT_TRUE(Draw(
        FullHd, std::format(R"(<mu-img shape="ui-image 1 1 64 128 0 0 -1 0 -1" tint="1 0 0 1" style="{}"/>)", Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Image(Render::UiImage{.x = static_cast<int>(PlaceX),
                                .y = static_cast<int>(PlaceY),
                                .width = static_cast<int>(PlaceWidth),
                                .height = static_cast<int>(PlaceHeight),
                                .textureWidth = 64.0f,
                                .textureHeight = 128.0f,
                                .color = {.red = 1.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f}});
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_FALSE(m_list.Commands().front().texture.has_value());
}
} // namespace
} // namespace Client::Gui
