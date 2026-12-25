#pragma once

#include "Kernel/ItemState.h"
#include "Kernel/WindowLayouts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

// The personal shops (CL9 milestone 7, 06 § Lo social en pantalla, "Las tiendas personales"): the 3F packets write
// them (Social/SocialEvents); the shop windows, the signs, the chat bubbles and the inventory's moves read them.
namespace Client::Kernel
{
// A sign of 0x7245c8's map (0x4521d0's 100-byte object, which 0x4524e0 builds): the key (+0x40), the character's name
// (+0, from +0x1d9) and the title (+0x10). The title's two lines (+0x20 and +0x30, 0x452f80) and the sizes (+0x50,
// 0x4531b0, and +0x58, text 1104) come from these two texts (PersonalShop::MeasureTheShopSign), and the drawing
// (0x451d60) sets the place (+0x48, 0x4527d0) again every frame before reading it (PersonalShop/ShopSigns).
struct ShopTitle
{
    std::int32_t key = 0;
    std::string name;
    std::string title;
    // +0x44 (read by 0x4529d0). The creation (0x4524e0 → 0x4529b0) and 0x4516d0 turn it on and 0x451720 turns it off,
    // both from the bubbles (0x5576a0..0x5576c9).
    bool visible = true;
    // +0x60 (0 from 0x452320): the chosen one's sign blinks with the shop command. The signs' drawing (0x451c20) writes
    // it (0x4529e0 and 0x4529f0) and their colors (0x452a10) and the bubble title's (0x4517c0) read it (0x452a00), in
    // the next frame.
    std::uint8_t hovered = 0;
    // +0x48 and +0x4c: the sign's place on screen. The creation and the update with the same key set it to (−1, −1)
    // (0x4527d0 from 0x4524e0 and 0x451301); the drawing writes it every frame, already spread out and clamped to the
    // edges (0x451d60 and 0x451e40), before reading it.
    std::int32_t x = -1;
    std::int32_t y = -1;
};

// 0x78a6768: the own shop's grid (0x78ab0b8, OwnInventory::secondCells) while another's is viewed.
inline constexpr std::size_t ShopGridCells = 0x20;
// 0x78a64f9: the viewed shop owner's name (+0x1d9 of its copy), 10 bytes.
inline constexpr std::size_t ShopOwnerNameSize = 10;
// 0x6c931c: no shop (the .data), the own (Open(0x800)) and another's (Open(0x20000)).
inline constexpr std::int32_t NoShopView = -1;
inline constexpr std::int32_t OwnShopView = 1;
inline constexpr std::int32_t OtherShopView = 2;

struct PersonalShopState
{
    // 0x7245c8 (0x451d10, a std::map by the character's pointer, which sorts like its index). Only the 3F 00, 02 and 10
    // fill it.
    std::map<std::size_t, ShopTitle> titles;
    // +0x10 of 0x7245c8 (0 from 0x450f20): the signs' drawing count, from 0 to 7 (0x451c3e).
    std::int32_t signBlink = 0;
    // +0x14 of 0x7245c8 (1 from 0x450f20): the signs are drawn. "/ver puestos" and its pair write it (0x4516a0 and
    // 0x4516b0 from 0x56d722 and 0x56d776, Chat::RunTheChatCommand) and the drawing reads it (0x4516c0).
    std::uint8_t signsShown = 1;
    // 0x78aba50: the 3F 02 with 1 sets it; the hero's 3F 03 clears it.
    std::uint8_t ownOpen = 0;
    // 0x78aba64: the window title, written by dialog 0x91's step (0x6260f6) and by Enter with the title field open
    // (0x4b55db), if 0x5ebbd0 passes, and read by the 3F 02 (0x5ea407 and 0x62378b). The 3F 05 sets the viewed shop's
    // (strncpy of 0x24, 0x4db92b) and closing it goes back to the hero sign's (0x5eb020).
    std::string ownTitle;
    // 0x6c931c (.data −1): Open(0x800) sets it to 1 (0x65b21d) and Open(0x20000) to 2 (0x65ba37); 0x5eb020, on closing
    // either, to −1. The 3F lists, the 28 and the 3F 12 check it.
    std::int32_t mode = NoShopView;
    // 0x7245e4 and 0x7245e0: the 0x10-byte std::maps that Open(0x800) and Open(0x20000) build the first time
    // (0x65b194.., 0x65b888..), from slot to price. The first is the own shop's (0x5dea3f, with 0x6c931c at 1; a
    // failing 3F 01 erases it) and the second another's (the 3F 05, 06 and 0x13).
    std::map<std::int32_t, std::int32_t> ownPrices;
    std::map<std::int32_t, std::int32_t> otherPrices;
    // Both pointers other than 0: until a shop's first Open nobody writes into the maps (lists arriving earlier put the
    // items without the prices).
    bool pricesBuilt = false;
    // 0x78a6768, the copy that the 3F 05 makes if 0x20000 was not open and that 0x5eb020 puts back.
    std::array<Kernel::ItemState, ShopGridCells> ownGridBackup{};
    // 0x78a6320: the copy of the viewed shop owner's record (0x438 bytes, 0x4dbaab), zeros without one. Only its key
    // (+0x1f4, 0x78a6514) and its name (+0x1d9, 0x78a64f9) are read, in 0x5eb020.
    std::uint16_t ownerKey = 0;
    std::array<std::byte, ShopOwnerNameSize> ownerName{};
    // 0x78aba58 and 0x78aba5c (.bss 0): the two windows' corner, which 0x5ea290 sets to (0x104, 0) every step with the
    // own one open.
    std::int32_t windowX = 0;
    std::int32_t windowY = 0;
    // The two windows' places (the original's by default).
    PersonalShopLayout layout;
    // 0x78aba60 (.bss 0): the dialog 0x91 that 0x5eba70 opened: 1 the title's, 2 the price's. The price answer
    // (0x5dc7b2) and the answered title (0x5ea30a) set it back to 0.
    std::int32_t dialogMode = 0;
};
} // namespace Client::Kernel
