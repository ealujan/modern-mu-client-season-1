#pragma once

#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The bottom bar's art in the game's slots (the HUD's set and the damage numbers' digits), read from the Data folder,
// so a test can name what a GUI host uploaded to its own slots by its texels (bar Tasks 5 and 7).
namespace Client::Tests
{
// The slots the inventory's window and numbers draw besides the bar's: the two backgrounds, the equipment's and the
// grid's, the zen's, the buttons at its foot and the set's label.
inline constexpr std::array<std::uint16_t, 22> InventoryArtSlots{0x104, 0x105, 0x107, 0x108, 0x109, 0x10a, 0x10b, 0x10c,
                                                                 0x10d, 0x10e, 0x10f, 0x112, 0x113, 0x114, 0x115, 0x116,
                                                                 0x118, 0x11e, 0x11f, 0x652, 0x657, 0x658};

// The slots the NPC shop's, the warehouse's and window 0x2000's documents draw: the two backgrounds, the zen's
// background, the grid's two cells, the shop's buy, sell and repair buttons, the warehouse's money and lock buttons,
// and window 0x2000's line, box and buttons.
inline constexpr std::array<std::uint16_t, 21> ShopArtSlots{0x104, 0x105, 0x10f, 0x115, 0x116, 0x11a, 0x11b,
                                                            0x11c, 0x11d, 0x11e, 0x11f, 0x110, 0x111, 0x126,
                                                            0x127, 0x128, 0x129, 0x117, 0x122, 0x123, 0xf0};

// The slots the trade's document draws: the two backgrounds, the line, the grids' two cells, both OKs, the zen button
// and its background, the close button and the arrow. The other's guild mark is painted by the game.
inline constexpr std::array<std::uint16_t, 12> TradeArtSlots{0x104, 0x105, 0x117, 0x115, 0x116, 0x122,
                                                             0x123, 0x110, 0x111, 0x10f, 0x118, 0x09};

// The slots the personal shops' document draws: the two backgrounds, the zen's background under the title, the grid's
// two cells and the buttons.
inline constexpr std::array<std::uint16_t, 6> PersonalShopArtSlots{0x104, 0x105, 0x10f, 0x115, 0x116, 0x659};

// The slots the party's, the commands' and the duel's documents draw besides the bar's: the party's back and list art,
// the buttons, the commands' and the request's boxes.
inline constexpr std::array<std::uint16_t, 14> PartyArtSlots{0x104, 0x105, 0x118, 0x119, 0xf0, 0x64a, 0x65b,
                                                             0xfb,  0xfc,  0x650, 0xf1,  0xf2, 0xf3,  0xf4};

// The slots the character window's document draws besides the bar's: the two backgrounds, the stats' boxes, the point
// buttons and the close button.
inline constexpr std::array<std::uint16_t, 6> CharacterArtSlots{0x104, 0x105, 0xf5, 0x120, 0x121, 0x118};

// The slots the pet window's and the raven label's documents draw: the character's two backgrounds, box and close
// button, the pet button, the tabs, the lines and the raven's commands.
inline constexpr std::array<std::uint16_t, 9> PetArtSlots{0x104, 0x105, 0xf5, 0x118, 0x646, 0x117, 0x12c, 0x65d, 0x65e};

// The slots the quest window's document draws: the window's two backgrounds, the lines, the finish button, the zen's
// background, the tabs, the close button and the two quest buttons.
inline constexpr std::array<std::uint16_t, 9> QuestArtSlots{0x104, 0x105, 0x117, 0xf0, 0x10f,
                                                            0x646, 0x118, 0x102, 0x103};

// The slots the chat's documents draw: the input's box and the F3 indicator, the log's frame, grip, sides, thumb,
// track, arrows and buttons.
inline constexpr std::array<std::uint16_t, 12> ChatArtSlots{0xef,  0xf8,  0xf9,  0xfc,  0x63d, 0x63e,
                                                            0x63f, 0x640, 0x641, 0x642, 0x643, 0x644};

class BarArt
{
public:
    // A load that fails fails the test, and names nothing. `moreSlots`: other families' art to name besides the bar's.
    explicit BarArt(const std::filesystem::path& dataRoot, std::span<const std::uint16_t> moreSlots = {});
    // The art of `entries` alone, in place of the bar's (the front end's sets, front end Task 4).
    BarArt(const std::filesystem::path& dataRoot, std::span<const Data::Textures::TextureSetEntry> entries);

    // The game's slot whose art the GUI uploaded to `slot` of `store`: none for an unknown slot, a text, or art that is
    // not the bar's.
    [[nodiscard]] std::optional<std::uint16_t> SlotOf(const FakeTextureStore& store, Render::TextureSlot slot) const;
    // What the GUI draws from `slot`: the art's file as the texture sets name it, "text <the FNV-1a of its pixels>" for
    // a text, empty for none, or what is wrong.
    [[nodiscard]] std::string NameOf(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot) const;
    // The art as the game loads it, in the game's slots.
    [[nodiscard]] std::span<const Data::Textures::LoadedTexture> Loaded() const;
    // The game's slot of the art in `file`, as the texture sets name it (FileOf's inverse).
    [[nodiscard]] std::optional<std::uint16_t> SlotOfFile(std::string_view file) const;
    // The art's file of a game slot ("slot <n>" for one that is not the bar's).
    [[nodiscard]] std::string FileOf(std::uint16_t slot) const;

private:
    std::vector<Data::Textures::LoadedTexture> m_art;
    std::map<std::uint16_t, std::string_view> m_files;
};

// "text <the FNV-1a of its pixels>" for the text in `slot` of `store`.
[[nodiscard]] std::string TextNamed(const FakeTextureStore& store, Render::TextureSlot slot);

// Whether `slot` is one of the GUI's text slots (the premultiplied and the straight ranges).
[[nodiscard]] bool IsGuiText(Render::TextureSlot slot);
} // namespace Client::Tests
