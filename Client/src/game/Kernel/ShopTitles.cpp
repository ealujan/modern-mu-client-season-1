#include "Kernel/ShopTitles.h"

#include "Core/Expected.h"
#include "Kernel/ActorState.h"
#include "Kernel/PersonalShopState.h"
#include "Render/PackedColor.h"
#include "Tables/TextTable.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Kernel
{
namespace
{
// 0x452f8f: with more than 20 bytes, the title goes in two lines.
constexpr std::size_t OneLineBytes = 0x14;
// 0x451916 and 0x45196b: with more than 14 bytes, the short title is 12 (or 13) and "..".
constexpr std::size_t ShortTitleBytes = 0xe;
constexpr std::size_t ShortTitleCut = 0xc;
// 0x6c7970.
constexpr std::string_view ShortTitleTail = "..";
// A byte of 0x80 or more starts a two-byte letter (TEST 0x80).
constexpr unsigned char DoubleByteFlag = 0x80;
// 0x452a90..0x452afa: the colors' PK values.
// 0x452c0d: the title's lines, in white on this background.
constexpr Render::PackedColor LineText{0xffffffffu};
constexpr Render::PackedColor LineBackground{0xc829396cu};
constexpr std::uint8_t PkFour = 4;
constexpr std::uint8_t PkFive = 5;
constexpr std::uint8_t PkSix = 6;
// 0x451afc and 0x451b00: +0x370 at 2 or 8 counts as PK 6.
constexpr std::uint8_t RelationTwo = 2;
constexpr std::uint8_t RelationEight = 8;

bool HighByte(char letter)
{
    return (static_cast<unsigned char>(letter) & DoubleByteFlag) != 0;
}

// The first cut from `from` that does not split a two-byte letter. Past the end, operator[] gives the "" of 0x6b85ec
// (0x45195b), which counts 1.
std::size_t CutAfter(std::string_view text, std::size_t from)
{
    std::size_t at = 0;
    while (at < from)
        at += at < text.size() && HighByte(text[at]) ? std::size_t{2} : std::size_t{1};
    return at;
}
} // namespace

Core::Expected<std::string_view, std::string> ShopSignHeader(const Tables::TextTable* texts, std::string_view address)
{
    const std::optional<std::string_view> header =
        texts != nullptr ? texts->Text(ShopSignHeaderText) : std::optional<std::string_view>{};
    if (!header)
        return Core::Unexpected(std::format("{}: el texto {} de Text.bmd (la cabeza de las tiendas personales) no está",
                                            address, ShopSignHeaderText));
    return *header;
}

ShopTitleLines SplitTheShopTitle(std::string_view title)
{
    // 0x453142..0x45319b: the whole title and the second line at "" (0x6e57a4).
    if (title.size() <= OneLineBytes)
        return ShopTitleLines{.first = std::string(title), .second = {}};
    // 0x452f98..0x452fc3: from the middle; 0x452fc6..0x45307a, the first up to the cut; 0x45307e.., the rest.
    const std::size_t cut = std::min(CutAfter(title, title.size() >> 1), title.size());
    return ShopTitleLines{.first = std::string(title.substr(0, cut)), .second = std::string(title.substr(cut))};
}

std::string ShortShopTitle(std::string_view title)
{
    // 0x451a8c..0x451a9c: with 14 bytes or fewer, whole (0x4532f0).
    if (title.size() <= ShortTitleBytes)
        return std::string(title);
    // 0x451924..0x45196e: up to 12 or more, one letter at a time; 0x451970..0x451a85, that piece and "..".
    const std::size_t cut = std::min(CutAfter(title, ShortTitleCut), title.size());
    std::string shortTitle(title.substr(0, cut));
    shortTitle += ShortTitleTail;
    return shortTitle;
}

std::string ShortShopTitle(const PersonalShopState& shops, std::size_t index)
{
    // 0x4518d8..0x4518e5: 0x453b60 looks for the character; without it, the output does not change.
    const auto found = shops.titles.find(index);
    if (found == shops.titles.end())
        return {};
    return ShortShopTitle(found->second.title);
}

ShopSignColors ShopSignColorsOf(std::uint8_t pk, bool hovered)
{
    // 0x452a2f..0x452a8a: neg, sbb, and, add with +0x60.
    const Render::PackedColor background{hovered ? 0x800096fau : 0x8029396cu};
    ShopSignColors colors{.name = Render::PackedColor{hovered ? 0xffffe6e6u : 0xff00e6e6u},
                          .header = Render::PackedColor{hovered ? 0xff29396cu : 0xff0096fau},
                          .background = background};
    std::uint32_t text = 0;
    switch (pk)
    {
    case PkFour:
        text = 0xff00b4e6u;
        break;
    case PkFive:
        text = 0xff006ee6u;
        break;
    case PkSix:
        text = 0xff0014f0u;
        break;
    default:
        return colors;
    }
    // 0x452a9b..0x452b02: both texts in the same color and the background of the three cases.
    return ShopSignColors{.name = Render::PackedColor{text},
                          .header = Render::PackedColor{text},
                          .background = Render::PackedColor{hovered ? 0x80527ab6u : 0x8029396cu}};
}

std::uint8_t ShopBubblePkOf(const ActorState& owner)
{
    const bool enemy = owner.byte370 == RelationTwo || owner.byte370 == RelationEight;
    return enemy ? PkSix : owner.pk;
}

ShopSignColors ShopBubbleColorsOf(const ActorState& owner, bool hovered)
{
    return ShopSignColorsOf(ShopBubblePkOf(owner), hovered);
}

const char* ShopSignKindOf(std::uint8_t pk, const char* plain)
{
    switch (pk)
    {
    case PkFour:
        return SignPkWarningKind;
    case PkFive:
        return SignMurdererKind;
    case PkSix:
        return SignGreaterMurdererKind;
    default:
        return plain;
    }
}

ShopSignRowColors ShopSignColorsOfKind(std::string_view kind, bool chosen)
{
    // 0x452c0d: the title's lines.
    if (kind == SignLineKind)
        return ShopSignRowColors{.text = LineText, .background = LineBackground};
    std::uint8_t pk = 0;
    for (const std::uint8_t candidate : {PkFour, PkFive, PkSix})
    {
        if (kind == ShopSignKindOf(candidate, SignHeaderKind))
            pk = candidate;
    }
    const ShopSignColors colors = ShopSignColorsOf(pk, chosen);
    return ShopSignRowColors{.text = kind == SignHeaderKind ? colors.header : colors.name,
                             .background = colors.background};
}

bool ShopSignHovered(const PersonalShopState& shops, std::size_t index)
{
    // 0x4517cd..0x451806: lower_bound of the character; with its own, +0x60.
    const auto found = shops.titles.find(index);
    return found != shops.titles.end() && found->second.hovered != 0;
}

bool HasShopTitle(const PersonalShopState& shops, std::size_t index)
{
    return shops.titles.contains(index);
}

void HideShopTitle(PersonalShopState& shops, std::size_t index)
{
    if (const auto found = shops.titles.find(index); found != shops.titles.end())
        found->second.visible = false;
}

void ShowShopTitle(PersonalShopState& shops, std::size_t index)
{
    if (const auto found = shops.titles.find(index); found != shops.titles.end())
        found->second.visible = true;
}
} // namespace Client::Kernel
