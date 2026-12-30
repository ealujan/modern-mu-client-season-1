#include "support/BarArt.h"

#include "Assets/TextureSets.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "Terrain/WorldTerrain.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// accept_box01, which the terrain uploads (Terrain::AcceptBoxTexture) and no texture set lists.
constexpr std::array<Data::Textures::TextureSetEntry, 1> TerrainArt{
    {{"Interface\\accept_box01.jpg", 0x122, Assets::TextureSetsDetail::NearestClamp}}};
// The slots the bar draws: the digits, its pieces, the orbs, the buttons, the AG, the commands' and the skill atlases.
constexpr std::array<std::uint16_t, 17> BarSlots{0x01, 0xe6, 0xe7, 0xe8,  0xe9,  0xea,  0xeb,  0xec, 0xed,
                                                 0xee, 0xf7, 0xfa, 0x101, 0x65c, 0x12a, 0x12b, 0x12c};

bool SameTexture(const Data::Textures::Texture& a, const Data::Textures::Texture& b)
{
    return a.width == b.width && a.height == b.height && a.textureWidth == b.textureWidth &&
           a.textureHeight == b.textureHeight && a.format == b.format && a.pixels == b.pixels;
}
} // namespace

BarArt::BarArt(const std::filesystem::path& dataRoot, std::span<const std::uint16_t> moreSlots)
{
    std::vector<Data::Textures::TextureSetEntry> entries;
    for (const auto& sets : {std::span<const Data::Textures::TextureSetEntry>(Assets::DamageTextureSet),
                             std::span<const Data::Textures::TextureSetEntry>(Assets::HudTextureSet),
                             std::span<const Data::Textures::TextureSetEntry>(Assets::EffectTextureSet),
                             std::span<const Data::Textures::TextureSetEntry>(Terrain::SiegeMapTextureSet),
                             std::span<const Data::Textures::TextureSetEntry>(TerrainArt)})
    {
        for (const Data::Textures::TextureSetEntry& entry : sets)
        {
            const bool wanted = std::ranges::find(BarSlots, entry.slot) != BarSlots.end() ||
                                std::ranges::find(moreSlots, entry.slot) != moreSlots.end();
            if (wanted && m_files.emplace(entry.slot, entry.path).second)
                entries.push_back(entry);
        }
    }
    auto loaded = Data::Textures::LoadTextureSet(dataRoot, entries);
    if (!loaded.HasValue())
    {
        ADD_FAILURE() << Data::Textures::Describe(loaded.Error());
        return;
    }
    m_art = std::move(loaded).Value();
}

BarArt::BarArt(const std::filesystem::path& dataRoot, std::span<const Data::Textures::TextureSetEntry> entries)
{
    std::vector<Data::Textures::TextureSetEntry> unique;
    for (const Data::Textures::TextureSetEntry& entry : entries)
    {
        if (m_files.emplace(entry.slot, entry.path).second)
            unique.push_back(entry);
    }
    auto loaded = Data::Textures::LoadTextureSet(dataRoot, unique);
    if (!loaded.HasValue())
    {
        ADD_FAILURE() << Data::Textures::Describe(loaded.Error());
        return;
    }
    m_art = std::move(loaded).Value();
}

std::optional<std::uint16_t> BarArt::SlotOf(const FakeTextureStore& store, Render::TextureSlot slot) const
{
    const std::optional<Data::Textures::LoadedTexture> uploaded = store.Find(slot);
    if (!uploaded.has_value() || IsGuiText(slot))
        return std::nullopt;
    for (const Data::Textures::LoadedTexture& art : m_art)
    {
        if (SameTexture(art.texture, uploaded->texture))
            return art.slot;
    }
    return std::nullopt;
}

std::string BarArt::NameOf(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot) const
{
    if (!slot.has_value())
        return {};
    if (IsGuiText(*slot))
        return TextNamed(store, *slot);
    if (!store.Find(*slot).has_value())
        return std::format("GUI slot {} not in the store", slot->value);
    const std::optional<std::uint16_t> art = SlotOf(store, *slot);
    if (!art.has_value())
        return std::format("GUI slot {}, none of the bar's art", slot->value);
    return FileOf(*art);
}

std::span<const Data::Textures::LoadedTexture> BarArt::Loaded() const
{
    return m_art;
}

std::optional<std::uint16_t> BarArt::SlotOfFile(std::string_view file) const
{
    for (const auto& [slot, name] : m_files)
    {
        if (name == file)
            return slot;
    }
    return std::nullopt;
}

std::string BarArt::FileOf(std::uint16_t slot) const
{
    const auto found = m_files.find(slot);
    return found != m_files.end() ? std::string(found->second) : std::format("slot {}", slot);
}

std::string TextNamed(const FakeTextureStore& store, Render::TextureSlot slot)
{
    const std::optional<Data::Textures::LoadedTexture> text = store.Find(slot);
    if (!text.has_value())
        return "a text not in the store";
    return std::format("text {:016x}", Fnv1a64(std::as_bytes(std::span(text->texture.pixels))));
}

bool IsGuiText(Render::TextureSlot slot)
{
    const std::size_t count = Render::GuiTextTextureSlotCount + Render::GuiStraightTextTextureSlotCount +
                              Render::GuiLabelTextTextureSlotCount;
    return slot.value >= Render::FirstGuiTextTextureSlot.value &&
           slot.value < Render::FirstGuiTextTextureSlot.value + count;
}
} // namespace Client::Tests
