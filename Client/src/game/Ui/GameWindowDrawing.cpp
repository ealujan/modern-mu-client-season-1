#include "Ui/GameWindowDrawing.h"

#include "Core/PixelSize.h"
#include "Kernel/HudState.h"
#include "Math/X87.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/CanvasTransform.h"
#include "Render/SpikeRecorder.h"
#include "Render/SpriteBatch.h"
#include "Render/UiImage.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/HudPrimitives.h"
#include "Ui/SpikeSwitch.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui::WindowDrawing
{
namespace
{
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// Interface\Item_Back01.jpg, Item_Back02.jpg and exit_01.jpg (0x61ae60).
constexpr std::uint16_t WindowTopSlot = 0x104;
constexpr std::uint16_t WindowBottomSlot = 0x105;
constexpr std::uint16_t CloseSlot = 0x118;
// 0x5ee220: 190 × 256 on top (0x6b8840 the sum) and 190 × 177 below.
constexpr float WindowWidth = 190.0f;
constexpr float WindowTopHeight = 256.0f;
constexpr float WindowBottomHeight = 177.0f;
constexpr float WindowDu = 0.7421875f;
constexpr float WindowBottomDv = 0.69140625f;
// The close button: 25 (0x6b8808) and 395 (0x6b8804) from the corner, 24 (0x6b8800) a side, and the help 13 higher.
constexpr double CloseLeft = 25.0;
constexpr double CloseTop = 395.0;
constexpr float CloseSize = 24.0f;
constexpr float CloseUv = 0.75f;
constexpr std::int32_t HelpAbove = 0xd;
// 0x6c8e5c and 0x6c8e64 of the close button's help (0x5f1296, 0x40a861).
constexpr Render::Text::TextColors CloseHelpColors{.text = Render::PackedColor{0xffffffffu},
                                                   .background = Render::PackedColor{0xff000000u}};
// 0x5f0cd6..0x5f0cef: the title box's width, 120 · W / 640 unsigned.
constexpr std::uint32_t TitleBoxDesignWidth = 120;

using Math::F32;
using Math::Truncate;
using Render::Color;

// What 0x554180 and 0x5542f0 measure after drawing: GetTextExtentPoint32 with the DC's font, the width clipped to
// `limit` if positive and smaller, and both scaled to 640 × 480 (fdiv by rx and ry and _ftol).
void KeepTheMeasure(Ui::GameHudContext& context, std::string_view text, std::int32_t limit)
{
    Kernel::HudState& hud = context.hud;
    const Render::Text::TextExtent extent = context.text.Measure(hud.dcFont, text);
    std::int32_t width = extent.width;
    if (limit > 0 && width > limit)
        width = limit;
    const Core::PixelSize screen = context.sprites.Screen();
    hud.arrowsTextWidth = Render::Text::DesignX(width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
}

// Spike: the canvas a front-end piece is drawn on, by the name the documents give it (SpikePiece::canvas).
std::string CanvasNameOf(const Render::CanvasTransform& canvas)
{
    static constexpr std::array<std::string_view, 6> Names{"stretch", "left", "center", "right", "projected", "scene"};
    std::string name(Names[static_cast<std::size_t>(canvas.canvas)]);
    if (canvas.magnification != 1.0f)
        name += " grown";
    return name;
}

// Spike: in a window with its own canvases, the new piece takes the active one.
void NameTheCanvas(const Render::SpriteBatch& sprites, Ui::SpikeWindow& window)
{
    if (window.ownCanvases && !window.pieces.empty())
        window.pieces.back().canvas = CanvasNameOf(sprites.ActiveCanvas());
}

// Spike: a text the recorded window would draw, with that font and those colors and the glColor.
bool RecordLine(Render::SpriteBatch& sprites, Render::Text::FontKind font, const Render::Text::TextColors& colors,
                std::string_view text)
{
    Ui::SpikeWindow* window = Ui::SpikeRecording();
    if (window == nullptr)
        return false;
    const Color tint = sprites.CurrentColor();
    const Ui::SpikePlacement place = std::exchange(Ui::SpikePlacementNow(), Ui::SpikePlacement{});
    std::vector<Ui::SpikeLine> ordered;
    std::vector<Ui::SpikeLine>& lines = window->ordered ? ordered : window->texts;
    lines.push_back(Ui::SpikeLine{.field = Ui::SpikeTakeName(),
                                  .text = std::string(text),
                                  .font = static_cast<std::uint8_t>(font),
                                  .color = Render::BitsOf(colors.text),
                                  .background = Render::BitsOf(colors.background),
                                  .tint = {tint.red, tint.green, tint.blue, tint.alpha},
                                  .blend = static_cast<std::uint8_t>(sprites.Blend()),
                                  .placement = place.placement,
                                  .x = place.x,
                                  .y = place.y,
                                  .box = place.box,
                                  .first = place.first,
                                  .shape = place.shape});
    if (window->ordered)
    {
        Ui::SpikePiece& piece = window->pieces.emplace_back();
        piece.kind = Ui::SpikeTextPiece;
        piece.line = std::move(ordered.front());
        NameTheCanvas(sprites, *window);
    }
    return true;
}

// Spike: a text the recorded window would draw, with the DC's font and colors and the glColor.
bool RecordText(Ui::GameHudContext& context, std::string_view text)
{
    return RecordLine(context.sprites, context.hud.dcFont, context.hud.textColors, text);
}

// Spike: in an ordered window, a picture with its place from the window's corner, its UVs, glColor and blend.
bool RecordPicture(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height,
                   std::array<float, 4> uv, std::uint8_t shape = Ui::SpikeShapePlain, float angle = 0.0f)
{
    Ui::SpikeWindow* window = Ui::SpikeRecording();
    if (window == nullptr || !window->ordered)
        return false;
    static_cast<void>(Ui::SpikeTakeName());
    const Color tint = sprites.CurrentColor();
    Ui::SpikePiece& piece = window->pieces.emplace_back();
    piece.kind = Ui::SpikePicturePiece;
    piece.rect = {.left = F32(static_cast<double>(x) - static_cast<double>(window->x)),
                  .top = F32(static_cast<double>(y) - static_cast<double>(window->y)),
                  .width = width,
                  .height = height,
                  .tint = {tint.red, tint.green, tint.blue, tint.alpha},
                  .blend = static_cast<std::uint8_t>(sprites.Blend()),
                  .alphaTest = sprites.AlphaTestOn()};
    piece.slot = slot;
    piece.uv = uv;
    piece.shape = shape;
    piece.angle = angle;
    NameTheCanvas(sprites, *window);
    return true;
}

// fild of the mouse against the float box: left ≤ x < left + side, with the sum on the x87.
bool MouseInSquare(const Ui::Point mouse, float left, float top, float size)
{
    const auto x = static_cast<double>(mouse.x);
    const auto y = static_cast<double>(mouse.y);
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(size) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(size);
}
} // namespace

SpikeScope::SpikeScope(Render::SpriteBatch& sprites, std::string_view document, std::uint8_t layer, std::int32_t x,
                       std::int32_t y, bool ordered)
{
    if (!Ui::SpikeShows(document))
        return;
    Ui::SpikeWindow& window = Ui::SpikeWindowNow(layer);
    window = Ui::SpikeWindow{};
    window.x = x;
    window.y = y;
    window.ordered = ordered;
    window.sprites = &sprites;
    Ui::SpikeRecording() = &window;
    Ui::SpikeLayerNow() = layer;
    Ui::SpikeFieldNow().clear();
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    sprites.Mark(layer);
    m_on = true;
}

SpikeScope::~SpikeScope()
{
    if (!m_on)
        return;
    Ui::SpikeRecording() = nullptr;
    Ui::SpikeLayerNow() = 0;
    Ui::SpikeFieldNow().clear();
}

namespace
{
// Spike: what the front end's windows draw with the batch and its text drawer, as pieces of the window being recorded.
class FrontEndRecorder final : public Render::ISpikeRecorder
{
public:
    [[nodiscard]] bool Quad(Render::SpriteBatch& sprites, const Render::OriginalQuad& quad) override
    {
        // As OrderedQuad: a quad that scales only its size or only its place has no shape in the documents.
        const bool pixels = !quad.scaleSize && !quad.scalePosition;
        if (!(quad.scaleSize && quad.scalePosition) && !pixels)
            return false;
        if (!RecordPicture(sprites, quad.slot.value, quad.x, quad.y, quad.width, quad.height,
                           {quad.u, quad.v, quad.du, quad.dv}, pixels ? Ui::SpikeShapePixels : Ui::SpikeShapePlain))
            return false;
        // 0x621b60 with alpha: white with that alpha on each vertex (SpriteBatch::Quad).
        if (quad.alpha > 0.0f)
            Ui::SpikeRecording()->pieces.back().rect.tint = {1.0f, 1.0f, 1.0f, std::min(quad.alpha, 1.0f)};
        return true;
    }

    [[nodiscard]] bool Image(Render::SpriteBatch& sprites, const Render::UiImage& image) override
    {
        if (!RecordPicture(sprites, image.slot ? image.slot->value : 0, static_cast<float>(image.x),
                           static_cast<float>(image.y), static_cast<float>(image.width),
                           static_cast<float>(image.height), {0.0f, 0.0f, 1.0f, 1.0f}, Ui::SpikeShapeUiImage))
            return false;
        Ui::SpikeRecording()->pieces.back().image = image;
        return true;
    }

    [[nodiscard]] bool Text(Render::SpriteBatch& sprites, const Render::SpikeTextDraw& text) override
    {
        switch (text.call)
        {
        case Render::SpikeTextCall::Draw:
            return RecordTheOrderedText(sprites, text.style.font, text.style.colors, text.x, text.y, text.text);
        case Render::SpikeTextCall::ClippedAtLeft:
            return RecordTheOrderedClippedAtLeft(sprites, text.style, text.x, text.y, text.text);
        case Render::SpikeTextCall::Columns:
            return RecordTheOrderedTextColumns(sprites, text.style, text.x, text.y, text.text, text.firstColumn,
                                               text.columns);
        case Render::SpikeTextCall::ColumnsAtPixels:
            return RecordTheOrderedColumns(sprites, text.style, text.x, text.y, text.text, text.firstColumn,
                                           text.columns);
        case Render::SpikeTextCall::Boxed:
            return RecordTheOrderedBoxed(sprites, text.style, text.x, text.y, text.text, text.box, text.clampY);
        }
        return false;
    }
};

FrontEndRecorder& TheFrontEndRecorder()
{
    static FrontEndRecorder recorder;
    return recorder;
}
} // namespace

void PaintTheSceneBlackForTheSpike(Render::SpriteBatch& sprites)
{
    if (!Ui::SpikeStill())
        return;
    const Render::CanvasTransform previous = sprites.ActiveCanvas();
    const Color color = sprites.CurrentColor();
    const Render::BlendMode before = sprites.Blend();
    const bool alphaTest = sprites.AlphaTestOn();
    sprites.SetCanvas(Render::CanvasTransform{.screen = sprites.PixelScreen(), .area = sprites.PixelScreen()});
    sprites.SetBlend(Render::BlendMode::Opaque);
    sprites.SetColor(Color{0.0f, 0.0f, 0.0f, 1.0f});
    sprites.ColorQuad(0.0f, 0.0f, 640.0f, 480.0f);
    sprites.SetCanvas(previous);
    sprites.SetColor(color);
    if (before == Render::BlendMode::Alpha && !alphaTest)
        sprites.SetBlendWithoutAlphaTest();
    else
        sprites.SetBlend(before);
}

FrontEndSpikeScope::FrontEndSpikeScope(Render::SpriteBatch& sprites, std::uint8_t index)
    : m_sprites(sprites),
      m_scope(sprites, "front-end", static_cast<std::uint8_t>(Ui::SpikeFrontEndLayer + index), 0, 0, true)
{
    if (index >= Ui::SpikeFrontEndLayers || Ui::SpikeRecording() == nullptr)
        return;
    Ui::SpikeRecording()->ownCanvases = true;
    m_previous = sprites.SpikeRecorder();
    m_dropping = sprites.SpikeAuditDropping();
    sprites.SpikeRecordInto(&TheFrontEndRecorder());
    // MURET_SPIKE_AUDIT: what the port still draws in the stage is dropped, as in the game's 2D pass.
    static const bool audit = std::getenv("MURET_SPIKE_AUDIT") != nullptr;
    sprites.SpikeAuditDrop(audit);
    m_on = true;
}

FrontEndSpikeScope::~FrontEndSpikeScope()
{
    if (!m_on)
        return;
    m_sprites.SpikeRecordInto(m_previous);
    m_sprites.SpikeAuditDrop(m_dropping);
}

void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float du,
          float dv)
{
    if (RecordPicture(sprites, slot, x, y, width, height, {0.0f, 0.0f, du, dv}))
        return;
    if (Ui::SpikeWindow* window = Ui::SpikeRecording(); window != nullptr)
    {
        const Color tint = sprites.CurrentColor();
        window->quads.push_back(Ui::SpikeQuad{.field = Ui::SpikeTakeName(),
                                              .slot = slot,
                                              .blend = static_cast<std::uint8_t>(sprites.Blend()),
                                              .tint = {tint.red, tint.green, tint.blue, tint.alpha}});
        return;
    }
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, 0.0f, 0.0f, du, dv));
}

void ColorQuad(Render::SpriteBatch& sprites, float x, float y, float width, float height)
{
    if (Ui::SpikeWindow* window = Ui::SpikeRecording(); window != nullptr)
    {
        // Spike: the document draws it from the window's corner.
        const Color tint = sprites.CurrentColor();
        const Ui::SpikeRect rect{.left = F32(static_cast<double>(x) - static_cast<double>(window->x)),
                                 .top = F32(static_cast<double>(y) - static_cast<double>(window->y)),
                                 .width = width,
                                 .height = height,
                                 .tint = {tint.red, tint.green, tint.blue, tint.alpha},
                                 .blend = static_cast<std::uint8_t>(sprites.Blend())};
        if (window->ordered)
        {
            Ui::SpikePiece& piece = window->pieces.emplace_back();
            piece.kind = Ui::SpikeBoxPiece;
            piece.rect = rect;
            NameTheCanvas(sprites, *window);
        }
        else
            window->rects.push_back(rect);
        // The state the box leaves behind (no texture, no alpha test), for what the port still draws after it.
        sprites.DisableTextureAndAlphaTest();
        return;
    }
    sprites.ColorQuad(x, y, width, height);
}

void OrderedQuad(Render::SpriteBatch& sprites, const Render::OriginalQuad& quad)
{
    // A quad that scales only its size or only its place has no shape in the documents: the port draws it.
    const bool pixels = !quad.scaleSize && !quad.scalePosition;
    if ((quad.scaleSize && quad.scalePosition) || pixels)
        if (RecordPicture(sprites, quad.slot.value, quad.x, quad.y, quad.width, quad.height,
                          {quad.u, quad.v, quad.du, quad.dv}, pixels ? Ui::SpikeShapePixels : Ui::SpikeShapePlain))
            return;
    sprites.Quad(quad);
}

void OrderedRotatedQuad(Render::SpriteBatch& sprites, Render::TextureSlot slot, float x, float y, float width,
                        float height, float degrees)
{
    if (!RecordPicture(sprites, slot.value, x, y, width, height, {0.0f, 0.0f, 1.0f, 1.0f}, Ui::SpikeShapeRotated,
                       degrees))
        sprites.RotatedQuad(slot, x, y, width, height, degrees);
}

void OrderedColorQuad(Render::SpriteBatch& sprites, float x, float y, float width, float height)
{
    if (Ui::SpikeOrdered())
        ColorQuad(sprites, x, y, width, height);
    else
        sprites.ColorQuad(x, y, width, height);
}

bool RecordTheOrderedText(Render::SpriteBatch& sprites, Render::Text::FontKind font,
                          const Render::Text::TextColors& colors, std::int32_t x, std::int32_t y, std::string_view text)
{
    if (!Ui::SpikeOrdered())
        return false;
    Ui::SpikePlaceUnlessPlaced(x, y, Ui::SpikeFromLeft);
    static_cast<void>(RecordLine(sprites, font, colors, text));
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    return true;
}

bool RecordTheOrderedClippedAtLeft(Render::SpriteBatch& sprites, const Render::Text::TextStyle& style, std::int32_t x,
                                   std::int32_t y, std::string_view text)
{
    if (!Ui::SpikeOrdered())
        return false;
    Ui::SpikePlace(x, y, Ui::SpikeClippedAtLeft);
    static_cast<void>(RecordLine(sprites, style.font, style.colors, text));
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    return true;
}

bool RecordTheOrderedColumns(Render::SpriteBatch& sprites, const Render::Text::TextStyle& style, std::int32_t pixelX,
                             std::int32_t pixelY, std::string_view text, std::int32_t firstColumn, std::int32_t columns)
{
    if (!Ui::SpikeOrdered())
        return false;
    Ui::SpikePlacementNow() = Ui::SpikePlacement{
        .placement = Ui::SpikeAtPixels, .x = pixelX, .y = pixelY, .box = columns, .first = firstColumn, .shape = {}};
    static_cast<void>(RecordLine(sprites, style.font, style.colors, text));
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    return true;
}

bool RecordTheOrderedTextColumns(Render::SpriteBatch& sprites, const Render::Text::TextStyle& style, std::int32_t x,
                                 std::int32_t y, std::string_view text, std::int32_t firstColumn, std::int32_t columns)
{
    if (!Ui::SpikeOrdered())
        return false;
    Ui::SpikePlace(x, y, Ui::SpikeColumns, columns);
    Ui::SpikePlacementNow().first = firstColumn;
    static_cast<void>(RecordLine(sprites, style.font, style.colors, text));
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    return true;
}

bool RecordTheOrderedBoxed(Render::SpriteBatch& sprites, const Render::Text::TextStyle& style, std::int32_t pixelX,
                           std::int32_t pixelY, std::string_view text, const Render::Text::BoxShape& box, bool clampY)
{
    if (!Ui::SpikeOrdered())
        return false;
    Ui::SpikePlacementNow() =
        Ui::SpikePlacement{.placement = Ui::SpikeBoxed,
                           .x = 0,
                           .y = 0,
                           .box = 0,
                           .first = 0,
                           .shape = std::format("{} {} {} {} {} {:08x} {}", pixelX, pixelY, box.width, box.rows,
                                                box.prefixColumns, Render::BitsOf(box.prefixColor), clampY ? 1 : 0)};
    static_cast<void>(RecordLine(sprites, style.font, style.colors, text));
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    return true;
}

void DrawTheFrame(Render::SpriteBatch& sprites, float x, float y, float width, float height, bool filled)
{
    // 0x471532..0x47155e: the glColor4ub(0x92, 0x90, 0x8d, 0xc8) box and 0x459ec0.
    constexpr Render::Color FrameFill{
        .red = 146.0f / 255.0f, .green = 144.0f / 255.0f, .blue = 141.0f / 255.0f, .alpha = 200.0f / 255.0f};
    // Spike: in a recorded window, its sides take the caller's name with "_top", "_bottom", "_left" and "_right" (the
    // fill goes with the color boxes); without a name, the port draws it.
    const std::string name = Ui::SpikeRecording() != nullptr ? Ui::SpikeTakeName() : std::string();
    const bool ordered = Ui::SpikeOrdered();
    const bool record = !name.empty() && !ordered;
    if (filled)
    {
        sprites.SetColor(FrameFill);
        if (record || ordered)
            ColorQuad(sprites, x, y, width, height);
        else
            sprites.ColorQuad(x, y, width, height);
        sprites.SetColor(White);
        sprites.EnableTexture();
    }
    constexpr std::uint16_t FrameRowSlot = 0x117;
    constexpr std::uint16_t FrameSideSlot = 0x104;
    constexpr float FrameLine = 2.0f;
    constexpr float FrameRowU = 0.0390625f;
    constexpr float FrameRowV = 0.3125f;
    constexpr float FrameRowDu = 0.6640625f;
    constexpr float FrameRowDv = 0.125f;
    constexpr float FrameSideU = 0.00390625f;
    constexpr float FrameSideV = 0.3125f;
    constexpr float FrameSideDu = 0.0078125f;
    constexpr float FrameSideDv = 0.48828125f;
    const auto quad = [&sprites, record](std::uint16_t slot, float left, float top, float w, float h, float u, float v,
                                         float du, float dv)
    {
        if (RecordPicture(sprites, slot, left, top, w, h, {u, v, du, dv}))
            return;
        if (Ui::SpikeWindow* window = Ui::SpikeRecording(); record && window != nullptr)
        {
            const Color tint = sprites.CurrentColor();
            window->quads.push_back(Ui::SpikeQuad{.field = Ui::SpikeTakeName(),
                                                  .slot = slot,
                                                  .blend = static_cast<std::uint8_t>(sprites.Blend()),
                                                  .tint = {tint.red, tint.green, tint.blue, tint.alpha}});
            return;
        }
        sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, left, top, w, h, u, v, du, dv));
    };
    const auto side = [&name, record](std::string_view which)
    {
        if (record)
            Ui::SpikeName(name + std::string(which));
    };
    const auto f32 = [](double value) { return static_cast<float>(value); };
    side("_top");
    quad(FrameRowSlot, x, y, width, FrameLine, FrameRowU, FrameRowV, FrameRowDu, FrameRowDv);
    side("_bottom");
    quad(FrameRowSlot, x, f32(static_cast<double>(y) + static_cast<double>(height)),
         f32(static_cast<double>(width) + 1.0), FrameLine, FrameRowU, FrameRowV, FrameRowDu, FrameRowDv);
    side("_left");
    quad(FrameSideSlot, x, y, FrameLine, height, FrameSideU, FrameSideV, FrameSideDu, FrameSideDv);
    side("_right");
    quad(FrameSideSlot, f32(static_cast<double>(x) + static_cast<double>(width)), y, FrameLine, height, FrameSideU,
         FrameSideV, FrameSideDu, FrameSideDv);
}

void DrawTheWindowBack(Render::SpriteBatch& sprites, std::int32_t x, std::int32_t y)
{
    // Spike: the recorded window's document draws its back.
    if (Ui::SpikeRecording() != nullptr)
        return;
    const auto left = static_cast<float>(x);
    const auto top = static_cast<float>(y);
    Quad(sprites, WindowTopSlot, left, top, WindowWidth, WindowTopHeight, WindowDu, 1.0f);
    Quad(sprites, WindowBottomSlot, left, F32(static_cast<double>(top) + static_cast<double>(WindowTopHeight)),
         WindowWidth, WindowBottomHeight, WindowDu, WindowBottomDv);
}

void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font)
{
    context.hud.dcFont = font;
}

void DrawTextWithoutMeasure(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    const Kernel::HudState& hud = context.hud;
    if (!text.empty())
        Ui::SpikePlaceUnlessPlaced(x, y, Ui::SpikeFromLeft);
    if (!text.empty() && !RecordText(context, text))
        context.text.Draw(x, y, text, Render::Text::TextStyle{.font = hud.dcFont, .colors = hud.textColors});
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
}

void DrawText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    DrawTextWithoutMeasure(context, x, y, text);
    KeepTheMeasure(context, text, 0);
}

std::int32_t BoxWidth(const Ui::GameHudContext& context, std::uint32_t designWidth)
{
    return static_cast<std::int32_t>(Render::PixelsFromReferenceX(designWidth, context.sprites.Screen()));
}

void DrawInBoxWithoutMeasure(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                             std::int32_t box)
{
    const Kernel::HudState& hud = context.hud;
    // 0x465950 with a text or with a box. 0x467060 in mode 2 (0x46711b..0x467132): the box of
    // cx + 2 · ((box − cx) / 2) columns from _ftol(x · rx), with the whole background, and the text shifted (box − cx)
    // / 2.
    if (!text.empty() || box != 0)
        Ui::SpikePlaceUnlessPlaced(x, y, Ui::SpikeInBox, box);
    if ((!text.empty() || box != 0) && !RecordText(context, text))
    {
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, hud.dcFont, text, box);
        context.text.DrawColumns(x, y, text, Render::Text::TextStyle{.font = hud.dcFont, .colors = hud.textColors},
                                 -placed.textColumn, placed.width);
    }
}

void DrawInBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, std::int32_t box)
{
    DrawInBoxWithoutMeasure(context, x, y, text, box);
    KeepTheMeasure(context, text, box);
}

void DrawInBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
               std::uint32_t designWidth)
{
    DrawInBox(context, x, y, text, BoxWidth(context, designWidth));
}

void DrawClipped(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, std::int32_t width)
{
    DrawClippedWithoutMeasure(context, x, y, text, width);
    KeepTheMeasure(context, text, width);
}

void DrawClippedWithoutMeasure(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                               std::int32_t width)
{
    const Kernel::HudState& hud = context.hud;
    const Render::Text::TextStyle style{.font = hud.dcFont, .colors = hud.textColors};
    if (width > 0)
        Ui::SpikePlaceUnlessPlaced(x, y, Ui::SpikeClipped, width);
    else if (!text.empty())
        Ui::SpikePlaceUnlessPlaced(x, y, Ui::SpikeFromLeft);
    const bool recorded = RecordText(context, text);
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
    if (!recorded && width <= 0)
    {
        if (!text.empty())
            context.text.Draw(x, y, text, style);
    }
    else if (Ui::SpikeRecording() == nullptr)
    {
        // The cx of GetTextExtentPoint32A in 0x467060: an empty text measures "0" (0x4670ba..0x4670d0).
        const std::int32_t measured =
            context.text.Measure(hud.dcFont, text.empty() ? std::string_view("0") : text).width;
        context.text.DrawColumns(x, y, text, style, width < measured ? measured - width : 0, width);
    }
}

void DrawTitle(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    DrawInBox(context, x, y, text, BoxWidth(context, TitleBoxDesignWidth));
}

void DrawCenteredText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    Ui::SpikePlace(x, y, Ui::SpikeCentered);
    const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
    DrawText(context, Render::Text::CenteredAt(x, extent, context.sprites.Screen()), y, text);
    Ui::SpikePlacementNow() = Ui::SpikePlacement{};
}

bool DrawTheCloseButton(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetColor(White);
    const float left = F32(static_cast<double>(x) + CloseLeft);
    const float top = F32(static_cast<double>(y) + CloseTop);
    if (Ui::SpikeRecording() != nullptr)
        Ui::SpikeName("close");
    Quad(sprites, CloseSlot, left, top, CloseSize, CloseSize, CloseUv, CloseUv);
    return MouseInSquare(context.mouse, left, top, CloseSize);
}

void DrawTheCloseHelp(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view help)
{
    const float left = F32(static_cast<double>(x) + CloseLeft);
    const float top = F32(static_cast<double>(y) + CloseTop);
    SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors = CloseHelpColors;
    if (Ui::SpikeWindow* window = Ui::SpikeRecording(); window != nullptr)
    {
        // Ui::DrawHelp's effects: white, the texture on and the blend it found, with that blend's alpha test.
        window->helps.push_back(Ui::SpikeHelp{.layer = Ui::SpikeLayerNow(),
                                              .x = Truncate(static_cast<double>(left)),
                                              .y = Truncate(static_cast<double>(top)) - HelpAbove,
                                              .text = std::string(help)});
        context.sprites.SetColor(White);
        context.sprites.SetBlend(context.sprites.Blend());
    }
    else
        Ui::DrawHelp(context.sprites, context.text, Truncate(static_cast<double>(left)),
                     Truncate(static_cast<double>(top)) - HelpAbove, help);
    // 0x554340 selects the normal font, which stays in the DC, and leaves the text white on a transparent background.
    SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
}

void SetWarningColor(Render::SpriteBatch& sprites, const Kernel::ItemState& item)
{
    switch (item.warning)
    {
    case 0:
        sprites.SetColor(White);
        return;
    case 1:
        sprites.SetColor(Color{0.8f, 0.8f, 0.8f, 1.0f});
        return;
    case 2:
        sprites.SetColor(Color{0.6f, 0.7f, 1.0f, 1.0f});
        return;
    case 3:
    case 99:
        sprites.SetColor(Color{1.0f, 0.2f, 0.1f, 1.0f});
        return;
    case 4:
        sprites.SetColor(Color{0.5f, 1.0f, 0.6f, 1.0f});
        return;
    case 5:
        sprites.SetColor(Color{0.8f, 0.7f, 0.0f, 1.0f});
        return;
    case 6:
        sprites.SetColor(Color{0.8f, 0.5f, 0.0f, 1.0f});
        return;
    case 7:
        sprites.SetColor(Color{0.8f, 0.3f, 0.3f, 1.0f});
        return;
    case 8:
        sprites.SetColor(Color{1.0f, 0.0f, 0.0f, 1.0f});
        return;
    default:
        return;
    }
}

void DrawTheGridBoxes(Render::SpriteBatch& sprites, float x, float y, std::span<const Kernel::ItemState> cells,
                      std::size_t columns, std::size_t rows)
{
    for (std::size_t row = 0; row < rows; ++row)
    {
        const float top = F32(static_cast<double>(static_cast<float>(row * 20)) + static_cast<double>(y));
        for (std::size_t column = 0; column < columns; ++column)
        {
            const float left = F32(static_cast<double>(static_cast<float>(column * 20)) + static_cast<double>(x));
            const Kernel::ItemState& item = cells[row * columns + column];
            SetWarningColor(sprites, item);
            if (Ui::SpikeWindow* window = Ui::SpikeRecording(); window != nullptr)
            {
                const Color tint = sprites.CurrentColor();
                window->cells.push_back(Ui::SpikeCell{
                    .left = F32(static_cast<double>(left) - static_cast<double>(window->x)),
                    .top = F32(static_cast<double>(top) - static_cast<double>(window->y)),
                    .filled = item.id != Kernel::EmptyOwnItemId,
                    .tint = {tint.red, tint.green, tint.blue, tint.alpha}});
                continue;
            }
            if (item.id == Kernel::EmptyOwnItemId)
                Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
            else
                Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        }
    }
}

bool MouseInSquare(const Ui::GameHudContext& context, float left, float top, float size)
{
    const auto x = static_cast<double>(static_cast<float>(context.mouse.x));
    const auto y = static_cast<double>(static_cast<float>(context.mouse.y));
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(size) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(size);
}
} // namespace Client::Ui::WindowDrawing
