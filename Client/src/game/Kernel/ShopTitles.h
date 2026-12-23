#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Render/PackedColor.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Tables
{
class TextTable;
}

namespace Client::Kernel
{
struct ActorState;
struct PersonalShopState;
} // namespace Client::Kernel

// What the chat bubbles and the personal shops' signs read of a shop's title (CL9 milestone 7; 06 § Lo social en
// pantalla, "Las tiendas personales"): text 1104, the title's two lines (0x452f80) and its short form (0x4518b0), the
// colors (0x452a10, 0x451af0, 0x451b50 and 0x451bb0), and 0x7245c8's methods the bubbles call on the map (0x451810,
// 0x451720, 0x4516d0 and 0x4517c0). The signs' drawing is in PersonalShop/ShopSigns, the rest of the map's methods in
// Social/PersonalShopTitles.
namespace Client::Kernel
{
// 0x770df9c: Text.bmd's text 1104, the head of the signs and of the bubble's title.
inline constexpr std::size_t ShopSignHeaderText = 1104;

// Text 1104, or the error with the address that reads it if there is no Text.bmd.
[[nodiscard]] Core::Expected<std::string_view, std::string> ShopSignHeader(const Tables::TextTable* texts,
                                                                           std::string_view address);

// +0x20 and +0x30 of the sign.
struct ShopTitleLines
{
    std::string first;
    std::string second;

    friend bool operator==(const ShopTitleLines&, const ShopTitleLines&) = default;
};

// 0x452f80(title, +0x20, +0x30): with 20 bytes or fewer, the whole title in the first and the second empty; with more,
// the first up to the first cut from the middle (length >> 1) that does not split a two-byte letter (a byte of 0x80 or
// more counts 2, with the one after it) and the second with the rest.
[[nodiscard]] GAME_API ShopTitleLines SplitTheShopTitle(std::string_view title);

// 0x4518b0(character, output): without a sign, nothing (the output stays as it was: 0x556dd0's empty text). With one,
// the whole title if it has 14 bytes or fewer; otherwise, the first 12, or 13 if the 12th is the second half of a
// two-byte letter, and ".." (0x6c7970).
[[nodiscard]] GAME_API std::string ShortShopTitle(const PersonalShopState& shops, std::size_t index);
[[nodiscard]] GAME_API std::string ShortShopTitle(std::string_view title);

// The colors of a sign (0x452a10, by the PK) and of a bubble's title (0x451af0, 0x451b50 and 0x451bb0, which also look
// at +0x370): the name and title's, text 1104's and the background.
struct ShopSignColors
{
    Render::PackedColor name{};
    Render::PackedColor header{};
    Render::PackedColor background{};

    friend bool operator==(const ShopSignColors&, const ShopSignColors&) = default;
};

// 0x452a10: with PK 4, 5 or 6, text 1104 and the name in 0xff00b4e6, 0xff006ee6 or 0xff0014f0 and the background in
// 0x8029396c (0x80527ab6 with +0x60); with another, the name in 0xff00e6e6 (0xffffe6e6), text 1104 in 0xff0096fa
// (0xff29396c) and the background in 0x8029396c (0x800096fa).
[[nodiscard]] GAME_API ShopSignColors ShopSignColorsOf(std::uint8_t pk, bool hovered);

// 0x451af0, 0x451b50 and 0x451bb0: like the sign with +0x370 at 2 or 8 taken as PK 6.
[[nodiscard]] GAME_API ShopSignColors ShopBubbleColorsOf(const ActorState& owner, bool hovered);

// The kinds of a sign's rows (chat Task 10), named for what decides their colours: with PK 4, 5 or 6, the PK's for text
// 1104 and the name; with another, the row's own. The title's lines are always `linea`.
inline constexpr const char* SignHeaderKind = "cabecera";
inline constexpr const char* SignNameKind = "nombre";
inline constexpr const char* SignLineKind = "linea";
inline constexpr const char* SignPkWarningKind = "aviso-pk";
inline constexpr const char* SignMurdererKind = "asesino";
inline constexpr const char* SignGreaterMurdererKind = "asesino-mayor";

// `plain` (the header's or the name's) with a PK other than 4, 5 and 6.
[[nodiscard]] GAME_API const char* ShopSignKindOf(std::uint8_t pk, const char* plain);

// The text and the background of a row of `kind`, lit or not (+0x60).
struct ShopSignRowColors
{
    Render::PackedColor text{};
    Render::PackedColor background{};

    friend bool operator==(const ShopSignRowColors&, const ShopSignRowColors&) = default;
};
[[nodiscard]] GAME_API ShopSignRowColors ShopSignColorsOfKind(std::string_view kind, bool chosen);

// The PK a bubble's title takes its colours with: the owner's, or 6 with +0x370 at 2 or 8.
[[nodiscard]] GAME_API std::uint8_t ShopBubblePkOf(const ActorState& owner);

// 0x4517c0: the character's sign's +0x60; without a sign, false.
[[nodiscard]] GAME_API bool ShopSignHovered(const PersonalShopState& shops, std::size_t index);

// 0x451810
[[nodiscard]] GAME_API bool HasShopTitle(const PersonalShopState& shops, std::size_t index);

// 0x451720 and 0x4516d0 (+0x44)
void HideShopTitle(PersonalShopState& shops, std::size_t index);
void ShowShopTitle(PersonalShopState& shops, std::size_t index);
} // namespace Client::Kernel
