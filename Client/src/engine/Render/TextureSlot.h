#pragma once

#include <cstddef>
#include <cstdint>

// A texture's slot number in the original's table: the one traces and the research name (0x15 is Logo\Login_Back01.jpg,
// 06 § El login). MuRet has one table per scene (Gl::TextureTable) instead of a global one, but indexes it by the same
// number, so a scene's drawing compares with the original's trace.
namespace Client::Render
{
struct TextureSlot
{
    std::uint16_t value = 0;

    friend bool operator==(TextureSlot, TextureSlot) = default;
};

// Keeps the ordinal of a mesh whose texture file could not replace a resident slot.
inline constexpr TextureSlot UnboundModelTextureSlot{0xffff};

// The original table's slots: 0x622e40 zeroes it with 0x64e6 dwords, 1845 slots of 0x38 bytes from 0x7d3a198.
inline constexpr std::size_t OriginalTextureSlotCount = 1845;
static_assert(OriginalTextureSlotCount * 0x38 == 0x64e6 * 4, "el memset de 0x622e40");

// MuRet's text slots, after the original's. The original uploads each text to slot 0 (Interface\FontInput.tga, the
// 256 × 32 box) every time it draws it.
// MuRet does not reproduce its cached text (0x466000), which uses slots 10000 + index handed out by 0x466560.
// MuRet's cache (Render/Text/TextCache.h) keeps each box in one of these: with 256, 8 MiB of textures.
inline constexpr std::size_t TextTextureSlotCount = 256;
inline constexpr TextureSlot FirstTextTextureSlot{static_cast<std::uint16_t>(OriginalTextureSlotCount)};

// MuRet's guild marks, after the text slots. The original paints each mark into slot 0x22 (Interface\guild.tga) with
// glTexImage2D right before its quad (0x5f16a0); MuRet builds the frame's batches and draws them later, so each mark
// has its own slot: one per guild table entry (2000, 0x447b50) and background (0x5f16a0's second argument),
// Guild::GuildMarkTextures.
inline constexpr std::size_t GuildMarkTextureSlotCount = 4000;
inline constexpr TextureSlot FirstGuildMarkTextureSlot{
    static_cast<std::uint16_t>(OriginalTextureSlotCount + TextTextureSlotCount)};
// The mark editor's color squares, after the marks: 0x5f1bb0 paints the whole 0x22 in a palette color (or the
// crossed-out 0) before its quad; MuRet gives each of the 16 colors one.
inline constexpr std::size_t GuildSwatchTextureSlotCount = 16;
inline constexpr TextureSlot FirstGuildSwatchTextureSlot{
    static_cast<std::uint16_t>(OriginalTextureSlotCount + TextTextureSlotCount + GuildMarkTextureSlotCount)};
// The alliance list rows' marks (P-C289), after the colors: 0x46dfa0 paints each row's into entry 1999
// (0x5f16a0(1999, 1)) and draws its quad right away, so in the original each row sees its own; with the frame batch,
// slot (1999, 1) would hold the last one's. MuRet gives each of the list's 6 rows one (+0x104 of 0x45f630,
// Guild::GuildSmallList).
inline constexpr std::size_t GuildUnionMarkTextureSlotCount = 6;
inline constexpr TextureSlot FirstGuildUnionMarkTextureSlot{static_cast<std::uint16_t>(
    OriginalTextureSlotCount + TextTextureSlotCount + GuildMarkTextureSlotCount + GuildSwatchTextureSlotCount)};
// The side of the squares the game paints into the three ranges above (marks, colors and alliance marks): 8 × 8
// pixels, which engine/Gui reports as the size of a "game:<n>" source.
inline constexpr std::int32_t GamePaintedTextureSide = 8;
// The slots the game paints and a document may draw, "game:<n>": the guild marks up to the last alliance mark.
inline constexpr std::size_t GamePaintedTextureSlotCount =
    GuildMarkTextureSlotCount + GuildSwatchTextureSlotCount + GuildUnionMarkTextureSlotCount;
// The GUI's (engine/Gui), after the alliance marks: the images of the skins' documents, then the pages of mu-text's
// cache, each in its own slot like the other ranges, its premultiplied boxes and then its straight ones.
inline constexpr std::size_t GuiImageTextureSlotCount = 1024;
inline constexpr TextureSlot FirstGuiImageTextureSlot{
    static_cast<std::uint16_t>(OriginalTextureSlotCount + TextTextureSlotCount + GuildMarkTextureSlotCount +
                               GuildSwatchTextureSlotCount + GuildUnionMarkTextureSlotCount)};
inline constexpr std::size_t GuiTextTextureSlotCount = 256;
inline constexpr TextureSlot FirstGuiTextTextureSlot{
    static_cast<std::uint16_t>(FirstGuiImageTextureSlot.value + GuiImageTextureSlotCount)};
// The same text boxes in straight colors, for a mu-text drawn with one of the ported 2D's blends.
inline constexpr std::size_t GuiStraightTextTextureSlotCount = 256;
inline constexpr TextureSlot FirstGuiStraightTextTextureSlot{
    static_cast<std::uint16_t>(FirstGuiTextTextureSlot.value + GuiTextTextureSlotCount)};
// And those of a mu-text or mu-labels with cache="labels" (the labels over the world), straight: a floor full of names
// does not evict the other documents' letters, nor they its names, as the ported names had a cache apart from the
// documents'.
inline constexpr std::size_t GuiLabelTextTextureSlotCount = 256;
inline constexpr TextureSlot FirstGuiLabelTextTextureSlot{
    static_cast<std::uint16_t>(FirstGuiStraightTextTextureSlot.value + GuiStraightTextTextureSlotCount)};
inline constexpr std::size_t TextureSlotCount =
    OriginalTextureSlotCount + TextTextureSlotCount + GuildMarkTextureSlotCount + GuildSwatchTextureSlotCount +
    GuildUnionMarkTextureSlotCount + GuiImageTextureSlotCount + GuiTextTextureSlotCount +
    GuiStraightTextTextureSlotCount + GuiLabelTextTextureSlotCount;
static_assert(TextureSlotCount < UnboundModelTextureSlot.value, "a slot number fits a TextureSlot");
} // namespace Client::Render
