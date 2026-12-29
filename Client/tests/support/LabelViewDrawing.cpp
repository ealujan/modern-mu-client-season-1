#include "support/GaugeDrawing.h"
#include "support/LabelViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/WorldLabelsView.h"
#include "Render/BlendMode.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Tooltips/FloorItemNames.h"

#include <optional>
#include <string>
#include <string_view>

namespace Client::Tests
{
namespace
{
using Hud::LifeBarsView;
using Hud::LifeBarView;
using Hud::WorldNamesView;
using Hud::WorldTextsView;
using Hud::WorldTextView;
using Render::Text::FontKind;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

FontKind FontOf(bool bold)
{
    return bold ? FontKind::Bold : FontKind::Normal;
}

// The view's UTF-8 back in the bytes the fill decoded, which have every letter of the code page.
std::string BytesOf(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

// 0x554180 draws nothing for an empty text.
void DrawLine(Render::Frame::ITextDrawer& text, int x, int y, const std::string& line,
              const Render::Text::TextStyle& style)
{
    if (!line.empty())
        text.Draw(x, y, line, style);
}

// 0x623690: the world texts' and the monster's colors, centered on `x`.
void DrawCentered(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, int x, int y, std::string_view utf8,
                  FontKind font)
{
    const std::string line = BytesOf(utf8);
    const int left = Render::Text::CenteredAt(x, text.Measure(font, line), sprites.Screen());
    DrawLine(text, left, y, line, {.font = font, .colors = Hud::WorldTextColors});
}

void DrawNames(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, const WorldNamesView& view)
{
    // 0x5bbbc0 turns the blend off before the names.
    sprites.SetBlend(Render::BlendMode::Opaque);
    if (view.monster.shown)
    {
        sprites.SetColor(White);
        const Render::CanvasScope top(sprites, Render::Canvas::HudTop);
        DrawCentered(sprites, text, view.monster.center, MonsterNameTop, view.monster.text, FontOf(view.monster.bold));
    }
    for (const Tooltips::FloorNameView& name : view.floor)
    {
        sprites.SetColor(FloorNameTint(name.kind));
        DrawLine(text, name.left, name.top, BytesOf(name.text),
                 {.font = FontOf(name.bold), .colors = FloorNameColors(name.kind)});
    }
    sprites.SetColor(White);
}
} // namespace

Render::Color FloorNameTint(Tooltips::FloorNameKind kind)
{
    switch (kind)
    {
    case Tooltips::FloorNameKind::Gold:
        return {1.0f, 0.8f, 0.1f, 1.0f};
    case Tooltips::FloorNameKind::Archangel:
        return {1.0f, 0.1f, 1.0f, 1.0f};
    case Tooltips::FloorNameKind::Excellent:
        return {0.1f, 1.0f, 0.5f, 1.0f};
    case Tooltips::FloorNameKind::LevelZero:
        return {0.7f, 0.7f, 0.7f, 1.0f};
    case Tooltips::FloorNameKind::LowLevel:
        return {0.9f, 0.9f, 0.9f, 1.0f};
    case Tooltips::FloorNameKind::MiddleLevel:
        return {1.0f, 0.5f, 0.2f, 1.0f};
    case Tooltips::FloorNameKind::HighLevel:
        return {0.4f, 0.7f, 1.0f, 1.0f};
    case Tooltips::FloorNameKind::White:
    case Tooltips::FloorNameKind::SetItem:
        break;
    }
    return White;
}

Render::Text::TextColors FloorNameColors(Tooltips::FloorNameKind kind)
{
    constexpr Render::Text::TextColors Plain{.text = Render::PackedColor{0xffffffffu},
                                             .background = Render::PackedColor{0xff000000u}};
    constexpr Render::Text::TextColors Set{.text = Render::PackedColor{0xff00ff00u},
                                           .background = Render::PackedColor{0xffc83c3cu}};
    return kind == Tooltips::FloorNameKind::SetItem ? Set : Plain;
}

Hud::WorldLabelPorts DrawnFromTheViews(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    return {.showTheTexts =
                [&sprites, &text](const WorldTextsView& view)
            {
                for (const WorldTextView& each : view.texts)
                    DrawCentered(sprites, text, each.x, each.y, each.text, FontKind::Bold);
            },
            .showTheNames = [&sprites, &text](const WorldNamesView& view) { DrawNames(sprites, text, view); },
            .showTheLifeBars =
                [&sprites](const LifeBarsView& view)
            {
                // Each gauge leaves what the fill left: the fill's color and no blend.
                for (const LifeBarView& bar : view.bars)
                {
                    DrawGauge(sprites, bar.left, bar.top, Hud::LifeBarWidth, Hud::LifeBarHeight,
                              static_cast<float>(bar.fill), false, false);
                }
            }};
}
} // namespace Client::Tests
