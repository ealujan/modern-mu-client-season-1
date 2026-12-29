#include "Gui/GuiHost.h"
#include "Gui/GuiTextures.h"

#include "Assets/SceneTextures.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Input/InputState.h"
#include "Math/X87.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/DigitQuads.h"
#include "Render/Frame/SceneText.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/HelpBox.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/TooltipFrame.h"
#include "Render/UiImage.h"
#include "support/PortedButtonLabel.h"
#include "support/CodedLetters.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GameSlotImage.h"
#include "support/GoldenDir.h"
#include "support/GuiColors.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"
#include "support/UiInput.h"
#include "Ui/Button.h"
#include "Ui/Widget.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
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
// Its fit is 3: the windows' ceiling, 2.25 at 100 %, reaches it at 150 %.
constexpr Core::PixelSize Qhd{2560, 1440};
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
// The bar's art: FontTest's digits, the skills' 8-column atlas (a 256 × 256 buffer) and the life orb (53 × 48 in a 64 ×
// 64 buffer).
constexpr std::string_view DigitsArt = "Data/Interface/FontTest.tga";
constexpr std::string_view SkillArt = "Data/Interface/Skill.jpg";
constexpr std::string_view OrbArt = "Data/Interface/Menu_Red.jpg";

// Normal letters 6 columns wide, bold ones 7, and the cell as tall as the layout's font: a placement shows the font
// and the screen it was measured with. No ink: the tests look at the quads, and at the column each box's text starts
// at (TextOutA's −firstColumn) if given where to write it.
class LayoutFont final : public Render::Text::IGlyphRasterizer
{
public:
    // With `fill`, every column of a text is ink: the box's pixels then show the text's color.
    explicit LayoutFont(const Render::ScreenLayout& layout, std::vector<int>* inkColumns = nullptr, bool fill = false)
        : m_layout(layout), m_inkColumns(inkColumns), m_fill(fill)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind font, std::string_view text) const override
    {
        const int letter = Render::Text::IsBold(font) ? BoldLetter : NormalLetter;
        return {static_cast<int>(text.size()) * letter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(FontKind font, std::string_view text, int firstColumn, Render::Text::InkMask ink) const override
    {
        if (m_inkColumns != nullptr)
        {
            m_inkColumns->push_back(-firstColumn);
        }
        if (!m_fill)
        {
            return;
        }
        const std::size_t rows = ink.size() / Render::Text::TextBoxWidth;
        // The text starts at column -firstColumn of the box.
        const int first = std::max(-firstColumn, 0);
        const int end = std::min(-firstColumn + Measure(font, text).width, Render::Text::TextBoxWidth);
        for (std::size_t row = 0; row < rows; ++row)
        {
            for (int column = first; column < end; ++column)
                ink[row * Render::Text::TextBoxWidth + static_cast<std::size_t>(column)] = 0xff;
        }
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<int>* m_inkColumns;
    bool m_fill;
};

Render::Frame::RasterizerFactory LayoutFonts(std::vector<int>* inkColumns, bool fill = false)
{
    return [inkColumns, fill](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<LayoutFont>(layout, inkColumns, fill)); };
}

// The fonts at an em a skin asks for: letters half the em wide, a cell 5/4 of it, and the ink of each letter its first
// column, the cell's whole height. Writes down each em it is opened at, and how many texts it rasterized.
class EmFont final : public Render::Text::IGlyphRasterizer
{
public:
    EmFont(int pixelsPerEm, int& rasterized) : m_pixelsPerEm(pixelsPerEm), m_rasterized(rasterized) {}

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * LetterWidth(), m_pixelsPerEm * 5 / 4};
    }

    void DrawInk(FontKind /*font*/, std::string_view text, int firstColumn, Render::Text::InkMask ink) const override
    {
        ++m_rasterized;
        const std::size_t rows = ink.size() / Render::Text::TextBoxWidth;
        for (std::size_t letter = 0; letter < text.size(); ++letter)
        {
            const int column = static_cast<int>(letter) * LetterWidth() - firstColumn;
            if (column < 0 || column >= Render::Text::TextBoxWidth)
                continue;
            for (std::size_t row = 0; row < rows; ++row)
                ink[row * Render::Text::TextBoxWidth + static_cast<std::size_t>(column)] = 0xff;
        }
    }

private:
    [[nodiscard]] int LetterWidth() const
    {
        return m_pixelsPerEm / 2;
    }

    int m_pixelsPerEm;
    int& m_rasterized;
};

Render::Text::SizedRasterizerFactory EmFonts(std::vector<int>& ems, int& rasterized)
{
    return [&ems, &rasterized](
               int pixelsPerEm) -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        ems.push_back(pixelsPerEm);
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<EmFont>(pixelsPerEm, rasterized));
    };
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

// The batch's triangles as a ported blend's mesh holds them (Render::UsesSpriteSpace): its own y up, negated.
std::vector<DrawnVertex> YUpNegated(const Render::SpriteBatch& batch)
{
    std::vector<DrawnVertex> drawn;
    for (const Render::SpriteVertex& vertex : batch.Vertices())
    {
        drawn.push_back({{vertex.x, -vertex.y}, {vertex.u, vertex.v}});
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

// A drawn vertex as its bits: a NaN of the original's arithmetic equals the same NaN.
struct ExactVertex
{
    std::array<std::uint32_t, 4> bits{};

    friend bool operator==(const ExactVertex&, const ExactVertex&) = default;
};

void PrintTo(const ExactVertex& vertex, std::ostream* out)
{
    const auto [x, y, u, v] = vertex.bits;
    *out << std::format("({:.9g}, {:.9g}) uv ({:.9g}, {:.9g})", std::bit_cast<float>(x), std::bit_cast<float>(y),
                        std::bit_cast<float>(u), std::bit_cast<float>(v));
}

std::vector<ExactVertex> Exactly(const std::vector<DrawnVertex>& drawn)
{
    std::vector<ExactVertex> exact;
    for (const DrawnVertex& vertex : drawn)
    {
        exact.push_back({{Math::Bits(vertex.position.x), Math::Bits(vertex.position.y), Math::Bits(vertex.uv.x),
                          Math::Bits(vertex.uv.y)}});
    }
    return exact;
}

// The GUI blend that draws a ported command: its blend, and for Alpha whether its alpha test is on.
Render::GuiBlend GuiBlendOf(const Render::DrawCommand& command)
{
    switch (command.blend)
    {
    case Render::BlendMode::Alpha:
        return command.alphaTest ? Render::GuiBlend::Alpha : Render::GuiBlend::AlphaNoTest;
    case Render::BlendMode::Additive:
        return Render::GuiBlend::Additive;
    case Render::BlendMode::Opaque:
        return Render::GuiBlend::Opaque;
    }
    return Render::GuiBlend::Premultiplied;
}

std::vector<Render::GuiBlend> BlendsOf(const Render::GuiDrawList& list)
{
    std::vector<Render::GuiBlend> blends;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        blends.push_back(command.blend);
    }
    return blends;
}

std::vector<Render::GuiBlend> BlendsOf(const Render::SpriteBatch& batch)
{
    std::vector<Render::GuiBlend> blends;
    for (const Render::DrawCommand& command : batch.Commands())
    {
        blends.push_back(GuiBlendOf(command));
    }
    return blends;
}

// Each command's vertex colors in index order.
std::vector<glm::vec4> ColorsOf(const Render::GuiDrawList& list)
{
    std::vector<glm::vec4> colors;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        for (const std::uint32_t index : list.Indices(command.mesh))
        {
            colors.push_back(vertices[index].color);
        }
    }
    return colors;
}

// The batch's colors as a ported blend takes them: straight, as its own floats.
std::vector<glm::vec4> StraightColorsOf(const Render::SpriteBatch& batch)
{
    std::vector<glm::vec4> colors;
    for (const Render::SpriteVertex& vertex : batch.Vertices())
    {
        const Render::Color& color = vertex.color;
        colors.emplace_back(color.red, color.green, color.blue, color.alpha);
    }
    return colors;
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
        if (!CreateHost(screen, m_skins))
        {
            return false;
        }
        return Shown(screen, m_host->OpenDocument(DocumentName));
    }

    // `body` alone in a season1 document in area pixels (GuiUnits::AreaPixels), on the grown Scene canvas, drawn once.
    [[nodiscard]] bool DrawInPixels(Core::PixelSize screen, std::string_view body)
    {
        m_canvas = Render::Canvas::Scene;
        m_grown = true;
        const std::filesystem::path folder = m_folder.Path() / "skins" / "season1";
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "prueba.rml", std::ios::binary)
            << "<rml><head><style>body { width: 1024dp; height: 768dp; } "
               "mu-img, mu-text, mu-button { position: absolute; display: block; }"
               "</style></head><body data-model=\"prueba\">"
            << body << "</body></rml>";
        if (!CreateHost(screen, m_skins))
        {
            return false;
        }
        return Shown(screen, m_host->Open("prueba", m_model, GuiUnits::AreaPixels));
    }

    // A document of the tests' data (gui/data/skins/season1) in area pixels on the grown Scene canvas, on `model`,
    // drawn once.
    [[nodiscard]] bool DrawFixed(Core::PixelSize screen, std::string_view name, GuiModel& model)
    {
        m_canvas = Render::Canvas::Scene;
        m_grown = true;
        if (!CreateHost(screen, m_dataSkins))
        {
            return false;
        }
        return Shown(screen, m_host->Open(name, model, GuiUnits::AreaPixels));
    }

    void DrawAgain(Core::PixelSize screen)
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, CanvasOn(screen), m_list);
    }

    [[nodiscard]] Render::CanvasTransform CanvasOn(Core::PixelSize screen) const
    {
        const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
        return m_grown ? layout.Grown(m_canvas) : layout.Transform(m_canvas);
    }

    [[nodiscard]] bool CreateHost(Core::PixelSize screen, const ISkinFiles& skins)
    {
        // RmlUi has one state per process: the host of an earlier draw goes first.
        m_host.reset();
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = skins,
                                                .fonts = LayoutFonts(&m_inkColumns, m_fillInk),
                                                .letters = m_withLetters ? EmFonts(m_ems, m_rasterized)
                                                                         : Render::Text::SizedRasterizerFactory{}},
                                    screen);
        if (!host.HasValue())
        {
            ADD_FAILURE() << host.Error();
            return false;
        }
        m_host = std::move(host).Value();
        return true;
    }

    // The opened window drawn once.
    [[nodiscard]] bool Shown(Core::PixelSize screen, const Core::Expected<WindowId, std::string>& window)
    {
        if (!window.HasValue())
        {
            ADD_FAILURE() << window.Error();
            return false;
        }
        m_window = window.Value();
        DrawAgain(screen);
        return true;
    }

    void WriteDocument(std::string_view body) const
    {
        // Binary: in text mode Windows writes a carriage return before the line ends of a labels attribute.
        std::ofstream file(m_folder.Path() / DocumentName, std::ios::binary);
        file << "<rml><head><style>body { width: 640dp; height: 480dp; } "
                "mu-img, mu-text, mu-rect, mu-number, mu-help, mu-frame, mu-glyphs, mu-dots { position: absolute; "
                "display: block; }"
                "</style></head><body>"
             << body << "</body></rml>";
    }

    [[nodiscard]] std::size_t LinesWith(std::string_view text) const
    {
        return static_cast<std::size_t>(std::ranges::count_if(m_sink.lines, [text](const std::string& line)
                                                              { return line.find(text) != std::string::npos; }));
    }

    Tests::TemporaryFolder m_folder{"season1-elements"};
    FolderSkinFiles m_skins{m_folder.Path()};
    FolderSkinFiles m_dataSkins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    // Where each text the host's fonts rasterized starts in its box; before the host, which writes it.
    std::vector<int> m_inkColumns;
    // Whether the host has fonts at a skin's size, each em they were opened at, and the texts they rasterized.
    bool m_withLetters = true;
    // Whether the fonts ink every column of a text (LayoutFont's `fill`).
    bool m_fillInk = false;
    std::vector<int> m_ems;
    int m_rasterized = 0;
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList m_list;
    // The model of DrawInPixels' document, and the documents' own before the host, which they outlive.
    GuiModel m_model{"prueba"};
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
    Render::Canvas m_canvas = Render::Canvas::Center;
    bool m_grown = false;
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

// A skin's animation grows a rotated picture with `mu-grow`, which is no change of its box: no layout each frame.
TEST_F(Season1ElementsTest, ARotatedImageGrowsAboutItsCenter)
{
    ASSERT_TRUE(
        Draw(FullHd, std::format(R"(<mu-img src="{}" shape="rotated 30" style="{} mu-grow: 2.5;"/>)", Stone, Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.RotatedQuad({}, PlaceX, PlaceY, PlaceWidth * 2.5f, PlaceHeight * 2.5f, 30.0f);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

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
        EXPECT_EQ(Tests::PackedBytesOf(vertex.color), tint);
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

// The boxes a text cache keeps are what the windows drew: when the last window closes they go, so that a window opened
// later (the game's, after the login's) is given the slots a new host gives, and what it draws does not depend on what
// the login drew (the behavior golden's `draw` of the world's frames).
TEST_F(Season1ElementsTest, TheTextsOfTheLastWindowToCloseAreForgotten)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/>)"));
    ASSERT_FALSE(m_list.Commands().empty());
    const std::optional<Render::TextureSlot> first = m_list.Commands().front().texture;
    ASSERT_TRUE(IsGuiTextSlot(first));

    m_host->Close(m_window);
    WriteDocument(R"(<mu-text text="World" style="left: 100dp; top: 50dp;"/>)");
    ASSERT_TRUE(Shown(Xga, m_host->OpenDocument(DocumentName)));

    ASSERT_FALSE(m_list.Commands().empty());
    EXPECT_EQ(m_list.Commands().front().texture, first);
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

// Another interface size at the same screen is another layout, whose fonts the texts take as at a new size.
TEST_F(Season1ElementsTest, MuTextDrawsWithTheNewInterfaceSizesFonts)
{
    ASSERT_TRUE(Draw(Qhd, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/>)"));
    const Tests::ScopedInterfaceScale larger(150);

    m_host->Resize(Qhd);
    DrawAgain(Qhd);

    Render::SpriteBatch batch = BatchOn(CenterOf(Qhd));
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(Qhd)).Measure(FontKind::Normal, "Hello"), 100, 50);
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
    EXPECT_EQ(Tests::PackedBytesOf(m_list.Vertices(m_list.Commands().front().mesh).front().color),
              PackedRgba(128, 64, 0, 128));
}

// One element with every point draws what as many <mu-rect> would, in one command; a point of a colour that is not
// there is left out.
TEST_F(Season1ElementsTest, TheDotsAreTheQuadsOfAsManyRects)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-dots mode="alpha" size="3 3" colors="1 0 0 1 0 1 0 0.5" )"
                                         R"(points="0 0 0 1 7 2 1 0.5 1 1 2 1" style="{}"/>)",
                                         Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.SetBlend(Render::BlendMode::Alpha);
    batch.SetColor({1.0f, 0.0f, 0.0f, 1.0f});
    batch.ColorQuad(PlaceX, PlaceY, 3.0f, 3.0f);
    batch.SetColor({0.0f, 1.0f, 0.0f, 0.25f});
    batch.ColorQuad(PlaceX + 7.0f, PlaceY + 2.0f, 3.0f, 3.0f);
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
    EXPECT_EQ(StraightColorsOf(batch), ColorsOf(m_list));
    EXPECT_EQ(m_list.Commands().size(), 1u);
}

// With `src`, each point is that art in its colour, still in one command: a skin's dots need not be squares.
TEST_F(Season1ElementsTest, TheDotsWithArtAreAsManyImages)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-dots src="{}" mode="alpha" size="5 4" colors="1 0 0 1 0 1 0 0.5" )"
                                         R"(points="0 0 0 1 7 2 1 0.5" style="{}"/>)",
                                         Stone, Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.SetBlend(Render::BlendMode::Alpha);
    batch.SetColor({1.0f, 0.0f, 0.0f, 1.0f});
    batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, 5.0f, 4.0f));
    batch.SetColor({0.0f, 1.0f, 0.0f, 0.25f});
    batch.Quad(Render::ScaledQuad({}, PlaceX + 7.0f, PlaceY + 2.0f, 5.0f, 4.0f));
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
    EXPECT_EQ(StraightColorsOf(batch), ColorsOf(m_list));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_TRUE(m_list.Commands().front().texture.has_value());
}

// As a mu-img's: art that did not load is not drawn as plain rectangles.
TEST_F(Season1ElementsTest, TheDotsOfArtThatDidNotLoadAreNotDrawn)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-dots src="no-esta.png" size="5 4" colors="1 0 0 1" )"
                                         R"(points="0 0 0 1" style="{}"/>)",
                                         Place)));

    EXPECT_TRUE(m_list.Commands().empty());
}

TEST_F(Season1ElementsTest, AnUnknownModeIsLoggedOnceAndDrawnPremultiplied)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect mode="multiply" style="{}"/>)", Place)));
    DrawAgain(FullHd);

    EXPECT_EQ(LinesWith(R"(mu-rect mode="multiply")"), 1u);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_EQ(m_list.Commands().front().blend, Render::GuiBlend::Premultiplied);
}

// A mode is the ported batch's blend and alpha test, with glColor4f's color as it is and the art as its file has it,
// sampled as the game's Interface table samples it.
TEST_F(Season1ElementsTest, AModeDrawsItsBlend)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{0}" mode="alpha" tint="1 0.5 0.25 0.5" style="{1}"/>)"
                                         R"(<mu-rect mode="opaque" color="1 0.5 0 0.5" style="{1}"/>)",
                                         Stone, Place)));

    ASSERT_EQ(m_list.Commands().size(), 2u);
    const Render::GuiDrawCommand& image = m_list.Commands()[0];
    EXPECT_EQ(image.blend, Render::GuiBlend::Alpha);
    // 0.5, 0.25 and 0.5 of 255, rounded.
    for (const Render::GuiVertex& vertex : m_list.Vertices(image.mesh))
    {
        EXPECT_EQ(Tests::PackedBytesOf(vertex.color), PackedRgba(255, 128, 64, 128));
    }
    ASSERT_TRUE(image.texture.has_value());
    const auto art = m_store.Find(*image.texture);
    ASSERT_TRUE(art.has_value());
    EXPECT_EQ(art->sampling.filter, Data::Textures::Filter::Nearest);
    EXPECT_EQ(art->sampling.wrap, Data::Textures::Wrap::Clamp);
    EXPECT_EQ(m_list.Commands()[1].blend, Render::GuiBlend::Opaque);
}

// "alpha-notest" is the alpha blend without its alpha test, on an image as on a rect.
TEST_F(Season1ElementsTest, AlphaNoTestDrawsTheAlphaBlendWithoutItsTest)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{0}" mode="alpha-notest" style="{1}"/>)"
                                         R"(<mu-rect mode="alpha-notest" color="1 0.5 0 0.5" style="{1}"/>)",
                                         Stone, Place)));

    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(m_list.Commands()[0].blend, Render::GuiBlend::AlphaNoTest);
    EXPECT_EQ(m_list.Commands()[1].blend, Render::GuiBlend::AlphaNoTest);
}

// 0x621aa0 turns the alpha test off, so the ported colored rects draw as "alpha-notest": a mu-rect in "alpha" does too,
// while a mu-img in "alpha" keeps its test.
TEST_F(Season1ElementsTest, MuRectInAlphaModeDrawsWithoutTheAlphaTestAsThePortedRectsDo)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect mode="alpha" color="1 0.5 0 0.5" style="{0}"/>)"
                                         R"(<mu-img src="{1}" mode="alpha" style="{0}"/>)",
                                         Place, Stone)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.SetBlend(Render::BlendMode::Alpha);
    batch.SetColor(Render::Color{.red = 1.0f, .green = 0.5f, .blue = 0.0f, .alpha = 0.5f});
    batch.ColorQuad(PlaceX, PlaceY, PlaceWidth, PlaceHeight);
    ASSERT_EQ(batch.Commands().size(), 1u);
    EXPECT_FALSE(batch.Commands().front().alphaTest);
    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(m_list.Commands()[0].blend, Render::GuiBlend::AlphaNoTest);
    EXPECT_EQ(m_list.Commands()[1].blend, Render::GuiBlend::Alpha);
}

// The window list's blink: the kind gives the colour (RCSS) and the model a number, which multiplies the colour's
// alpha. A float that no byte over 255 gives back is read exactly.
TEST_F(Season1ElementsTest, MuRectAlphaMultipliesTheColorsAlphaExactly)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect mode="alpha" color="1 0.5 0 0.5" alpha="0.1" style="{0}"/>)"
                                         R"(<mu-rect mode="alpha" color="1 0.5 0 1" style="{0}"/>)",
                                         Place)));

    const std::vector<glm::vec4> colors = ColorsOf(m_list);
    ASSERT_EQ(colors.size(), 12u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(colors.front().a), std::bit_cast<std::uint32_t>(0.5f * 0.1f));
    EXPECT_EQ(std::bit_cast<std::uint32_t>(colors.back().a), std::bit_cast<std::uint32_t>(1.0f));
    EXPECT_EQ(std::bit_cast<std::uint32_t>(colors.front().g), std::bit_cast<std::uint32_t>(0.5f));
}

// "straight:" is the name GuiTextures gives the art a mode asks for, not one for a document to write: the element says
// so and draws nothing, as art that did not load does, in any case of the letters.
TEST_F(Season1ElementsTest, ASrcWithTheStraightPrefixIsRefused)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="straight:{0}" style="{1}"/>)"
                                         R"(<mu-img src="STRAIGHT:{0}" mode="alpha" style="{1}"/>)"
                                         R"(<mu-number value="12" size="9 10" src="straight:{2}" style="{1}"/>)",
                                         Stone, Place, DigitsArt)));
    DrawAgain(FullHd);

    EXPECT_EQ(m_store.loadCalls, 0);
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith(R"(mu-number src="straight:)"), 1u);
    EXPECT_EQ(LinesWith(R"(mu-img src="straight:)"), 1u);
    EXPECT_EQ(LinesWith(R"(mu-img src="STRAIGHT:)"), 1u);
}

// Without a mode, or with "premultiplied", the elements draw as before the blends: premultiplied, with the same quads
// and colors.
TEST_F(Season1ElementsTest, NoModeDrawsAsToday)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{0}" tint="1 0.5 0.25 0.5" style="{1}"/>)"
                                         R"(<mu-rect mode="premultiplied" color="1 0.5 0 0.5" style="{1}"/>)"
                                         R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/>)",
                                         Stone, Place)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(Render::ScaledQuad({}, PlaceX, PlaceY, PlaceWidth, PlaceHeight));
    batch.ColorQuad(PlaceX, PlaceY, PlaceWidth, PlaceHeight);
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, "Hello"), 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 3u);
    for (const Render::GuiDrawCommand& command : m_list.Commands())
    {
        EXPECT_EQ(command.blend, Render::GuiBlend::Premultiplied);
    }
    EXPECT_EQ(Tests::PackedBytesOf(m_list.Vertices(m_list.Commands()[0].mesh).front().color),
              PackedRgba(128, 64, 32, 128));
    EXPECT_EQ(Tests::PackedBytesOf(m_list.Vertices(m_list.Commands()[1].mesh).front().color),
              PackedRgba(128, 64, 0, 128));
    const auto art = m_store.Find(*m_list.Commands()[0].texture);
    ASSERT_TRUE(art.has_value());
    EXPECT_EQ(art->sampling.wrap, Data::Textures::Wrap::Repeat);
    EXPECT_TRUE(IsGuiTextSlot(m_list.Commands()[2].texture));
}

// RmlUi draws an element's geometry while it renders the element, so the blend one sets covers its own commands only.
TEST_F(Season1ElementsTest, AnElementAfterOneWithAModeDrawsPremultiplied)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-rect mode="additive" style="{0}"/><mu-rect style="{0}"/>)", Place)));

    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(m_list.Commands()[0].blend, Render::GuiBlend::Additive);
    EXPECT_EQ(m_list.Commands()[1].blend, Render::GuiBlend::Premultiplied);
}

// mu-text in the game's letters with a straight blend: its boxes are in the straight text slots, apart from the
// premultiplied ones the same text has without a mode.
TEST_F(Season1ElementsTest, ATextWithAModeIsInTheStraightTextSlots)
{
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="Hello" mode="alpha" style="left: 100dp; top: 50dp;"/>)"
                             R"(<mu-text text="Hello" style="left: 100dp; top: 80dp;"/>)"));

    ASSERT_EQ(m_list.Commands().size(), 2u);
    const std::optional<Render::TextureSlot> straight = m_list.Commands()[0].texture;
    ASSERT_TRUE(straight.has_value());
    EXPECT_GE(straight->value, Render::FirstGuiStraightTextTextureSlot.value);
    EXPECT_LT(straight->value, Render::FirstGuiStraightTextTextureSlot.value + Render::GuiStraightTextTextureSlotCount);
    EXPECT_EQ(m_list.Commands()[0].blend, Render::GuiBlend::Alpha);
    EXPECT_TRUE(IsGuiTextSlot(m_list.Commands()[1].texture));
}

// `columns="<first> <width>"`: the text from its pixel column `first` over `width` columns, and it wins over `box` and
// `align`.
TEST_F(Season1ElementsTest, AMuTextWithColumnsDrawsThoseColumnsAndWinsOverBoxAndAlign)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-text text="{}" columns="-5 40" box="{}" align="center")"
                                         R"( style="left: 100dp; top: 50dp;"/>)",
                                         Label, LabelBox)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    const Render::Text::TextExtent extent =
        LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, Label);
    QuadOf(batch, {.width = 40, .height = extent.height}, 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    EXPECT_EQ(m_inkColumns, std::vector<int>{5});
    EXPECT_EQ(LinesWith("columns="), 0u);
}

TEST_F(Season1ElementsTest, AMuTextWithBadColumnsIsWarnedAboutOnceAndDrawsPlain)
{
    ASSERT_TRUE(
        Draw(FullHd, std::format(R"(<mu-text text="{}" columns="7" style="left: 100dp; top: 50dp;"/>)", Label)));
    DrawAgain(FullHd);

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, Label), 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    EXPECT_EQ(LinesWith(R"(mu-text columns="7")"), 1u);
}

TEST_F(Season1ElementsTest, AMuTextWithColumnsThatAreNotWholeIsWarnedAbout)
{
    ASSERT_TRUE(
        Draw(FullHd, std::format(R"(<mu-text text="{}" columns="2.5 40" style="left: 100dp; top: 50dp;"/>)", Label)));

    EXPECT_EQ(LinesWith(R"(mu-text columns="2.5 40")"), 1u);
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

// A texture the game paints: the document names its slot, and the quad is on it with nothing loaded.
TEST_F(Season1ElementsTest, AGameSourceDrawsTheSlotTheGamePainted)
{
    const Render::TextureSlot mark = Render::FirstGuildMarkTextureSlot;
    const Render::TextureSlot swatch{static_cast<std::uint16_t>(Render::FirstGuildSwatchTextureSlot.value +
                                                                Render::GuildSwatchTextureSlotCount - 1)};
    const Render::TextureSlot alliance{static_cast<std::uint16_t>(Render::FirstGuildUnionMarkTextureSlot.value +
                                                                  Render::GuildUnionMarkTextureSlotCount - 1)};

    ASSERT_TRUE(
        Draw(FullHd, std::format(R"(<mu-img src="{}" style="{}"/>)"
                                 R"(<mu-img src="{}" mode="alpha" style="{}"/>)"
                                 R"(<mu-img src="{}" style="{}"/>)",
                                 GameSource(mark), Place, GameSource(swatch), Place, GameSource(alliance), Place)));

    ASSERT_EQ(m_list.Commands().size(), 3u);
    EXPECT_EQ(m_list.Commands()[0].texture, mark);
    EXPECT_EQ(m_list.Commands()[1].texture, swatch);
    EXPECT_EQ(m_list.Commands()[1].blend, Render::GuiBlend::Alpha);
    EXPECT_EQ(m_list.Commands()[2].texture, alliance);
    EXPECT_EQ(m_store.loadCalls, 0);
    EXPECT_EQ(LinesWith("game:"), 0u);
}

// The game's 8 x 8 image at its first mark slot, drawn by a document: the quad is on that slot and nothing but the
// game's own upload reached the store. The skin tools' list (OpenFiles) names the Data folder's art only, so the
// game's is not in it.
TEST_F(Season1ElementsTest, AGameSlotIsTheGamesTexture)
{
    const Render::TextureSlot mark = Render::FirstGuildMarkTextureSlot;
    ASSERT_TRUE(Tests::PaintTheGameSlot(m_store, mark));
    const int uploads = m_store.loadCalls;

    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{}" style="{}"/>)", GameSource(mark), Place)));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_EQ(m_list.Commands()[0].texture, mark);
    EXPECT_EQ(m_store.loadCalls, uploads);
    const std::vector<GuiWindowFiles> files = m_host->OpenFiles();
    ASSERT_EQ(files.size(), 1u);
    EXPECT_TRUE(files[0].art.empty());
}

// The texture RmlUi is told is the 8 x 8 the game painted: a rect of 4 x 8 texels is the left half of it.
TEST_F(Season1ElementsTest, AGameImageIsEightByEightTexels)
{
    const Render::TextureSlot mark = Render::FirstGuildMarkTextureSlot;
    ASSERT_TRUE(Tests::PaintTheGameSlot(m_store, mark));

    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="{}" rect="0 0 4 8" style="{}"/>)", GameSource(mark), Place)));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    float farthestU = 0.0f;
    float farthestV = 0.0f;
    for (const Render::GuiVertex& vertex : m_list.Vertices(m_list.Commands()[0].mesh))
    {
        farthestU = std::max(farthestU, vertex.uv.x);
        farthestV = std::max(farthestV, vertex.uv.y);
    }
    EXPECT_FLOAT_EQ(farthestU, 0.5f);
    EXPECT_FLOAT_EQ(farthestV, 1.0f);
}

TEST_F(Season1ElementsTest, AGameSourceOutsideTheRangeDrawsNothing)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img src="game:21" style="{}"/>)", Place)));

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_GE(LinesWith("game:21"), 1u);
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

// The new UI's windows (GuiUnits::AreaPixels): their documents are in the pixels of their canvas's area.
// The art Data/Interface/login_back.tga is 329 × 245 in a 512 × 256 buffer, b_connect.tga 54 × 120 (four frames of 30)
// in a 64 × 128 one, server_ex01.tga 512 × 12 in a 512 × 16 one.
constexpr std::string_view LoginBack = "Data/Interface/login_back.tga";
constexpr float LoginBackBufferWidth = 512.0f;
constexpr float LoginBackBufferHeight = 256.0f;
constexpr std::string_view LoadBar = "Data/Interface/server_ex01.tga";
constexpr float LoadBarBufferWidth = 512.0f;
constexpr float LoadBarBufferHeight = 16.0f;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;
constexpr int BalloonBox = 118;
constexpr std::string_view WindowPlace = "left: 347dp; top: 348dp; width: 329dp; height: 245dp;";

// What the ported batch holds a texture as: art in slot 0 and text boxes in the text slots; and what the GUI's list
// holds: art in the GUI's image slots.
std::string ListTextureName(std::optional<Render::TextureSlot> slot)
{
    if (!slot.has_value())
        return {};
    const bool art = slot->value >= Render::FirstGuiImageTextureSlot.value &&
                     slot->value < Render::FirstGuiImageTextureSlot.value + Render::GuiImageTextureSlotCount;
    return art ? "art" : "text";
}

std::string BatchTextureName(std::optional<Render::TextureSlot> slot)
{
    if (!slot.has_value())
        return {};
    return slot->value == 0 ? "art" : "text";
}

// The ported batch on `canvas`, in the front end's state: Alpha with its test, white.
Render::SpriteBatch NewUiBatch(const Render::CanvasTransform& canvas)
{
    return BatchOn(canvas);
}

// The pixels of every text box a store was given, in the order it got them (the art is the GUI's image slots).
std::vector<std::vector<std::uint8_t>> TextBoxesOf(const Tests::FakeTextureStore& store)
{
    std::vector<std::vector<std::uint8_t>> boxes;
    for (const std::uint16_t slot : store.loaded)
    {
        const bool art = slot >= Render::FirstGuiImageTextureSlot.value &&
                         slot < Render::FirstGuiImageTextureSlot.value + Render::GuiImageTextureSlotCount;
        if (art)
            continue;
        if (const auto texture = store.Find(Render::TextureSlot{slot}); texture.has_value())
            boxes.push_back(texture->texture.pixels);
    }
    return boxes;
}

class Season1PixelsTest : public Season1ElementsTest, public ::testing::WithParamInterface<Core::PixelSize>
{
protected:
    [[nodiscard]] Render::CanvasTransform Scene() const
    {
        return Render::ScreenLayout::For(GetParam()).Grown(Render::Canvas::Scene);
    }

    // The ported drawer on a batch of the scene canvas, and the texts it drew.
    struct Ported
    {
        explicit Ported(const Render::CanvasTransform& scene, Core::Log& log)
            : batch(BatchOn(scene)), font(Render::ScreenLayout::For(scene.screen), nullptr, true), cache(font, store),
              drawer(cache, batch, log)
        {
        }

        Render::SpriteBatch batch;
        LayoutFont font;
        Tests::FakeTextureStore store;
        Render::Text::TextCache cache;
        Render::Frame::TextCacheDrawer drawer;
    };

    void ExpectDrawnAs(const Render::SpriteBatch& batch)
    {
        Tests::ExpectTheSameVertices(Tests::VerticesOf(m_list, ListTextureName),
                                     Tests::VerticesOf(batch, BatchTextureName));
    }
};

INSTANTIATE_TEST_SUITE_P(Screens, Season1PixelsTest, ::testing::Values(Xga, FullHd),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::to_string(screen.param.width); });

TEST_P(Season1PixelsTest, TheNewUiImageDrawsAsSpriteBatchImage)
{
    ASSERT_TRUE(
        DrawInPixels(GetParam(), std::format(R"(<mu-img src="{}" mode="alpha" style="{}"/>)", LoginBack, WindowPlace)));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    batch.Image(Render::UiImage{.slot = Render::TextureSlot{},
                                .x = 347,
                                .y = 348,
                                .width = 329,
                                .height = 245,
                                .textureWidth = LoginBackBufferWidth,
                                .textureHeight = LoginBackBufferHeight});
    ExpectDrawnAs(batch);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_TRUE(m_list.Commands().front().texture.has_value());
}

// 0x6402d0's bar: its width changed after it was built, so its right u is the width over the buffer's.
TEST_P(Season1PixelsTest, AResizedWidthKeepsItsRightU)
{
    ASSERT_TRUE(DrawInPixels(GetParam(), std::format(R"(<mu-img src="{}" mode="alpha" shape="ui-image resized-width"
                                                      style="left: 100dp; top: 50dp; width: 96dp; height: 12dp;"/>)",
                                                     LoadBar)));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    batch.Image(Render::UiImage{.slot = Render::TextureSlot{},
                                .x = 100,
                                .y = 50,
                                .width = 96,
                                .height = 12,
                                .textureWidth = LoadBarBufferWidth,
                                .textureHeight = LoadBarBufferHeight,
                                .resizedWidth = true});
    ExpectDrawnAs(batch);
}

TEST_P(Season1PixelsTest, TheKeywordsGiveTheScaleTheResizedHeightAndTheUvHeight)
{
    ASSERT_TRUE(DrawInPixels(
        GetParam(),
        std::format(R"(<mu-img src="{}" mode="alpha" shape="ui-image scale 1.25 0.75 resized-height uv-height 200"
                                style="left: 100dp; top: 50dp; width: 160dp; height: 100dp;"/>)",
                    LoginBack)));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    batch.Image(Render::UiImage{.slot = Render::TextureSlot{},
                                .x = 100,
                                .y = 50,
                                .width = 160,
                                .height = 100,
                                .textureWidth = LoginBackBufferWidth,
                                .textureHeight = LoginBackBufferHeight,
                                .scaleX = 1.25f,
                                .scaleY = 0.75f,
                                .resizedHeight = true,
                                .uvHeight = 200});
    ExpectDrawnAs(batch);
}

// The keyword `frame <left> <top>` is the original's frame of a piece: UiImage's frameLeft and frameTop (0x647260).
TEST_P(Season1PixelsTest, TheFrameKeywordGivesTheFrameOfAPiece)
{
    ASSERT_TRUE(DrawInPixels(GetParam(), std::format(R"(<mu-img src="{}" mode="alpha" shape="ui-image frame 3 6"
                                                      style="left: 100dp; top: 50dp; width: 16dp; height: 12dp;"/>)",
                                                     LoginBack)));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    batch.Image(Render::UiImage{.slot = Render::TextureSlot{},
                                .x = 100,
                                .y = 50,
                                .width = 16,
                                .height = 12,
                                .textureWidth = LoginBackBufferWidth,
                                .textureHeight = LoginBackBufferHeight,
                                .frameTop = 6,
                                .frameLeft = 3});
    ExpectDrawnAs(batch);
}

// The horizontal extent of what the list drew, in window pixels.
std::pair<float, float> DrawnSpan(const Render::GuiDrawList& list)
{
    float low = 1.0e9f;
    float high = -1.0e9f;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
        {
            low = std::min(low, vertex.position.x + command.translation.x);
            high = std::max(high, vertex.position.x + command.translation.x);
        }
    }
    return {low, high};
}

// align="label" centers a text on its box as a label does: with box="area" on the area's width, a text of any width
// ends up centered on it, and without the box it keeps its left.
TEST_P(Season1PixelsTest, ALabelAlignedTextCentersOnTheAreaOrKeepsItsLeft)
{
    ASSERT_TRUE(DrawInPixels(GetParam(), R"(<mu-text text="Hello" align="label" box="area" place="design"
                                           style="left: 0dp; top: 50dp;"/>)"));
    const auto [low, high] = DrawnSpan(m_list);
    ASSERT_LT(low, high);
    const Render::CanvasTransform scene = Scene();
    // Window pixels: the area's middle is the middle of the text, to the pixel the design rounds to.
    const float middle =
        static_cast<float>(scene.offsetX) + static_cast<float>(scene.area.width) * scene.magnification / 2.0f;
    EXPECT_NEAR((low + high) / 2.0f, middle, 2.0f * scene.magnification) << low << " " << high << " " << middle;

    ASSERT_TRUE(DrawInPixels(GetParam(), R"(<mu-text text="Hello" align="label" place="design"
                                           style="left: 100dp; top: 50dp;"/>)"));
    const auto [keptLow, keptHigh] = DrawnSpan(m_list);
    // Without the box the text keeps its left: it is not on the area's middle, and 100 design pixels more of left move
    // it exactly 100 design pixels.
    EXPECT_GT(keptHigh, keptLow);
    EXPECT_NE((keptLow + keptHigh) / 2.0f, middle);
    ASSERT_TRUE(DrawInPixels(GetParam(), R"(<mu-text text="Hello" align="label" place="design"
                                           style="left: 200dp; top: 50dp;"/>)"));
    const auto [movedLow, movedHigh] = DrawnSpan(m_list);
    // A design pixel of a text placed in the design is the screen's width over the reference's 640.
    const float designPixel = static_cast<float>(GetParam().width) / 640.0f;
    EXPECT_NEAR(movedLow - keptLow, 100.0f * designPixel, 1.0f) << movedLow << " " << keptLow;
    EXPECT_NEAR(movedHigh - keptHigh, 100.0f * designPixel, 1.0f);
}

TEST_P(Season1PixelsTest, TheScreenShapeDarkensTheWholeScreen)
{
    ASSERT_TRUE(DrawInPixels(GetParam(), R"(<mu-img shape="ui-image screen" canvas="stretch" mode="alpha"
                                           tint="0 0 0 0.5" style="left: 10dp; top: 10dp; width: 5dp; height: 5dp;"/>)"));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    // The darkening of the original's full-screen windows: an image without art over the whole screen.
    const Render::CanvasScope whole(batch, Render::Canvas::Stretch);
    batch.Image(Render::UiImage{.x = 0,
                                .y = 0,
                                .width = GetParam().width,
                                .height = GetParam().height,
                                .color = {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 0.5f}});
    ExpectDrawnAs(batch);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_FALSE(m_list.Commands().front().texture.has_value());
}

// A black box: no art, its tint's colour, at its place and size in pixels.
TEST_P(Season1PixelsTest, AnImageWithoutArtIsItsTintedBox)
{
    ASSERT_TRUE(DrawInPixels(GetParam(), R"(<mu-img mode="alpha" tint="0 0 0 1"
                                           style="left: 20dp; top: 30dp; width: 40dp; height: 50dp;"/>)"));

    Render::SpriteBatch batch = NewUiBatch(Scene());
    batch.Image(Render::UiImage{.x = 20,
                                .y = 30,
                                .width = 40,
                                .height = 50,
                                .color = {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f}});
    ExpectDrawnAs(batch);
}

// A text at a pixel of the area goes to the design as the windows' code does, and comes back where the text's pieces
// put it: at 1024 × 768 pixel 240 is design 149, drawn at 238.
class Season1PixelTextTest : public Season1PixelsTest
{
protected:
    void SetUp() override
    {
        m_text.Bind("enPixeles", &m_inPixels);
        m_text.Bind("enDiseno", &m_inDesign);
        m_text.Bind("enCaja", &m_inBox);
    }

    [[nodiscard]] bool Show()
    {
        return DrawFixed(GetParam(), "textos-pixeles", m_text);
    }

    GuiModel m_text{"textos"};
    std::string m_inPixels;
    std::string m_inDesign;
    std::string m_inBox;
};

INSTANTIATE_TEST_SUITE_P(Screens, Season1PixelTextTest, ::testing::Values(Xga, FullHd),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::to_string(screen.param.width); });

TEST_P(Season1PixelTextTest, AnAreaPixelTextGoesThroughTheDesign)
{
    m_inPixels = "Hello";
    ASSERT_TRUE(Show());

    Ported ported(Scene(), m_log);
    const Core::PixelSize area = ported.batch.Screen();
    ported.drawer.Draw(Render::Text::DesignX(240, area), Render::Text::DesignY(100, area), m_inPixels, {});
    ExpectDrawnAs(ported.batch);
    if (GetParam().width == Xga.width)
    {
        EXPECT_EQ(Render::Text::DesignX(240, area), 149);
    }
}

TEST_P(Season1PixelTextTest, ADesignPlacedTextKeepsItsPlace)
{
    m_inDesign = "Hello";
    ASSERT_TRUE(Show());

    Ported ported(Scene(), m_log);
    ported.drawer.Draw(100, 50, m_inDesign, {});
    ExpectDrawnAs(ported.batch);
}

// The balloons' lines: 118 pixels, the text centred in them and cut on both sides when it is wider.
TEST_P(Season1PixelTextTest, APixelBoxCentresAndCuts)
{
    for (const std::string& text : {std::string("Ana"), std::string("A name much too long for a balloon")})
    {
        SCOPED_TRACE(text);
        m_inBox = text;
        ASSERT_TRUE(Show());

        Ported ported(Scene(), m_log);
        const Core::PixelSize area = ported.batch.Screen();
        const Render::Text::TextStyle style{.font = FontKind::OtherFace12, .colors = {}};
        const Render::Text::CenteredInBox placed =
            Render::Text::CenterInBox(ported.drawer, FontKind::OtherFace12, text, BalloonBox);
        ported.drawer.DrawColumns(Render::Text::DesignX(300, area), Render::Text::DesignY(200, area), text, style,
                                  -placed.textColumn, placed.width);
        ExpectDrawnAs(ported.batch);
    }
}

// A button of the new UI: its image and its label as Ui::Button draws them.
struct ButtonCase
{
    std::string name;
    std::string state;
    std::string label;
    std::function<void(Ui::Button&, Input::InputState&)> setup;
};

constexpr std::string_view LongLabel = "A label much wider than its button";

// boton.rml's colours, in Ui::ButtonColors' order.
Ui::ButtonColors ButtonDocumentColors()
{
    using Render::PackedColor;
    return Ui::ButtonColors{.normal = PackedColor{0xff010203},
                            .pressed = PackedColor{0xff020304},
                            .hover = PackedColor{0xff030405},
                            .checkedNormal = PackedColor{0xff040506},
                            .checkedPressed = PackedColor{0xff050607},
                            .checkedHover = PackedColor{0xff060708},
                            .disabled = PackedColor{0xff070809},
                            .checkedDisabled = PackedColor{0xff08090a}};
}

// The button stepped with the mouse over it, and the left button pressed too if `press`.
void StepOver(Ui::Button& button, Input::InputState& input, bool press)
{
    Tests::MoveMouse(input, 120, 60);
    if (press)
        Tests::PressLeft(input);
    static_cast<void>(button.Step(input, Ui::MouseInPixels(input, Core::PixelSize{640, 480})));
}

std::vector<ButtonCase> ButtonCases()
{
    const auto nothing = [](Ui::Button&, Input::InputState&) {};
    return {
        {"Normal", "normal", "Connect", nothing},
        {"Hover", "encima", "Connect",
         [](Ui::Button& button, Input::InputState& input) { StepOver(button, input, false); }},
        {"Pressed", "presionado", "Connect",
         [](Ui::Button& button, Input::InputState& input) { StepOver(button, input, true); }},
        {"Checked", "marcado", "Connect", [](Ui::Button& button, Input::InputState&) { button.SetChecked(true); }},
        {"Disabled", "desactivado", "Connect",
         [](Ui::Button& button, Input::InputState&) { button.SetEnabled(false); }},
        {"CheckedDisabled", "marcado-desactivado", "Connect",
         [](Ui::Button& button, Input::InputState&)
         {
             button.SetChecked(true);
             button.SetEnabled(false);
         }},
        {"WiderThanItsButton", "normal", std::string(LongLabel), nothing},
        {"NoLabel", "normal", "", nothing},
    };
}

class Season1ButtonTest : public Season1PixelsTest
{
protected:
    void SetUp() override
    {
        m_button.Bind("frame", &m_frame);
        m_button.Bind("state", &m_state);
        m_button.Bind("label", &m_label);
        m_fillInk = true;
    }

    GuiModel m_button{"boton"};
    int m_frame = 0;
    std::string m_state;
    std::string m_label;
};

INSTANTIATE_TEST_SUITE_P(Screens, Season1ButtonTest, ::testing::Values(Xga, FullHd),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::to_string(screen.param.width); });

TEST_P(Season1ButtonTest, AButtonDrawsAsUiButton)
{
    for (const ButtonCase& each : ButtonCases())
    {
        SCOPED_TRACE(each.name);
        Ui::Button button(Render::TextureSlot{}, ButtonWidth, ButtonHeight, 3, 2);
        button.MoveTo(Ui::Point{.x = 100, .y = 50});
        button.SetLabel(each.label, ButtonDocumentColors());
        Input::InputState input;
        each.setup(button, input);
        m_frame = button.Frame();
        m_state = each.state;
        m_label = each.label;
        m_store.loaded.clear();
        ASSERT_TRUE(DrawFixed(GetParam(), "boton", m_button));

        // The same on the ported batch: the image, then the label through the drawer.
        Ported ported(Scene(), m_log);
        const Ui::TextureSizes sizes = [](Render::TextureSlot)
        { return Assets::TextureBufferSize{.width = 64, .height = 128}; };
        ported.batch.Image(button.Image(sizes));
        Client::Tests::DrawPortedButtonLabel(ported.drawer, ported.batch.Screen(), button, each.label);
        ExpectDrawnAs(ported.batch);
        // The label's colour is in its box's pixels.
        EXPECT_EQ(TextBoxesOf(m_store), TextBoxesOf(ported.store));
        EXPECT_EQ(m_list.Commands().size(), ported.batch.Commands().size());
    }
}

// A skin's letters (mu-letter-size): an em of 12 reference units of the letters' scale, which is 2.25 at 1920 × 1080.
constexpr float LetterSize = 12.0f;
constexpr int FullHdEm = 27;
// EmFont's at FullHdEm: 13 columns a letter, 33 rows.
constexpr int FullHdLetter = 13;
constexpr int FullHdCell = 33;
// 12 units at 2560 × 1440 and 150 %, and EmFont's letter and cell there.
constexpr int QhdAt150Em = 36;
constexpr int QhdAt150Letter = 18;
constexpr int QhdAt150Cell = 45;
// An em of 45 at 1920 × 1080, whose cell (56 rows) is taller than the text box's 32; and 20 of its letters, 22 columns
// each, wider than its 256.
constexpr float TallLetterSize = 20.0f;
constexpr std::string_view LongText = "abcdefghijklmnopqrst";
constexpr int TallWidth = 440;
constexpr int TallCell = 56;
// The text at (100, 40) of the reference, on the center canvas at 1920 × 1080: (225, 90) of its area.
constexpr std::string_view SizedPlace = "left: 100dp; top: 40dp;";
constexpr float SizedX = 225.0f;
constexpr float SizedY = 90.0f;

std::string SizedText(std::string_view text, float size, std::string_view attributes = "")
{
    return std::format(R"(<mu-text text="{}" {} style="{} mu-letter-size: {};"/>)", text, attributes, SizedPlace, size);
}

// The quad of a sized text: its own pixels at a place of the area, the texture's whole.
Render::OriginalQuad SizedQuad(float x, float y, int width, int height)
{
    return {.x = x, .y = y, .width = static_cast<float>(width), .height = static_cast<float>(height)};
}

// A screen, an interface size, and the em a letter size of 12 is on them.
struct LetterSizeCase
{
    std::string_view name;
    Core::PixelSize screen;
    int interfacePercent = 100;
    int pixelsPerEm = 0;
};

void PrintTo(const LetterSizeCase& letters, std::ostream* out)
{
    *out << letters.name;
}

class Season1LetterSizeTest : public Season1ElementsTest, public ::testing::WithParamInterface<LetterSizeCase>
{
};

// The letters' scale is the windows' (ScreenLayout::WindowsScale): the fit up to 2.25 times the interface size, so the
// em of 12 units is 20.25 at 75 %, 27 at 100 and 150 %, and 19.2 at 1024 × 768, rounded.
TEST_P(Season1LetterSizeTest, MuLetterSizeIsAnEmOnTheLettersScale)
{
    const Tests::ScopedInterfaceScale scale(GetParam().interfacePercent);
    ASSERT_TRUE(Draw(GetParam().screen, SizedText("Hello", LetterSize)));

    EXPECT_EQ(m_ems, std::vector<int>{GetParam().pixelsPerEm});
}

INSTANTIATE_TEST_SUITE_P(Screens, Season1LetterSizeTest,
                         ::testing::Values(LetterSizeCase{"FullHdAt75", FullHd, 75, 20},
                                           LetterSizeCase{"FullHdAt100", FullHd, 100, FullHdEm},
                                           LetterSizeCase{"FullHdAt150", FullHd, 150, FullHdEm},
                                           LetterSizeCase{"XgaAt100", Xga, 100, 19}),
                         [](const ::testing::TestParamInfo<LetterSizeCase>& letters)
                         { return std::string(letters.param.name); });

TEST_F(Season1ElementsTest, ATextWithoutALetterSizeAsksForNoOtherFonts)
{
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/>)"));

    EXPECT_TRUE(m_ems.empty());
}

TEST_F(Season1ElementsTest, AnInheritedLetterSizeSizesTheTextsInside)
{
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<div style="mu-letter-size: {};">)"
                                         R"(<mu-text text="Hello" style="left: 100dp; top: 50dp;"/></div>)",
                                         LetterSize)));

    EXPECT_EQ(m_ems, std::vector<int>{FullHdEm});
}

// Crisp at any size: one quad as many pixels as its texture, wider than 256 columns and taller than 32 rows.
TEST_F(Season1ElementsTest, ASizedTextIsOneQuadOfItsTexturesPixels)
{
    ASSERT_TRUE(Draw(FullHd, SizedText(LongText, TallLetterSize)));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(SizedX, SizedY, TallWidth, TallCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    ASSERT_TRUE(m_list.Commands().front().texture.has_value());
    const auto texture = m_store.Find(*m_list.Commands().front().texture);
    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->texture.width, TallWidth);
    EXPECT_EQ(texture->texture.height, TallCell);
}

// Fractional placement must not blur the 1-bit letters: the game's text slots sample Nearest too.
TEST_F(Season1ElementsTest, ASizedTextsTextureSamplesNearest)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize)));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    ASSERT_TRUE(m_list.Commands().front().texture.has_value());
    const auto texture = m_store.Find(*m_list.Commands().front().texture);
    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->sampling.filter, Data::Textures::Filter::Nearest);
}

// The text color where a letter is, down to the last row past the text box's 32, and the background elsewhere, both
// multiplied by their alpha as the GUI blends.
TEST_F(Season1ElementsTest, ASizedTextIsItsColorWhereItsLettersAreAndItsBackgroundElsewhere)
{
    ASSERT_TRUE(Draw(FullHd, SizedText(LongText, TallLetterSize, R"(text-color="ff2040ff" background="80ff0000")")));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    ASSERT_TRUE(m_list.Commands().front().texture.has_value());
    const auto texture = m_store.Find(*m_list.Commands().front().texture);
    ASSERT_TRUE(texture.has_value());
    const auto pixel = [&texture](int column, int row)
    {
        const auto at = static_cast<std::size_t>((row * texture->texture.width + column) * 4);
        const std::vector<std::uint8_t>& pixels = texture->texture.pixels;
        return PackedRgba(pixels[at], pixels[at + 1], pixels[at + 2], pixels[at + 3]);
    };
    const std::uint32_t text = PackedRgba(0xff, 0x40, 0x20, 0xff);
    const std::uint32_t background = PackedRgba(0, 0, 0x80, 0x80);
    EXPECT_EQ(pixel(0, 0), text);
    EXPECT_EQ(pixel(0, TallCell - 1), text);
    EXPECT_EQ(pixel(TallWidth - 22, TallCell - 1), text);
    EXPECT_EQ(pixel(1, 0), background);
    EXPECT_EQ(pixel(TallWidth - 1, TallCell - 1), background);
}

// With a straight blend the texture is the colors as they are: the background's blue keeps its 0xff.
TEST_F(Season1ElementsTest, ASizedTextWithAModeKeepsItsColorsStraight)
{
    ASSERT_TRUE(Draw(
        FullHd, SizedText(LongText, TallLetterSize, R"(mode="alpha" text-color="ff2040ff" background="80ff0000")")));

    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_EQ(m_list.Commands().front().blend, Render::GuiBlend::Alpha);
    ASSERT_TRUE(m_list.Commands().front().texture.has_value());
    const auto texture = m_store.Find(*m_list.Commands().front().texture);
    ASSERT_TRUE(texture.has_value());
    // Column 1 of row 0 is background (EmFont inks each letter's first column).
    const auto at = static_cast<std::size_t>(4);
    const std::vector<std::uint8_t>& pixels = texture->texture.pixels;
    EXPECT_EQ(PackedRgba(pixels[at], pixels[at + 1], pixels[at + 2], pixels[at + 3]), PackedRgba(0, 0, 0xff, 0x80));
}

// Its place to the pixel, not to whole units as 0x554180's: (100.4, 40.4) is (225.9, 90.9) of the area.
TEST_F(Season1ElementsTest, ASizedTextLandsOnTheNearestPixelOfItsPlace)
{
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="Hello" style="left: 100.4dp; top: 40.4dp; mu-letter-size: 12;"/>)"));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(226.0f, 91.0f, 5 * FullHdLetter, FullHdCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

// Centered on its left: 225 less half of its 65 columns, rounded.
TEST_F(Season1ElementsTest, AlignCenterCentersASizedTextOnItsLeft)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize, R"(align="center")")));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(193.0f, SizedY, 5 * FullHdLetter, FullHdCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

// align="end": the text ends at its left, 225 less its 65 columns.
TEST_F(Season1ElementsTest, AlignEndEndsASizedTextAtItsLeft)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize, R"(align="end")")));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(SizedX - 5 * FullHdLetter, SizedY, 5 * FullHdLetter, FullHdCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

// left-box: the box's pixels from the left (20 units are 45 pixels of the area), and the text wider than it from its
// end.
TEST_F(Season1ElementsTest, ALeftBoxShowsTheEndOfASizedText)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize, R"(left-box="20")")));

    constexpr int BoxColumns = 45;
    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(SizedX, SizedY, BoxColumns, FullHdCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

// CenterInBox's columns in the box's pixels, with the background across it: 77 units are 173 pixels of the area.
TEST_F(Season1ElementsTest, ABoxCentersASizedTextInIt)
{
    ASSERT_TRUE(Draw(FullHd, SizedText(Label, LetterSize, std::format(R"(box="{}")", LabelBox))));

    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(173, 6 * FullHdLetter);
    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    batch.Quad(SizedQuad(SizedX, SizedY, placed.width, FullHdCell));
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, ASizedTextIsRasterizedOnceWhileItStaysTheSame)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize)));
    DrawAgain(FullHd);

    EXPECT_EQ(m_rasterized, 1);
}

TEST_F(Season1ElementsTest, ASizedTextAsksForTheNewScreensEm)
{
    ASSERT_TRUE(Draw(FullHd, SizedText("Hello", LetterSize)));

    m_host->Resize(Xga);
    DrawAgain(Xga);

    EXPECT_EQ(m_ems, (std::vector<int>{FullHdEm, 19}));
}

// The letters' scale grows with the interface size: at 2560 × 1440 it is 2.25 at 100 %, as at 1920 × 1080, and the fit,
// 3, at 150 %.
TEST_F(Season1ElementsTest, ASizedTextIsRasterizedAgainAtTheNewInterfaceSizesEm)
{
    ASSERT_TRUE(Draw(Qhd, SizedText("Hello", LetterSize)));
    const Tests::ScopedInterfaceScale larger(150);

    m_host->Resize(Qhd);
    DrawAgain(Qhd);

    EXPECT_EQ(m_ems, (std::vector<int>{FullHdEm, QhdAt150Em}));
    ASSERT_EQ(m_list.Commands().size(), 1u);
    ASSERT_TRUE(m_list.Commands().front().texture.has_value());
    const auto texture = m_store.Find(*m_list.Commands().front().texture);
    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->texture.width, 5 * QhdAt150Letter);
    EXPECT_EQ(texture->texture.height, QhdAt150Cell);
}

// A host without fonts at a skin's size draws the text in the game's letters.
TEST_F(Season1ElementsTest, WithoutFontsAtTheSizeASizedTextIsInTheGamesLetters)
{
    m_withLetters = false;
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp; mu-letter-size: 12;"/>)"));

    Render::SpriteBatch batch = BatchOn(CenterOf(FullHd));
    QuadOf(batch, LayoutFont(Render::ScreenLayout::For(FullHd)).Measure(FontKind::Normal, "Hello"), 100, 50);
    EXPECT_EQ(Drawn(m_list), FromTheTop(batch));
}

TEST_F(Season1ElementsTest, WithoutFontsAtTheSizeTheWarningIsGivenOnce)
{
    m_withLetters = false;
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text text="Hello" style="left: 100dp; top: 50dp; mu-letter-size: 12;"/>)"));
    DrawAgain(FullHd);

    EXPECT_EQ(LinesWith("drawn in the game's letters"), 1u);
}

// <mu-labels> draws a whole list of texts: each as the <mu-text> with its font, at its place from the element's, in
// the colors of the child that has its kind.
TEST_F(Season1ElementsTest, LabelsAreDrawnAsAMuTextOfEach)
{
    ASSERT_TRUE(Draw(FullHd, R"(<mu-text mode="opaque" cache="labels" text="Zen 10" tint="1 0.5 0 1" )"
                             R"(text-color="ffffffff" background="ff000000" style="left: 13dp; top: 22dp;"/>)"
                             R"(<mu-text mode="opaque" cache="labels" text="Ara&#241;a" font="bold" )"
                             R"(text-color="ff00ff00" background="ffc83c3c" style="left: 43dp; top: 52dp;"/>)"));
    const std::vector<DrawnVertex> texts = Drawn(m_list);
    ASSERT_EQ(texts.size(), 12u);
    const std::vector<glm::vec4> colors = ColorsOf(m_list);

    ASSERT_TRUE(Draw(FullHd, "<mu-labels mode=\"opaque\" cache=\"labels\" text-color=\"ffffffff\" "
                             "background=\"ff000000\" style=\"left: 3dp; top: 2dp;\" "
                             "labels=\"oro\tnormal\t10\t20\tZen 10\njuego\tbold\t40\t50\tAra&#241;a\">"
                             "<span kind=\"oro\" style=\"mu-tint: 1 0.5 0 1;\"/>"
                             "<span kind=\"juego\" style=\"mu-text-color: #00ff00ff; mu-background: #3c3cc8ff;\"/>"
                             "</mu-labels>"));

    EXPECT_EQ(Drawn(m_list), texts);
    EXPECT_EQ(ColorsOf(m_list), colors);
    EXPECT_EQ(m_list.Commands().size(), 2u);
}

// No labels draw nothing and say nothing; a label that is not five fields warns once and the list draws nothing.
TEST_F(Season1ElementsTest, LabelsThatCannotBeReadDrawNothing)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-labels labels=""/>)"));
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-labels"), 0u);

    ASSERT_TRUE(Draw(Xga, R"(<mu-labels labels="oro normal 1 2 Zen"/>)"));
    DrawAgain(Xga);
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-labels labels="), 1u);
}

// A colour that is not a dword and an unknown cache are said once, when they are read, not in every frame.
TEST_F(Season1ElementsTest, LabelsWarnAboutAnAttributeOnce)
{
    ASSERT_TRUE(Draw(Xga, "<mu-labels text-color=\"red\" background=\"blue\" cache=\"floor\" "
                          "labels=\"oro\tnormal\t10\t20\tZen 10\"/>"));
    DrawAgain(Xga);
    DrawAgain(Xga);

    EXPECT_FALSE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-labels text-color="), 1u);
    EXPECT_EQ(LinesWith("mu-labels background="), 1u);
    EXPECT_EQ(LinesWith("mu-labels cache="), 1u);
}

// <mu-names> has the skin's letters: without a font of the skin's it draws nothing and says so once, and so does an
// attribute it cannot read.
TEST_F(Season1ElementsTest, NamesWithoutAFontOfTheSkinDrawNothing)
{
    ASSERT_TRUE(Draw(Xga, "<mu-names align=\"right\" letters=\"big\" fade=\"soft\" "
                          "labels=\"oro\tnormal\t10\t20\tZen 10\"/>"));
    DrawAgain(Xga);
    DrawAgain(Xga);

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-names: a kind has no font"), 1u);
    EXPECT_EQ(LinesWith("mu-names align="), 1u);
    EXPECT_EQ(LinesWith("mu-names letters="), 1u);
    EXPECT_EQ(LinesWith("mu-names fade="), 1u);
}

// Neither does a field in a skin's letters fall back on the game's: a skin that forgets its font has to know it.
TEST_F(Season1ElementsTest, AFieldInLettersWithoutAFontDrawsNothing)
{
    const auto field = [](std::string_view letters)
    {
        return std::format(R"(<mu-edit {} text="hola" caret-column="2" )"
                           R"(style="left: 10dp; top: 10dp; width: 90dp; height: 14dp;"/>)",
                           letters);
    };
    ASSERT_TRUE(Draw(Xga, field("")));
    EXPECT_FALSE(m_list.Commands().empty());

    ASSERT_TRUE(Draw(Xga, field(R"(letters="0.9")")));
    DrawAgain(Xga);
    DrawAgain(Xga);

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-edit: letters without a font"), 1u);
}

// A size that does not read, or that no letter can have, is said once, and the element goes on as without it.
TEST_F(Season1ElementsTest, LettersThatAreNoSizeAreSaid)
{
    for (const std::string_view letters : {"0,9", "", "0", "-1", "nan", "inf", "90%", "0.9 1", "abc"})
    {
        SCOPED_TRACE(letters);
        m_sink.lines.clear();
        ASSERT_TRUE(Draw(Xga, std::format(R"(<mu-edit letters="{}" text="hola" caret-column="2" )"
                                          R"(style="left: 10dp; top: 10dp; width: 90dp; height: 14dp;"/>)",
                                          letters)));
        DrawAgain(Xga);
        DrawAgain(Xga);
        EXPECT_FALSE(m_list.Commands().empty());
        EXPECT_EQ(LinesWith(std::format(R"(mu-edit letters="{}": a number above 0)", letters)), 1u);
        ASSERT_TRUE(Draw(Xga, std::format(R"(<mu-names letters="{}"/>)", letters)));
        DrawAgain(Xga);
        EXPECT_EQ(LinesWith(std::format(R"(mu-names letters="{}": a number above 0)", letters)), 1u);
    }
}

// Each drawn vertex's color, in the order it is drawn.
std::vector<glm::vec4> ColorsOfVertices(const Render::GuiDrawList& list)
{
    std::vector<glm::vec4> colors;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        for (const std::uint32_t index : list.Indices(command.mesh))
            colors.push_back(vertices[index].color);
    }
    return colors;
}

// <mu-glyphs> draws a whole list of the atlas's digits as one command: each as the <mu-img shape="pixels"> of its
// rectangle, a digit's to the right of rect's by its width, the miss word's miss-rect, with its own color.
TEST_F(Season1ElementsTest, GlyphsAreDrawnAsAnImageOfEachInOneCommand)
{
    constexpr std::string_view Atlas = R"(src="Data/Interface/FontTest.tga" mode="alpha")";
    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-img {0} shape="pixels" rect="48 0 16 16" tint="1 0.5 0 1" )"
                                         R"(style="left: 10.3dp; top: 20dp; width: 16dp; height: 17dp;"/>)"
                                         R"(<mu-img {0} shape="pixels" rect="0 17 32 15" tint="0.5 0.5 0.5 0.25" )"
                                         R"(style="left: 40dp; top: 21dp; width: 32dp; height: 15dp;"/>)",
                                         Atlas)));
    const std::vector<DrawnVertex> images = Drawn(m_list);
    ASSERT_EQ(images.size(), 12u);
    const std::vector<glm::vec4> colors = ColorsOfVertices(m_list);

    ASSERT_TRUE(Draw(FullHd, std::format(R"(<mu-glyphs {} rect="0 0 16 16" miss-rect="0 17 32 15" )"
                                         R"(glyphs="10.3 20 16 17 3 0 1 0.5 0 1 40 21 32 15 0 1 0.5 0.5 0.5 0.25"/>)",
                                         Atlas)));

    EXPECT_EQ(Drawn(m_list), images);
    EXPECT_EQ(ColorsOfVertices(m_list), colors);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_EQ(m_list.Commands()[0].blend, Render::GuiBlend::Alpha);
    EXPECT_TRUE(m_list.Commands()[0].texture.has_value());
}

// No glyphs draw nothing and say nothing; a list that is not whole glyphs, or no rect, warns once and draws nothing.
TEST_F(Season1ElementsTest, GlyphsThatCannotBeReadDrawNothing)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-glyphs src="Data/Interface/FontTest.tga" rect="0 0 16 16" glyphs=""/>)"));
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-glyphs"), 0u);

    ASSERT_TRUE(Draw(Xga, R"(<mu-glyphs src="Data/Interface/FontTest.tga" rect="0 0 16 16" glyphs="1 2 3"/>)"));
    DrawAgain(Xga);
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith(R"(mu-glyphs glyphs="1 2 3")"), 1u);

    ASSERT_TRUE(Draw(Xga, R"(<mu-glyphs src="Data/Interface/FontTest.tga" glyphs="1 2 16 16 0 0 1 1 1 1"/>)"));
    DrawAgain(Xga);
    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-glyphs has no rect"), 1u);
}

// A miss without its own rectangle would read as the digit 0, "no damage": the element draws nothing.
TEST_F(Season1ElementsTest, GlyphsWithoutMissRectDrawNothingAndWarnOnce)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-glyphs src="Data/Interface/FontTest.tga" rect="0 0 16 16" )"
                          R"(glyphs="1 2 32 15 0 1 1 1 1 1"/>)"));
    DrawAgain(Xga);

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-glyphs has no miss-rect"), 1u);
}

TEST_F(Season1ElementsTest, GlyphsWithoutSrcDrawNothingAndWarnOnce)
{
    ASSERT_TRUE(Draw(Xga, R"(<mu-glyphs rect="0 0 16 16" miss-rect="0 17 32 15" glyphs="1 2 16 16 0 0 1 1 1 1"/>)"));
    DrawAgain(Xga);

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-glyphs has no src"), 1u);
}

// The bar's arithmetic (Ui::DrawNumber, Ui::DrawHelp and GameHud's quads), on the Hud canvas at 1024 × 768, where a
// reference unit is 1.6 pixels.

// Without its art a mu-number has no digits to draw: it draws nothing and says so, once.
TEST_F(Season1ElementsTest, ANumberWithoutSrcDrawsNothingAndWarnsOnce)
{
    ASSERT_TRUE(
        Draw(Xga, R"(<mu-number value="123" size="9 10" style="left: 571dp; top: 300dp;"/>)", Render::Canvas::Hud));
    DrawAgain(Xga);

    EXPECT_TRUE(m_list.Commands().empty());
    EXPECT_EQ(LinesWith("mu-number has no src"), 1u);
}

// 0x6218f0 at each size the bar uses: 9 × 10 (life, mana, AG) and 8 × 9 (the cell).
TEST_F(Season1ElementsTest, NumberDrawsAsDrawNumber)
{
    constexpr std::array Numbers{0, 7, 123, 65535};
    constexpr std::array<glm::vec2, 2> Sizes{{{9.0f, 10.0f}, {8.0f, 9.0f}}};
    constexpr float Left = 571.0f;
    constexpr float RowStep = 12.0f;
    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    batch.SetColor(Render::Color{.red = 1.0f, .green = 0.95f, .blue = 0.75f, .alpha = 1.0f});
    std::string body;
    float top = 300.0f;
    for (const int number : Numbers)
    {
        for (const glm::vec2 size : Sizes)
        {
            body += std::format(R"(<mu-number value="{}" size="{} {}" src="{}" mode="alpha" tint="1 0.95 0.75 1" )"
                                R"(style="left: {}dp; top: {}dp;"/>)",
                                number, size.x, size.y, DigitsArt, Left, top);
            Render::DrawDigits(batch, Render::TextureSlot{}, Left, top, number, size.x, size.y);
            top += RowStep;
        }
    }
    ASSERT_TRUE(Draw(Xga, body, Render::Canvas::Hud));

    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
    EXPECT_EQ(ColorsOf(m_list), StraightColorsOf(batch));
    ASSERT_EQ(m_list.Commands().size(), Numbers.size() * Sizes.size());
    for (const Render::GuiDrawCommand& command : m_list.Commands())
    {
        EXPECT_TRUE(command.texture.has_value());
        EXPECT_EQ(command.blend, Render::GuiBlend::Alpha);
    }
}

// 0x554340 at the life orb's place, with a help whose Text.bmd format has an accent: the view brings it in UTF-8, and
// the box is measured and the text drawn in the game's Windows-1252.
TEST_F(Season1ElementsTest, HelpDrawsAsDrawHelp)
{
    constexpr std::string_view HelpUtf8 = "Man\xc3\xa1: 10 / 20";
    constexpr std::string_view HelpWindows1252 = "Man\xe1: 10 / 20";
    constexpr int X = 103;
    constexpr int Y = 419;
    ASSERT_TRUE(Draw(Xga,
                     std::format(R"(<mu-help text="{}" mode="alpha" style="left: {}dp; top: {}dp;"/>)", HelpUtf8, X, Y),
                     Render::Canvas::Hud));

    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    const LayoutFont font(Render::ScreenLayout::For(Xga));
    Tests::FakeTextureStore store;
    Render::Text::TextCache cache(font, store);
    Render::Frame::TextCacheDrawer drawer(cache, batch, m_log);
    const Render::Text::TextExtent extent = drawer.Measure(FontKind::Normal, HelpWindows1252);
    Render::DrawHelpBox(batch, X, Y,
                        static_cast<double>(extent.width) / static_cast<double>(Render::RatioX(batch.Screen())),
                        static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(batch.Screen())));
    batch.SetColor(Render::Color{});
    batch.EnableTexture();
    // White on a transparent background.
    drawer.Draw(X, Y, HelpWindows1252, Render::Text::TextStyle{.font = FontKind::Normal, .colors = {}});
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
    EXPECT_EQ(BlendsOf(m_list), BlendsOf(batch));
    EXPECT_EQ(ColorsOf(m_list), StraightColorsOf(batch));
}

// 0x5af1f5's edges and background: a width with a fraction and no height, on three canvases at three sizes.
TEST_F(Season1ElementsTest, MuFrameDrawsThePortedFrame)
{
    constexpr float Width = 151.25f;
    for (const Core::PixelSize screen : {Xga, Core::PixelSize{1600, 900}, FullHd})
    {
        for (const Render::Canvas canvas : {Render::Canvas::Right, Render::Canvas::Hud, Render::Canvas::LeftTop})
        {
            SCOPED_TRACE(std::format("{} on {}", screen.width, static_cast<int>(canvas)));
            ASSERT_TRUE(Draw(screen,
                             R"(<mu-frame mode="alpha" style="left: 103.4dp; top: 49.6dp; width: 151.25dp; )"
                             R"(height: 0dp;"/>)",
                             canvas));
            Render::SpriteBatch batch = BatchOn(CanvasOn(screen));
            Render::DrawTooltipFrame(batch, 103, 50, Width, 0.0f);
            EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
            EXPECT_EQ(BlendsOf(m_list), BlendsOf(batch));
            EXPECT_EQ(ColorsOf(m_list), StraightColorsOf(batch));
        }
    }
}

TEST_F(Season1ElementsTest, MuFrameTakesItsColours)
{
    ASSERT_TRUE(Draw(Xga,
                     R"(<mu-frame edge="1 0 0 1" fill="0 0.5 1 0.25" mode="alpha" style="left: 10dp; top: 20dp; )"
                     R"(width: 30dp; height: 40dp;"/>)",
                     Render::Canvas::Hud));
    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    Render::DrawTooltipFrame(batch, 10, 20, 30.0f, 40.0f, {.red = 1.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f},
                             {.red = 0.0f, .green = 0.5f, .blue = 1.0f, .alpha = 0.25f});
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
    EXPECT_EQ(ColorsOf(m_list), StraightColorsOf(batch));
}

// 0x5a6140's icon 12 of Skill.jpg: (12 % 8) · 32 and (12 / 8) · 36 texels in, 32 × 35 of them.
TEST_F(Season1ElementsTest, CellMovesTheRect)
{
    ASSERT_TRUE(Draw(Xga,
                     std::format(R"(<mu-img src="{}" mode="alpha" rect="0 0 32 35" cell="12 8 32 36" )"
                                 R"(style="left: 304dp; top: 444dp; width: 32dp; height: 36dp;"/>)",
                                 SkillArt),
                     Render::Canvas::Hud));

    // DrawSkillQuad's uvs, in texels of 1/256.
    constexpr double Texel = 0.00390625;
    constexpr int Index = 12;
    constexpr int Columns = 8;
    constexpr int Width = 32;
    constexpr int Height = 36;
    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    batch.Quad(Render::ScaledQuad(
        {}, 304.0f, 444.0f, 32.0f, 36.0f, Math::F32(static_cast<double>((Index % Columns) * Width) * Texel),
        Math::F32(static_cast<double>((Index / Columns) * Height) * Texel),
        Math::F32(static_cast<double>(Width) * Texel), Math::F32((static_cast<double>(Height) - 1.0) * Texel)));
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
}

// 0x5a9840's life orb with each fraction missing; NaN is 0x5a9796's with a maximum of 0.
TEST_F(Season1ElementsTest, OrbDrawsAsDrawOrb)
{
    const std::array<float, 4> missing{0.0f, 0.3f, 1.0f, std::numeric_limits<float>::quiet_NaN()};
    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    std::string body;
    for (const float fraction : missing)
    {
        body += std::format(R"(<mu-img src="{}" mode="alpha" rect="0 0 53 48" shape="orb {}" )"
                            R"(style="left: 97dp; top: 432dp; width: 53dp; height: 48dp;"/>)",
                            OrbArt, fraction);
        // DrawOrb's arithmetic: the pixels missing of 48, v over the 64-texel buffer, and the height less v.
        const double pixels = static_cast<double>(fraction) * 48.0;
        const float v = Math::F32(pixels * 0.015625);
        batch.Quad(Render::ScaledQuad({}, 97.0f, Math::F32(pixels + 432.0), 53.0f,
                                      Math::F32(48.0 - static_cast<double>(v)), 0.0f, v, 0.828125f, 0.75f));
    }
    ASSERT_TRUE(Draw(Xga, body, Render::Canvas::Hud));

    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
}

// 0x5abcd0's experience bar: 198 units at its fullest.
TEST_F(Season1ElementsTest, FractionWidthDrawsAsTheExperience)
{
    constexpr std::array Fractions{0.0f, 0.5f, 0.999f};
    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    std::string body;
    for (const float fraction : Fractions)
    {
        body += std::format(R"(<mu-rect color="0.92 0.8 0.34 1" mode="opaque" shape="fraction-width {}" )"
                            R"(style="left: 221dp; top: 439dp; width: 198dp; height: 4dp;"/>)",
                            fraction);
        batch.ColorQuad(221.0f, 439.0f, Math::F32(static_cast<double>(fraction) * 198.0), 4.0f);
    }
    ASSERT_TRUE(Draw(Xga, body, Render::Canvas::Hud));

    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
}

// 0x5531d0's delay over the bar's skill icon, 32 × 36 at (304, 444).
TEST_F(Season1ElementsTest, FromBottomDrawsAsTheDelay)
{
    constexpr float Fill = 12.5f;
    constexpr int X = 304;
    constexpr int Y = 444;
    constexpr int Width = 32;
    constexpr int Height = 36;
    ASSERT_TRUE(Draw(Xga,
                     std::format(R"(<mu-rect color="1 0.5 0.5 0.5" mode="alpha" shape="from-bottom {}" )"
                                 R"(style="left: {}dp; top: {}dp; width: {}dp; height: {}dp;"/>)",
                                 Fill, X, Y, Width, Height),
                     Render::Canvas::Hud));

    Render::SpriteBatch batch = BatchOn(HudOf(Xga));
    batch.ColorQuad(static_cast<float>(X),
                    Math::F32(static_cast<double>(static_cast<float>(Y)) +
                              static_cast<double>(static_cast<float>(Height)) - static_cast<double>(Fill)),
                    static_cast<float>(Width), Fill);
    EXPECT_EQ(Exactly(Drawn(m_list)), Exactly(YUpNegated(batch)));
}
// marcas.rml: a mu-rect, a mu-img and two mu-texts (the second in the skin's letters), each green by its attribute,
// with `data-attr-mark="marca"`; RCSS gives the kind `rechazada` mu-tint #ff3319ff and `joya` #3399ff80.
class Season1TintTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = LayoutFonts(nullptr),
                                                .letters = EmFonts(m_ems, m_rasterized)},
                                    Xga);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_model.Bind("marca", &m_marca);
        const auto window = m_host->Open("marcas", m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
    }

    // The colors of every vertex the document draws, each once.
    [[nodiscard]] std::vector<std::uint32_t> Colors()
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, CenterOf(Xga), m_list);
        std::vector<std::uint32_t> colors;
        for (const glm::vec4& color : ColorsOf(m_list))
            colors.push_back(Tests::PackedBytesOf(color));
        m_commands = m_list.Commands().size();
        std::ranges::sort(colors);
        colors.erase(std::ranges::unique(colors).begin(), colors.end());
        return colors;
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    // How many commands the last Colors() drew: it counts each element, which the colors, kept once, do not.
    std::size_t m_commands = 0;
    // The skin's letters: the ems they were opened at, and how many texts they rasterized.
    std::vector<int> m_ems;
    int m_rasterized = 0;
    // Before the host, so they outlive it.
    Render::GuiDrawList m_list;
    GuiModel m_model{"marcas"};
    std::string m_marca = "rechazada";
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

TEST_F(Season1TintTest, ATintPropertyColoursTheElement)
{
    // #ff3319ff, over the green of each element's own attribute.
    EXPECT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(255, 51, 25, 255)});
    // The rect, the image, the text and the text in letters, each coloured.
    EXPECT_EQ(m_commands, 4u);
    EXPECT_EQ(m_rasterized, 1);
}

TEST_F(Season1TintTest, AKindWithAnAlphaColoursThePremultipliedVertices)
{
    m_marca = "joya";
    m_model.Changed("marca");

    // #3399ff80, premultiplied by its alpha.
    EXPECT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(26, 77, 128, 128)});
    EXPECT_EQ(m_commands, 4u);
}

// The property is not inherited: a marked parent leaves its child's own colour. A marked sibling of the parent does
// take the tint, so that the mark did bind (a parent that never bound would pass the child's check alone).
TEST_F(Season1TintTest, TheTintIsNotInherited)
{
    const auto parent = m_host->Open("marcas-padre", m_model);
    ASSERT_TRUE(parent.HasValue()) << parent.Error();
    m_host->Close(m_window);
    m_window = parent.Value();

    std::vector<std::uint32_t> expected{PackedRgba(0, 255, 0, 255), PackedRgba(255, 51, 25, 255)};
    std::ranges::sort(expected);
    EXPECT_EQ(Colors(), expected);
    EXPECT_EQ(m_commands, 2u);
}

TEST_F(Season1TintTest, TheTintFollowsTheKind)
{
    ASSERT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(255, 51, 25, 255)});

    m_marca = "normal";
    m_model.Changed("marca");
    EXPECT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(0, 255, 0, 255)});

    m_marca = "rechazada";
    m_model.Changed("marca");
    EXPECT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(255, 51, 25, 255)});
}

// Four floats are glColor4f's: the ported colours (0.8, 0.7, 0, 1) that no byte over 255 gives back exactly.
TEST_F(Season1TintTest, ATintOfFloatsColoursTheElementExactly)
{
    // marcas-exactas.rml: a rect, an image and a text in the ported blend, whose vertices keep their floats.
    const auto exact = m_host->Open("marcas-exactas", m_model);
    ASSERT_TRUE(exact.HasValue()) << exact.Error();
    m_host->Close(m_window);
    m_window = exact.Value();
    m_marca = "gastada";
    m_model.Changed("marca");
    m_list.ClearCommands();
    m_host->Update();
    m_host->Render(m_window, CenterOf(Xga), m_list);

    const std::vector<glm::vec4> colors = ColorsOf(m_list);

    ASSERT_FALSE(colors.empty());
    for (const glm::vec4& color : colors)
    {
        EXPECT_EQ(std::bit_cast<std::uint32_t>(color.r), std::bit_cast<std::uint32_t>(0.8f));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(color.g), std::bit_cast<std::uint32_t>(0.7f));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(color.b), std::bit_cast<std::uint32_t>(0.0f));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(color.a), std::bit_cast<std::uint32_t>(1.0f));
    }
}

TEST_F(Season1TintTest, AKindWithoutARuleKeepsTheAttributesColor)
{
    m_marca = "gris";
    m_model.Changed("marca");

    EXPECT_EQ(Colors(), std::vector<std::uint32_t>{PackedRgba(0, 255, 0, 255)});
    EXPECT_EQ(m_commands, 4u);
}
// textos.rml: a text whose colour a kind's rule gives (`mu-text-color`), one whose background it gives
// (`mu-background`), and one with a tint above 1. Each is compared with the ported call's vertices from the fake
// letters (whose pixels hold the colours).
class Season1TextKindTest : public ::testing::Test
{
protected:
    static constexpr std::string_view Sumado = "sumado";
    static constexpr std::string_view Resaltado = "resaltado";

    void SetUp() override
    {
        m_model.Bind("tipo", &m_kind);
        m_model.Bind("tinte", &m_tint);
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
                                    Xga);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        const auto window = m_host->Open("textos", m_model);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
    }

    void TearDown() override
    {
        m_host.reset();
    }

    // What a text slot holds, by its letters and its pixels.
    static Tests::TextureNamer NamerOf(const Tests::FakeTextureStore& store)
    {
        return [&store](std::optional<Render::TextureSlot> slot) -> std::string
        {
            if (!slot.has_value())
                return {};
            const auto loaded = store.Find(*slot);
            if (!loaded.has_value())
                return std::format("slot {}", slot->value);
            const std::vector<std::uint8_t>& pixels = loaded->texture.pixels;
            return std::format("text '{}' #{:016x}", Tests::DecodedText(loaded->texture),
                               Tests::Fnv1a64(std::as_bytes(std::span(pixels))));
        };
    }

    [[nodiscard]] std::vector<Tests::DrawnVertex> Drawn()
    {
        m_model.Changed("tipo");
        m_model.Changed("tinte");
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, CenterOf(Xga), m_list);
        return Tests::VerticesOf(m_list, NamerOf(m_store));
    }

    // The three texts as the ported windows draw them: `ported` gives each one's colours and tint.
    [[nodiscard]] static std::vector<Tests::DrawnVertex>
    Ported(Render::Text::TextColors first, Render::Text::TextColors second, const Render::Color& tint)
    {
        Tests::RecordingSink sink;
        Core::Log log{sink, Core::LogLevel::Debug};
        Tests::CodedLetters letters;
        Tests::FakeTextureStore store;
        Render::SpriteBatch batch;
        Render::Text::TextCache cache(letters, store);
        Render::Frame::TextCacheDrawer drawer(cache, batch, log);
        const Render::CanvasTransform canvas = CenterOf(Xga);
        batch.Begin(canvas.screen);
        batch.SetCanvas(canvas);
        batch.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
        drawer.Draw(100, 50, "Fuerza", {.font = FontKind::Normal, .colors = first});
        drawer.Draw(100, 80, "Vida", {.font = FontKind::Normal, .colors = second});
        batch.SetColor(tint);
        drawer.Draw(100, 110, "Clase", {.font = FontKind::Normal, .colors = {}});
        return Tests::VerticesOf(batch, NamerOf(store));
    }

    // The attributes' colours: green text, and the red background of the second.
    static constexpr Render::Text::TextColors AttributeText{.text = Render::PackedColor{0xff00ff00}, .background = {}};
    static constexpr Render::Text::TextColors AttributeBackground{.text = Render::PackedColor{0xffffffff},
                                                                  .background = Render::PackedColor{0xff0000ff}};
    static constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    Gui::FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Render::GuiDrawList m_list;
    GuiModel m_model{"textos"};
    std::string m_kind = "normal";
    std::string m_tint = "1 1 1 1";
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

TEST_F(Season1TextKindTest, WithoutARuleTheAttributesColoursStay)
{
    Tests::ExpectTheSameVertices(Drawn(), Ported(AttributeText, AttributeBackground, White));
    Tests::ExpectNoWarning(m_sink);
}

TEST_F(Season1TextKindTest, TheTextColourPropertyWinsOverTheAttribute)
{
    m_kind = std::string(Sumado);

    const Render::Text::TextColors rule{.text = Render::PackedColor{0xff6496ff}, .background = {}};
    Tests::ExpectTheSameVertices(Drawn(), Ported(rule, AttributeBackground, White));
}

TEST_F(Season1TextKindTest, TheBackgroundPropertyWinsOverTheAttribute)
{
    m_kind = std::string(Resaltado);

    const Render::Text::TextColors rule{.text = Render::PackedColor{0xffffffff},
                                        .background = Render::PackedColor{0x40302010}};
    Tests::ExpectTheSameVertices(Drawn(), Ported(AttributeText, rule, White));
}

TEST_F(Season1TextKindTest, ATextKindThatChangesRecoloursIt)
{
    const std::vector<Tests::DrawnVertex> before = Drawn();
    m_kind = std::string(Sumado);
    const std::vector<Tests::DrawnVertex> during = Drawn();
    m_kind = "normal";
    const std::vector<Tests::DrawnVertex> after = Drawn();

    EXPECT_NE(before, during);
    Tests::ExpectTheSameVertices(after, before);
}

// Q-C677's cross-fade passes 1: the alpha 1.5 is the batch's colour for SetColor(1, 1, 1, 1.5f), whatever the batch
// does with it.
TEST_F(Season1TextKindTest, ATintAboveOneDrawsAsTheBatch)
{
    m_tint = "1 1 1 1.5";

    Tests::ExpectTheSameVertices(Drawn(),
                                 Ported(AttributeText, AttributeBackground, Render::Color{1.0f, 1.0f, 1.0f, 1.5f}));
}

} // namespace
} // namespace Client::Gui
