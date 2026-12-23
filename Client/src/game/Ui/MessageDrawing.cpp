#include "Ui/MessageDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/MessageViews.h"

#include <string>
#include <string_view>
#include <utility>

namespace Client::Ui
{
namespace
{
using Render::PackedColor;

constexpr int NoticeCenter = 0x140;
constexpr PackedColor Black{0x96000000u};

// The view's UTF-8 given back as the game's Windows-1252 bytes.
std::string BytesOf(const std::string& utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

Render::Text::TextColors ColoursOf(const MessageLine& line)
{
    const std::string_view kind = line.kind;
    Render::Text::TextColors colours{.text = PackedColor{line.inheritedText},
                                     .background = PackedColor{line.inheritedBackground}};
    if (kind == "susurro")
        colours = {.text = PackedColor{0xff000000u}, .background = PackedColor{0x9632c8ffu}};
    else if (kind == "sistema")
        colours = {.text = PackedColor{0xffff9664u}, .background = Black};
    else if (kind == "error")
        colours = {.text = PackedColor{0xff001effu}, .background = Black};
    else if (kind == "charla")
        colours = {.text = PackedColor{0xffc8dce6u}, .background = Black};
    else if (kind == "grupo")
        colours = {.text = PackedColor{0xff000000u}, .background = PackedColor{0x96ffc800u}};
    else if (kind == "gremio")
        colours = {.text = PackedColor{0xff000000u}, .background = PackedColor{0xc896ff00u}};
    if (line.swapped)
        std::swap(colours.text, colours.background);
    return colours;
}

PackedColor NoticeColour(std::string_view kind)
{
    if (kind == HighlightedNotice)
        return PackedColor{0xffc8ff64u};
    return PackedColor{kind == LitNotice ? 0xff50c8ffu : 0x8050c8ffu};
}

void DrawTheNoticeLines(const MessagesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    for (const NoticeLine& notice : view.notices)
    {
        const std::string bytes = BytesOf(notice.text);
        const Render::Text::TextExtent extent = text.Measure(Render::Text::FontKind::Bold, bytes);
        const int x = Render::Text::CenteredAt(NoticeCenter, extent, sprites.Screen());
        text.Draw(x, notice.top, bytes,
                  Render::Text::TextStyle{
                      .font = Render::Text::FontKind::Bold,
                      .colors = {.text = NoticeColour(notice.kind), .background = PackedColor{0x80000000u}}});
    }
}
} // namespace

void DrawTheMessagesView(MessageLayer layer, const MessagesView& view, Render::SpriteBatch& sprites,
                         Render::Frame::ITextDrawer& text)
{
    if (layer == MessageLayer::Notices)
    {
        DrawTheNoticeLines(view, sprites, text);
        return;
    }
    for (const MessageLine& line : view.area)
        text.Draw(0, line.top, BytesOf(line.text),
                  Render::Text::TextStyle{.font = Render::Text::FontKind::Normal, .colors = ColoursOf(line)});
}
} // namespace Client::Ui
