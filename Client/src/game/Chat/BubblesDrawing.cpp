#include "Chat/BubblesDrawing.h"
#include "Chat/BubblesView.h"

#include "Chat/ChatBubbleDraw.h"
#include "Core/Windows1252BestFit.h"
#include "Kernel/ShopTitles.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"

#include <string>
#include <string_view>
#include <utility>

namespace Client::Chat
{
namespace
{
using Render::Text::FontKind;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// The view's texts are decoded Windows-1252, which encodes back byte for byte.
std::string Bytes(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string{});
}

// 0x556417..0x556544: the text 1104 in its own colour and the title, with what is left of the width.
void DrawTheShopHeader(const BubbleView& bubble, const BubbleShopView& shop, Render::Frame::ITextDrawer& text)
{
    const Kernel::ShopSignRowColors header = Kernel::ShopSignColorsOfKind(shop.headerKind, shop.chosen);
    const Kernel::ShopSignRowColors name = Kernel::ShopSignColorsOfKind(shop.nameKind, shop.chosen);
    const Render::Text::TextStyle style{.font = FontKind::Bold,
                                        .colors = {.text = name.text, .background = name.background}};
    text.DrawBoxed(bubble.left, shop.top, Bytes(shop.header), style,
                   Render::Text::BoxShape{.width = shop.headerWidth,
                                          .rows = shop.rows,
                                          .prefixColumns = shop.headerWidth,
                                          .prefixColor = header.text},
                   shop.clampY);
    text.DrawBoxed(bubble.left + shop.headerWidth, shop.top, Bytes(shop.title), style,
                   Render::Text::BoxShape{.width = bubble.width - shop.headerWidth,
                                          .rows = shop.rows,
                                          .prefixColumns = 0,
                                          .prefixColor = header.text},
                   shop.clampY);
}

void DrawTheLine(const BubbleView& bubble, const BubbleLineView& line, Render::Frame::ITextDrawer& text)
{
    Render::Text::TextColors colors{.text = BubbleTextColor(line.textKind),
                                    .background = BubbleBackgroundColor(line.backgroundKind)};
    if (line.swapped)
        std::swap(colors.text, colors.background);
    text.DrawBoxed(bubble.left, line.top, Bytes(line.text),
                   Render::Text::TextStyle{.font = FontKind::Normal, .colors = colors},
                   Render::Text::BoxShape{.width = bubble.width,
                                          .rows = line.rows,
                                          .prefixColumns = line.prefixColumns,
                                          .prefixColor = BubblePrefixColor(line.prefixKind)},
                   line.clampY);
}
} // namespace

void DrawBubblesView(const BubblesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    for (const BubbleView& bubble : view.bubbles)
    {
        // 0x55627a..0x556291: 0x620a00(1) and glColor3f(1, 1, 1).
        sprites.SetBlend(Render::BlendMode::Alpha);
        sprites.SetColor(White);
        if (bubble.shop)
            DrawTheShopHeader(bubble, *bubble.shop, text);
        for (const BubbleLineView& line : bubble.lines)
            DrawTheLine(bubble, line, text);
    }
}
} // namespace Client::Chat
