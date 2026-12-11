#include "Spike/MuText.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextLayout.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Spike/MuImage.h"

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

namespace Client::App::Spike
{
namespace
{
SpikeText*& TextNow()
{
    static SpikeText* text = nullptr;
    return text;
}

Render::Text::FontKind FontOf(const Rml::String& name)
{
    using Render::Text::FontKind;
    if (name == "bold")
        return FontKind::Bold;
    if (name == "bigbold")
        return FontKind::BigBold;
    if (name == "other12")
        return FontKind::OtherFace12;
    if (name == "credits")
        return FontKind::Credits;
    return FontKind::Normal;
}

Render::PackedColor PackedOf(const Rml::String& hex, std::uint32_t otherwise)
{
    if (hex.empty())
        return Render::PackedColor{otherwise};
    return Render::PackedColor{static_cast<std::uint32_t>(std::strtoul(hex.c_str(), nullptr, 16))};
}

// "r g b a" in floats, as glColor4f takes them; a missing alpha is 1.
Render::Color ColorOf(const Rml::String& text, Render::Color otherwise)
{
    if (text.empty())
        return otherwise;
    Render::Color color{};
    std::sscanf(text.c_str(), "%f %f %f %f", &color.red, &color.green, &color.blue, &color.alpha);
    return color;
}

Rml::String Exact(float value)
{
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.9g", static_cast<double>(value));
    return Rml::String(text.data());
}

// The renderer's name for a command's texture and state (RmlGlRenderer::LoadTexture), with the vertex color as tint.
Rml::String SourceOf(const Render::DrawCommand& command, const Render::Color& color)
{
    const char* mode =
        command.blend == Render::BlendMode::Opaque
            ? "opaque"
            : (command.blend == Render::BlendMode::Additive ? "additive"
                                                            : (command.alphaTest ? "alpha" : "alpha-notest"));
    const Rml::String tint =
        Exact(color.red) + "," + Exact(color.green) + "," + Exact(color.blue) + "," + Exact(color.alpha);
    if (command.texture)
        return "slot:" + std::to_string(command.texture->value) + ":" + mode + ":" + tint;
    return Rml::String("color:") + mode + ":" + tint;
}

bool SameVertex(const Render::SpriteVertex& a, const Render::SpriteVertex& b)
{
    return a.x == b.x && a.y == b.y && a.u == b.u && a.v == b.v && a.color == b.color;
}

bool SameCommand(const Render::DrawCommand& a, const Render::DrawCommand& b)
{
    return a.texture == b.texture && a.blend == b.blend && a.alphaTest == b.alphaTest &&
           a.firstVertex == b.firstVertex && a.vertexCount == b.vertexCount;
}

// The batch on the element's canvas (CanvasOf: the one it names, or the documents'), with the window's size.
void BeginOnTheCanvas(Render::SpriteBatch& batch, const Rml::Element& element)
{
    const Render::CanvasTransform canvas = CanvasOf(element);
    batch.Begin(canvas.screen);
    batch.SetCanvas(canvas);
}
} // namespace

SpikeText::SpikeText(Render::Frame::RasterizerFactory fonts, Render::ITextureStore& store, Core::Log& log)
    : m_fonts(std::move(fonts)), m_store(store), m_log(log)
{
}

SpikeText::~SpikeText()
{
    m_cache.reset();
}

void SpikeText::Follow(Core::PixelSize screen)
{
    if (m_screen == screen)
        return;
    m_screen = screen;
    auto opened = m_fonts(Render::ScreenLayout::For(screen));
    if (!opened.HasValue())
    {
        m_log.Error("RmlUi spike: the fonts for {} x {} do not open: {}", screen.width, screen.height, opened.Error());
        return;
    }
    std::unique_ptr<Render::Text::IGlyphRasterizer> next = std::move(opened).Value();
    if (m_cache)
        m_cache->ChangeRasterizer(*next);
    else
        m_cache = std::make_unique<Render::Text::TextCache>(*next, m_store, Render::FirstSpikeTextTextureSlot,
                                                            Render::SpikeTextTextureSlotCount);
    m_rasterizer = std::move(next);
}

Render::Text::TextCache* SpikeText::Cache()
{
    return m_cache.get();
}

Render::Text::TextExtent SpikeText::Measure(Render::Text::FontKind font, std::string_view text) const
{
    return m_cache ? m_cache->Measure(font, text) : Render::Text::TextExtent{};
}

void SetSpikeText(SpikeText* text)
{
    TextNow() = text;
}

SpikeText* SpikeTextNow()
{
    return TextNow();
}

void BatchGeometry::Render(Rml::Element& element, const Render::SpriteBatch& batch)
{
    Rml::RenderManager* render = element.GetRenderManager();
    if (render == nullptr)
        return;
    const std::span<const Render::SpriteVertex> vertices = batch.Vertices();
    const std::span<const Render::DrawCommand> commands = batch.Commands();
    const bool same = vertices.size() == m_vertices.size() && commands.size() == m_commands.size() &&
                      std::equal(vertices.begin(), vertices.end(), m_vertices.begin(), SameVertex) &&
                      std::equal(commands.begin(), commands.end(), m_commands.begin(), SameCommand);
    if (!same)
    {
        m_vertices.assign(vertices.begin(), vertices.end());
        m_commands.assign(commands.begin(), commands.end());
        m_pieces.clear();
        const Rml::ColourbPremultiplied white(255, 255, 255, 255);
        for (const Render::DrawCommand& command : m_commands)
        {
            if (command.vertexCount == 0)
                continue;
            // The batch's triangles as they are, in their order: the same fan the ported GL draw gets.
            Rml::Mesh mesh;
            for (std::size_t i = 0; i < command.vertexCount; ++i)
            {
                const Render::SpriteVertex& from = m_vertices[command.firstVertex + i];
                mesh.vertices.push_back(Rml::Vertex{{from.x, from.y}, white, {from.u, from.v}});
                mesh.indices.push_back(static_cast<int>(i));
            }
            const Render::Color& color = m_vertices[command.firstVertex].color;
            Piece piece;
            piece.texture = render->LoadTexture(SourceOf(command, color));
            piece.geometry = render->MakeGeometry(std::move(mesh));
            m_pieces.push_back(std::move(piece));
        }
    }
    for (Piece& piece : m_pieces)
        piece.geometry.Render(Rml::Vector2f(0.0f, 0.0f), piece.texture);
}

MuText::MuText(const Rml::String& name) : Rml::Element(name) {}

void MuText::OnRender()
{
    SpikeText* text = SpikeTextNow();
    if (text == nullptr || text->Cache() == nullptr)
        return;
    const Rml::String content = GetAttribute<Rml::String>("text", "");
    const int x = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    const int y = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    const Render::Text::TextStyle style{
        .font = FontOf(GetAttribute<Rml::String>("font", "normal")),
        .colors =
            Render::Text::TextColors{.text = PackedOf(GetAttribute<Rml::String>("text-color", ""), 0xffffffffU),
                                     .background = PackedOf(GetAttribute<Rml::String>("background", ""), 0x00000000U)}};
    BeginOnTheCanvas(m_batch, *this);
    const Rml::String mode = GetAttribute<Rml::String>("mode", "alpha");
    if (mode == "alpha-notest")
        m_batch.SetBlendWithoutAlphaTest();
    else
        m_batch.SetBlend(mode == "opaque" ? Render::BlendMode::Opaque
                                          : (mode == "additive" ? Render::BlendMode::Additive : Render::BlendMode::Alpha));
    m_batch.SetColor(ColorOf(GetAttribute<Rml::String>("tint", ""), Render::Color{}));
    Render::Text::TextCache& cache = *text->Cache();
    if (!GetAttribute<Rml::String>("canvas", "").empty())
    {
        // A front-end text, on the canvas it names: as Render::Frame::TextCacheDrawer draws it there, which on a grown
        // canvas draws at its drawn size with the columns and pixels grown.
        DrawAsTheDrawer(cache, text->Log(), x, y, content, style);
        m_geometry.Render(*this, m_batch);
        return;
    }
    const Core::PixelSize area = Canvas().area;
    const Rml::String align = GetAttribute<Rml::String>("align", "");
    const int box = GetAttribute<int>("box", 0);
    const Rml::String boxPixels = GetAttribute<Rml::String>("box-pixels", "");
    Core::Expected<void, std::string> drawn;
    if (const Rml::String inColumns = GetAttribute<Rml::String>("columns", ""); !inColumns.empty())
    {
        // A text drawn by its columns (Ui::SpikeColumns) as ITextDrawer::DrawColumns draws it: "first columns".
        int first = 0;
        int count = 0;
        if (std::sscanf(inColumns.c_str(), "%d %d", &first, &count) == 2)
            drawn = cache.DrawColumns(m_batch, x, y, content, style, first, count);
    }
    else if (!GetAttribute<Rml::String>("clip-left", "").empty())
    {
        // A text cut at the left edge (Ui::SpikeClippedAtLeft) as ITextDrawer::DrawClippedAtLeft draws it.
        drawn = cache.DrawClippedAtLeft(m_batch, x, y, content, style);
    }
    else if (const Rml::String boxed = GetAttribute<Rml::String>("boxed", ""); !boxed.empty())
    {
        // A bubble's line (Ui::SpikeBoxed) as ITextDrawer::DrawBoxed draws it: "x y width rows prefixColumns
        // prefixColor clampY".
        int pixelX = 0;
        int pixelY = 0;
        Render::Text::BoxShape shape;
        unsigned prefixColor = 0;
        int clampY = 0;
        if (std::sscanf(boxed.c_str(), "%d %d %d %d %d %x %d", &pixelX, &pixelY, &shape.width, &shape.rows,
                        &shape.prefixColumns, &prefixColor, &clampY) == 7)
        {
            shape.prefixColor = Render::PackedColor{prefixColor};
            drawn = cache.DrawBoxed(m_batch, pixelX, pixelY, content, style, shape, clampY != 0);
        }
    }
    else if (const Rml::String atPixels = GetAttribute<Rml::String>("pixels", ""); !atPixels.empty())
    {
        // An EDIT's text (Ui::SpikeAtPixels) as ITextDrawer::DrawColumnsAtPixels draws it: "x y first columns".
        int pixelX = 0;
        int pixelY = 0;
        int first = 0;
        int columns = 0;
        if (std::sscanf(atPixels.c_str(), "%d %d %d %d", &pixelX, &pixelY, &first, &columns) == 4)
            drawn = cache.DrawColumnsAtPixels(m_batch, pixelX, pixelY, content, style, first, columns);
    }
    else if (!boxPixels.empty())
    {
        // A placed text centered in its box (Ui::SpikeInBox) as Ui::WindowDrawing::DrawInBoxWithoutMeasure draws it:
        // the box in pixels its code computed.
        const int pixels = std::atoi(boxPixels.c_str());
        const Render::Text::CenteredInBox placed =
            content.empty() && pixels == 0
                ? Render::Text::CenteredInBox{}
                : Render::Text::CenterInBox(
                      pixels, cache.Measure(style.font, content.empty() ? std::string_view("0") : content).width);
        drawn = cache.DrawColumns(m_batch, x, y, content, style, -placed.textColumn, placed.width);
    }
    else if (const Rml::String clipPixels = GetAttribute<Rml::String>("clip-pixels", ""); !clipPixels.empty())
    {
        // A placed clipped text (Ui::SpikeClipped) as Ui::WindowDrawing::DrawClipped draws it: the width in pixels
        // its code computed from x; a wider text shows from column cx − width.
        const int pixels = std::atoi(clipPixels.c_str());
        const int measured = cache.Measure(style.font, content.empty() ? std::string_view("0") : content).width;
        drawn = cache.DrawColumns(m_batch, x, y, content, style, pixels < measured ? measured - pixels : 0, pixels);
    }
    else if (box > 0)
    {
        // 0x467060's mode 2: centered in a box of `box` reference columns, brought to pixels as 0x554180's callers do
        // (box · W, MUL and SHR 9 or the unsigned division by 640), with the background over the whole box.
        const int pixels = static_cast<int>(Render::PixelsFromReferenceX(static_cast<std::uint32_t>(box), area));
        const int measured = cache.Measure(style.font, content.empty() ? std::string_view("0") : content).width;
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(pixels, measured);
        drawn = cache.DrawColumns(m_batch, x, y, content, style, -placed.textColumn, placed.width);
    }
    else if (const int clip = GetAttribute<int>("clip", 0); clip > 0)
    {
        // 0x467060's mode 1 with a width: the box of `clip` reference columns from x; a wider text shows from column
        // cx − width.
        const int pixels = static_cast<int>(Render::PixelsFromReferenceX(static_cast<std::uint32_t>(clip), area));
        const int measured = cache.Measure(style.font, content.empty() ? std::string_view("0") : content).width;
        drawn = cache.DrawColumns(m_batch, x, y, content, style, pixels < measured ? measured - pixels : 0, pixels);
    }
    else if (align == "center")
    {
        // 0x623690: centered at x, half the width brought to reference units.
        drawn = cache.Draw(m_batch, Render::Text::CenteredAt(x, cache.Measure(style.font, content), area), y, content,
                           style);
    }
    else
    {
        drawn = cache.Draw(m_batch, x, y, content, style);
    }
    if (!drawn.HasValue())
        std::fprintf(stderr, "[rmlui-spike] mu-text: %s\n", drawn.Error().c_str());
    m_geometry.Render(*this, m_batch);
}

void MuText::DrawAsTheDrawer(Render::Text::TextCache& cache, Core::Log& log, int x, int y, std::string_view content,
                             const Render::Text::TextStyle& style)
{
    Render::Frame::TextCacheDrawer drawer(cache, m_batch, log);
    if (const Rml::String inColumns = GetAttribute<Rml::String>("columns", ""); !inColumns.empty())
    {
        int first = 0;
        int count = 0;
        if (std::sscanf(inColumns.c_str(), "%d %d", &first, &count) == 2)
            drawer.DrawColumns(x, y, content, style, first, count);
        return;
    }
    if (!GetAttribute<Rml::String>("clip-left", "").empty())
    {
        drawer.DrawClippedAtLeft(x, y, content, style);
        return;
    }
    if (const Rml::String boxed = GetAttribute<Rml::String>("boxed", ""); !boxed.empty())
    {
        int pixelX = 0;
        int pixelY = 0;
        Render::Text::BoxShape shape;
        unsigned prefixColor = 0;
        int clampY = 0;
        if (std::sscanf(boxed.c_str(), "%d %d %d %d %d %x %d", &pixelX, &pixelY, &shape.width, &shape.rows,
                        &shape.prefixColumns, &prefixColor, &clampY) == 7)
        {
            shape.prefixColor = Render::PackedColor{prefixColor};
            drawer.DrawBoxed(pixelX, pixelY, content, style, shape, clampY != 0);
        }
        return;
    }
    if (const Rml::String atPixels = GetAttribute<Rml::String>("pixels", ""); !atPixels.empty())
    {
        int pixelX = 0;
        int pixelY = 0;
        int first = 0;
        int columns = 0;
        if (std::sscanf(atPixels.c_str(), "%d %d %d %d", &pixelX, &pixelY, &first, &columns) == 4)
            drawer.DrawColumnsAtPixels(pixelX, pixelY, content, style, first, columns);
        return;
    }
    drawer.Draw(x, y, content, style);
}

MuRect::MuRect(const Rml::String& name) : Rml::Element(name) {}

void MuRect::OnRender()
{
    BeginOnTheCanvas(m_batch, *this);
    const Rml::String mode = GetAttribute<Rml::String>("mode", "alpha");
    m_batch.SetBlend(mode == "opaque" ? Render::BlendMode::Opaque
                                      : (mode == "additive" ? Render::BlendMode::Additive : Render::BlendMode::Alpha));
    m_batch.SetColor(ColorOf(GetAttribute<Rml::String>("color", ""), Render::Color{}));
    m_batch.ColorQuad(Reference(*this, Rml::PropertyId::Left), Reference(*this, Rml::PropertyId::Top),
                      Reference(*this, Rml::PropertyId::Width, false),
                      Reference(*this, Rml::PropertyId::Height, false));
    m_geometry.Render(*this, m_batch);
}

void RegisterMuText()
{
    static Rml::ElementInstancerGeneric<MuText> text;
    static Rml::ElementInstancerGeneric<MuRect> rect;
    Rml::Factory::RegisterElementInstancer("mu-text", &text);
    Rml::Factory::RegisterElementInstancer("mu-rect", &rect);
}
} // namespace Client::App::Spike
