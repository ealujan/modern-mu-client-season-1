#pragma once

#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"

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
class BarArt
{
public:
    // A load that fails fails the test, and names nothing.
    explicit BarArt(const std::filesystem::path& dataRoot);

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
