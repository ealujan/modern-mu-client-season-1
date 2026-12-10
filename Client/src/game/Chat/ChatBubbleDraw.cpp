#include "Chat/ChatBubbleDraw.h"

#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/ScreenLayout.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Chat/ChatBubbles.h"
#include "Kernel/GameProjection.h"
#include "Render/Frame/ITextDrawer.h"
#include "Kernel/ShopTitles.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Chat/ChatRuntime.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/KitColors.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Chat
{
namespace
{
using Render::Text::FontKind;

// 0x5558e5
constexpr std::int32_t NameMargin = 3;
// 0x5559c5: the five measurements that return TRUE (the name, the two lines, the guild and the post).
constexpr std::int32_t MeasuredTexts = 5;
// 0x5a90a7: 60 (0x6b86cc) above the owner's top.
constexpr double AboveTheTop = 60.0;
// 0x5a90f2
constexpr std::int32_t RaisedBy = 0x24;
// 0x555b18: an owner with this bit of +0x7c has no bubble.
constexpr std::uint32_t HiddenBubbleFlag = 0x10000000;
// 0x555b4c: in the siege, the bit of +0x78 that lets only its side see it.
constexpr std::uint32_t SiegeSideFlag = 0x4000;
// 0x556327
constexpr int LargestFontStep = 0x20;
// 0x55635x: the DIB's columns, five boxes of 256 (0x6c7a84).
constexpr std::int32_t DibColumns = 5 * 256;
// 0x556600..0x556650: by +0x64.
constexpr std::array<Render::PackedColor, 6> NameColors{
    Render::PackedColor{0xfff0ff96u}, Render::PackedColor{0xffff7864u}, Render::PackedColor{0xffffb48cu},
    Render::PackedColor{0xffffdcc8u}, Render::PackedColor{0xff3c96ffu}, Render::PackedColor{0xff1e50ffu}};
constexpr Render::PackedColor OtherNameColor = Ui::KitColors::Red;
// 0x55666a and 0x556674
constexpr Render::PackedColor OwnBackground{0x9600643cu};
constexpr Render::PackedColor OwnPrefix{0xff00ffc8u};
// 0x556690: the same guild passes the 1 to 0x513270 and to 0x5132a0.
constexpr std::uint8_t SameGuildRelation = 1;
// 0x5569ec..0x556a1f: the lines' background by +0x65.
constexpr Render::PackedColor NoGuildBackground{0x96321e0au};
constexpr Render::PackedColor GuildBackground{0x9600321eu};
constexpr Render::PackedColor OtherGuildBackground{0x96000032u};
constexpr std::uint8_t GuildByteOne = 1;
constexpr Render::PackedColor LineColor = Ui::KitColors::Pearl;
constexpr Render::PackedColor FadingLineColor{0x80c8dce6u};
constexpr std::int32_t FadingSteps = 10;
// 0x5567d1..0x5567e1: under the mouse, the text and the background swap 3 of every 6 draws of the area.
constexpr std::int32_t BlinkCycle = 6;
constexpr std::int32_t BlinkSwapped = 3;
// 0x555b5e..0x555bda: the siege sides by +0x360.
struct SiegeSide
{
    std::uint8_t first = 0;
    std::uint8_t second = 0;
};
constexpr std::array<SiegeSide, 4> SiegeSides{
    {{.first = 9, .second = 6}, {.first = 10, .second = 7}, {.first = 11, .second = 8}, {.first = 13, .second = 12}}};
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

std::int32_t Wrapped(std::uint32_t value)
{
    return std::bit_cast<std::int32_t>(value);
}

std::uint32_t Bits(std::int32_t value)
{
    return std::bit_cast<std::uint32_t>(value);
}

std::int32_t Add(std::int32_t a, std::int32_t b)
{
    return Wrapped(Bits(a) + Bits(b));
}

std::int32_t Subtract(std::int32_t a, std::int32_t b)
{
    return Wrapped(Bits(a) - Bits(b));
}

bool Alive(const ChatBubble& bubble)
{
    return bubble.nameTime > 0 || bubble.time1 > 0;
}

// 0x513270: the prefix color (the guild and the post) by the owner's +0x370.
Render::PackedColor PrefixColorOf(std::uint8_t relation)
{
    if (relation == 0)
        return Render::PackedColor{0xffffe6e6u};
    if (relation == 2 || relation == 8)
        return Render::PackedColor{0xff001effu};
    return Render::PackedColor{0xff00ffc8u};
}

// 0x5132a0
Render::PackedColor BackgroundOf(std::uint8_t relation)
{
    if (relation == 0)
        return Render::PackedColor{0x96321e0au};
    if (relation == 2 || relation == 8)
        return Render::PackedColor{0x96000000u};
    return Render::PackedColor{0x96503214u};
}

// 0x555b5e..0x555bda: with the hero on a side, an owner on another has no bubble.
bool OfAnotherSiegeSide(std::uint8_t hero, std::uint8_t owner)
{
    for (const SiegeSide& side : SiegeSides)
    {
        if (hero == side.first || hero == side.second)
            return owner != side.first && owner != side.second;
    }
    return false;
}

std::string_view CString(std::string_view text)
{
    const std::size_t end = text.find('\0');
    return end == std::string_view::npos ? text : text.substr(0, end);
}

struct BubbleBox
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    int rows = 0;
    bool clampY = false;
};

struct BubbleColors
{
    Render::PackedColor text{};
    Render::PackedColor background{};
    Render::PackedColor prefix{};
};

// Spike: a boxed line the port draws with DrawBoxed, or a piece of the world labels' ordered RmlUi window.
void Boxed(ChatBubbleDrawContext& context, std::int32_t x, std::int32_t y, std::string_view text,
           const Render::Text::TextStyle& style, const Render::Text::BoxShape& box, bool clampY)
{
    if (!Ui::WindowDrawing::RecordTheOrderedBoxed(context.sprites, style, x, y, text, box, clampY))
        context.text.DrawBoxed(x, y, text, style, box, clampY);
}

// 0x5563a4..0x5565ef: with the owner's sign (0x451810, not +0x54), the text 1104 and the short title in bold, two lines
// higher, and the others, one (Q-C978).
Core::Expected<void, std::string> DrawTheShopHeader(ChatBubbleDrawContext& context, const ChatBubble& bubble,
                                                    const Kernel::ActorState& owner, std::size_t ownerSlot,
                                                    BubbleBox& box)
{
    const auto header = Kernel::ShopSignHeader(context.texts, "0x556421");
    if (!header.HasValue())
        return Core::Unexpected(header.Error());
    // 0x5563bc..0x556405: 0x6c8e5c, 0x6c8e60 and 0x6c8e64 with the sign's +0x60 (0x4517c0).
    const Kernel::ShopSignColors colors =
        Kernel::ShopBubbleColorsOf(owner, Kernel::ShopSignHovered(context.world.PersonalShop(), ownerSlot));
    const Render::Text::TextStyle style{.font = FontKind::Bold,
                                        .colors = {.text = colors.name, .background = colors.background}};
    context.dcFont = FontKind::Bold;
    box.y = Subtract(box.y, Wrapped(Bits(box.rows) * 2u));
    // 0x556417..0x556486: the text 1104 as 0x553e50's prefix, of its width, at (x, y).
    const std::int32_t headerWidth = context.text.Measure(FontKind::Bold, header.Value()).width;
    Boxed(context, box.x, box.y, header.Value(), style,
          Render::Text::BoxShape{
              .width = headerWidth, .rows = box.rows, .prefixColumns = headerWidth, .prefixColor = colors.header},
          box.clampY);
    // 0x5564f6..0x556544: the title, to its right, with what is left of the width (0x77f31b8 minus the text's).
    Boxed(context, Add(box.x, headerWidth), box.y, CString(bubble.shopTitle), style,
          Render::Text::BoxShape{.width = Subtract(box.width, headerWidth),
                                 .rows = box.rows,
                                 .prefixColumns = 0,
                                 .prefixColor = colors.header},
          box.clampY);
    // 0x556549..0x556567.
    context.dcFont = FontKind::Normal;
    box.y = Add(box.y, box.rows);
    return {};
}

BubbleColors BubbleColorsOf(const ChatBubbleDrawContext& context, const ChatBubble& bubble,
                            const Kernel::ActorState& owner, std::size_t ownerSlot, Core::PixelSize screen)
{
    const Kernel::ActorState& hero = context.world.Hero();
    BubbleColors colors;
    colors.text = bubble.color < NameColors.size() ? NameColors[bubble.color] : OtherNameColor;
    if (ownerSlot == context.world.HeroIndex())
    {
        colors.background = OwnBackground;
        colors.prefix = OwnPrefix;
    }
    else
    {
        const std::uint8_t relation = owner.word1f2 == hero.word1f2 ? SameGuildRelation : owner.byte370;
        colors.prefix = PrefixColorOf(relation);
        colors.background = BackgroundOf(relation);
    }
    // 0x5566d7..0x5567f4: the mouse over the bubble (with unsigned DIV), the chat field open (0x6c8e68), the hero in
    // the safe zone and a name other than his.
    const std::int32_t right = Add(Wrapped(Render::ReferenceFromPixelsX(Bits(bubble.width), screen)), bubble.x);
    const std::int32_t bottom = Add(Wrapped(Render::ReferenceFromPixelsY(Bits(bubble.height), screen)), bubble.y);
    if (bubble.x <= context.mouse.x && context.mouse.x < right && bubble.y <= context.mouse.y &&
        context.mouse.y < bottom && context.world.GameUi().chatOpen && hero.safeZone != 0 &&
        CString(bubble.name) != Actors::ChatNameOf(hero) && context.blink % BlinkCycle < BlinkSwapped)
    {
        std::swap(colors.text, colors.background);
    }
    return colors;
}

void DrawTheBubbleRows(ChatBubbleDrawContext& context, const ChatBubble& bubble, BubbleBox box, BubbleColors colors)
{
    const auto line = [&](std::string_view drawn, int prefixColumns)
    {
        Boxed(context, box.x, box.y, drawn,
              Render::Text::TextStyle{.font = FontKind::Normal,
                                      .colors = {.text = colors.text, .background = colors.background}},
              Render::Text::BoxShape{
                  .width = box.width, .rows = box.rows, .prefixColumns = prefixColumns, .prefixColor = colors.prefix},
              box.clampY);
    };
    // 0x5567ff..0x5568cf and 0x5568cf..0x55699a: the guild and the post, with their prefix cx (0x553e50 measures them).
    for (const std::string* labeled : {&bubble.guild, &bubble.guildPost})
    {
        if (labeled->empty())
            continue;
        line(*labeled, context.text.Measure(FontKind::Normal, *labeled).width);
        box.y = Add(box.y, box.rows);
    }
    // 0x55699a..0x5569e9
    line(bubble.name, 0);
    box.y = Add(box.y, box.rows);
    colors.background = bubble.guildByte == 0
                            ? NoGuildBackground
                            : (bubble.guildByte == GuildByteOne ? GuildBackground : OtherGuildBackground);
    // 0x556a24..0x556cd2: the upper line, if it has time, and the lower one.
    if (bubble.time2 >= 1)
    {
        colors.text = bubble.time2 < FadingSteps ? FadingLineColor : LineColor;
        line(bubble.line2, 0);
        box.y = Add(box.y, box.rows);
    }
    if (bubble.time2 >= 1 || bubble.time1 >= 1)
    {
        colors.text = bubble.time1 < FadingSteps ? FadingLineColor : LineColor;
        line(bubble.line1, 0);
    }
    context.textColors = Render::Text::TextColors{.text = colors.text, .background = colors.background};
}

// 0x55627a..0x556cd2, the path with TextOut other than 1 (06 § Texto): the bubble at (x, y) in 640 × 480.
Core::Expected<void, std::string> DrawTheBubble(ChatBubbleDrawContext& context, const ChatBubble& bubble, int fontStep)
{
    const std::span<const Kernel::ActorState, Kernel::ActorPoolSize> actors = context.world.Actors();
    if (!bubble.owner)
        return Core::Unexpected(std::string("0x555b0f: un globo sin dueño"));
    const std::size_t ownerSlot = *bubble.owner;
    const Kernel::ActorState& owner = actors[ownerSlot];
    const Kernel::ActorState& hero = context.world.Hero();
    if ((owner.flags7c & HiddenBubbleFlag) == HiddenBubbleFlag)
        return {};
    // 0x555b2a..0x555bda: 0x4294b0 reads the siege byte (0x7239ec).
    if (ownerSlot != context.world.HeroIndex() && context.world.CastleFlags().siegeActive &&
        (owner.flags78 & SiegeSideFlag) == SiegeSideFlag && OfAnotherSiegeSide(hero.byte360, owner.byte360))
        return {};
    // 0x55627a..0x556291: 0x620a00(1) and glColor3f(1, 1, 1).
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    context.sprites.SetColor(White);
    // 0x556297..0x5562ae. The powers of 2 of the width and the height (0x5562b7..0x5562da) go to 0x553e50 and to
    // 0x554000, which do not read them.
    BubbleBox box;
    box.width = bubble.width;
    context.boxWidth = bubble.width;
    context.boxHeight = bubble.height;
    context.clampBoxes = 1;
    const Core::PixelSize screen = context.sprites.Screen();
    // 0x5562dc..0x55631f: to pixels, with IMUL and the signed division by 640 and by 480.
    box.x = Render::SignedPixelsFromReferenceX(bubble.x, screen);
    box.y = Render::SignedPixelsFromReferenceY(bubble.y, screen);
    box.rows = std::min(fontStep, LargestFontStep);
    // 0x556339..0x55639e: clearing the DIB, row by row, leaves the width at 1280 at most.
    if (box.rows > 0 && DibColumns < box.width)
    {
        box.width = DibColumns;
        context.boxWidth = DibColumns;
    }
    box.clampY = context.clampBoxes != 0;
    if (Kernel::HasShopTitle(context.world.PersonalShop(), ownerSlot))
    {
        if (auto drawn = DrawTheShopHeader(context, bubble, owner, ownerSlot, box); !drawn.HasValue())
            return drawn;
    }
    DrawTheBubbleRows(context, bubble, box, BubbleColorsOf(context, bubble, owner, ownerSlot, screen));
    return {};
}
// 0x5a906b..0x5a9107: where each one goes and how big it is.
Core::Expected<void, std::string> PlaceTheBubbles(ChatBubbleDrawContext& context, ChatBubbleTable& bubbles,
                                                  Core::PixelSize screen, int fontStep)
{
    const std::span<const Kernel::ActorState, Kernel::ActorPoolSize> actors = context.world.Actors();
    for (ChatBubble& bubble : bubbles)
    {
        if (!Alive(bubble))
            continue;
        if (!bubble.owner)
            return Core::Unexpected(std::string("0x5a90b2: un globo sin dueño va donde dice +0x288, que solo escribe "
                                                "0x557430, sin llamadores"));
        if (context.projection == nullptr)
            return Core::Unexpected(std::string("0x5a90be: el globo no tiene la proyección del pase del mundo"));
        // 0x5a90e2: the IDIV by W, which with 0 would be an exception.
        if (screen.width <= 0 || screen.height <= 0)
            return Core::Unexpected(std::string("0x5a90e2: la pantalla no tiene tamaño"));
        const Kernel::ActorState& owner = actors[*bubble.owner];
        // 0x5a9096..0x5a90ad: FLD, FADD and FADD on the x87, and FSTP to float.
        const glm::vec3 above{owner.position.x, owner.position.y,
                              static_cast<float>(static_cast<double>(owner.boundsTop) +
                                                 static_cast<double>(owner.position.z) + AboveTheTop)};
        const auto projected = Kernel::ProjectGamePoint(*context.projection, above);
        if (!projected.HasValue())
            return Core::Unexpected(projected.Error());
        if (auto measured = MeasureTheChatBubble(bubble, context.text, fontStep, context.texts); !measured.HasValue())
            return measured;
        // 0x5a90d2..0x5a90f8: half the width in 640 × 480, with IDIV and the half truncated toward 0.
        bubble.x = Subtract(projected.Value().x, Render::SignedReferenceFromPixelsX(bubble.width, screen) / 2);
        bubble.y = Subtract(projected.Value().y, RaisedBy);
    }
    return {};
}

// 0x5a910d..0x5a9210: each overlapping pair moves the first one's y.
void SeparateTheBubbles(ChatBubbleTable& bubbles, Core::PixelSize screen)
{
    for (std::size_t first = 0; first < bubbles.size(); ++first)
    {
        ChatBubble& moved = bubbles[first];
        if (!Alive(moved))
            continue;
        for (std::size_t second = 0; second < bubbles.size(); ++second)
        {
            const ChatBubble& other = bubbles[second];
            if (first == second || !Alive(other))
                continue;
            if (Add(Render::SignedReferenceFromPixelsX(moved.width, screen), moved.x) <= other.x)
                continue;
            if (moved.x >= Add(Render::SignedReferenceFromPixelsX(other.width, screen), other.x))
                continue;
            const std::int32_t movedHeight = Render::SignedReferenceFromPixelsY(moved.height, screen);
            if (Add(moved.y, movedHeight) <= other.y)
                continue;
            const std::int32_t otherHeight = Render::SignedReferenceFromPixelsY(other.height, screen);
            const std::int32_t otherBottom = Add(otherHeight, other.y);
            if (moved.y >= otherBottom)
                continue;
            moved.y = moved.y < Add(otherHeight / 2, other.y) ? Subtract(other.y, movedHeight) : otherBottom;
        }
    }
}

} // namespace

Core::Expected<void, std::string> MeasureTheChatBubble(ChatBubble& bubble, const Render::Text::ITextMeasure& measure,
                                                       int fontStep, const Tables::TextTable* texts)
{
    const auto width = [&](const std::string& text) { return measure.Measure(FontKind::Normal, text).width; };
    const std::int32_t name = Add(width(bubble.name), NameMargin);
    const std::int32_t line1 = width(bubble.line1);
    const std::int32_t line2 = width(bubble.line2);
    const std::int32_t guild = width(bubble.guild);
    const std::int32_t post = width(bubble.guildPost);
    // 0x5558df..0x5559a7: the widest, with the lines that have time.
    std::int32_t widest = std::max({name, guild, post});
    if (bubble.time2 > 0)
        widest = std::max({widest, line1, line2});
    else if (bubble.time1 > 0)
        widest = std::max(widest, line1);
    bubble.width = widest;
    bubble.height = Wrapped(Bits(MeasuredTexts) * Bits(fontStep));
    // 0x5559c2..0x555a62: with lstrlen(+0x54) above 0, the bold font; the title and the text 1104 (0x770df9c), and the
    // normal one at the end, the one 0x5a9050 left.
    const std::string_view shopTitle = CString(bubble.shopTitle);
    if (shopTitle.empty())
        return {};
    const auto header = Kernel::ShopSignHeader(texts, "0x555a0f");
    if (!header.HasValue())
        return Core::Unexpected(header.Error());
    const std::int32_t titled =
        Add(measure.Measure(FontKind::Bold, shopTitle).width, measure.Measure(FontKind::Bold, header.Value()).width);
    if (bubble.width < titled)
        bubble.width = titled;
    bubble.height = Add(bubble.height, fontStep);
    return {};
}

Core::Expected<void, std::string> DrawTheChatBubbles(ChatBubbleDrawContext& context)
{
    const Core::PixelSize screen = context.sprites.Screen();
    const int fontStep = Render::Text::FontStepFor(Render::ScreenLayout::For(context.sprites.PixelScreen()));
    ChatBubbleTable& bubbles = context.chat.bubbles;

    // 0x5a9056..0x5a9065: SelectObject with the normal font.
    context.dcFont = FontKind::Normal;
    if (auto placed = PlaceTheBubbles(context, bubbles, screen, fontStep); !placed.HasValue())
        return placed;
    SeparateTheBubbles(bubbles, screen);
    // 0x5a9216..0x5a9285: against the edges, with the x and the y of 640 × 480 against W and H minus the size in pixels
    // and the unsigned comparison (Q-C522), and the draw.
    for (ChatBubble& bubble : bubbles)
    {
        if (!Alive(bubble))
            continue;
        bubble.x = std::max(bubble.x, 0);
        const std::int32_t right = Subtract(screen.width, bubble.width);
        if (Bits(bubble.x) >= Bits(right))
            bubble.x = right;
        bubble.y = std::max(bubble.y, 0);
        const std::int32_t bottom = Subtract(screen.height, bubble.height);
        if (Bits(bubble.y) >= Bits(bottom))
            bubble.y = bottom;
        if (auto drawn = DrawTheBubble(context, bubble, fontStep); !drawn.HasValue())
            return drawn;
    }
    return {};
}
} // namespace Client::Chat
