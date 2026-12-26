#pragma once

#include "support/RecordingFrameTarget.h"
#include "Render/SpriteVertex.h"
#include "Assets/TextureSets.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiHost.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/GuiFlushQuads.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"

#include <iterator>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The cursor's and the map banner's art, named as their recordings name it (data/cursor/, data/map-banner/): a cursor
// by the game's slot and a banner by the pixels of the image its slot held.
namespace Client::Tests
{
// The slots of the cursors of 0x61ccb0 and of the two of the windows' set.
inline constexpr std::array<std::uint16_t, 11> CursorArtSlots{2, 3, 4, 5, 6, 7, 8, 9, 0xa, 0x65a, 0x68d};
// Where the test's table puts the banner's images, which in the game share slot 0x66a.
inline constexpr std::uint16_t FirstBannerArtSlot = 0x700;

// The cursors' art in the game's slots and the banner's images from FirstBannerArtSlot on.
[[nodiscard]] inline BarArt CursorDocumentsArt()
{
    std::vector<Data::Textures::TextureSetEntry> entries;
    const auto wanted = [](const Data::Textures::TextureSetEntry& entry)
    { return std::ranges::find(CursorArtSlots, entry.slot) != CursorArtSlots.end(); };
    std::ranges::copy_if(Assets::HudTextureSet, std::back_inserter(entries), wanted);
    std::ranges::copy_if(Assets::WindowTextureSet, std::back_inserter(entries), wanted);
    for (std::size_t index = 0; index < Assets::MapBannerTextureSet.size(); ++index)
    {
        Data::Textures::TextureSetEntry entry = Assets::MapBannerTextureSet[index];
        entry.slot = static_cast<std::uint16_t>(FirstBannerArtSlot + index);
        entries.push_back(entry);
    }
    return BarArt(RepoDataDir(), entries);
}

[[nodiscard]] inline std::string BannerNameOf(const std::vector<std::uint8_t>& pixels)
{
    std::uint32_t hash = 0x811c9dc5u;
    for (const std::uint8_t byte : pixels)
        hash = (hash ^ byte) * 0x01000193u;
    return std::format("banner-{:08x}", hash);
}

// What the recordings call the art the GUI uploaded to `slot`: empty for none, and what is wrong for another art.
[[nodiscard]] inline std::string CursorArtName(const BarArt& art, const FakeTextureStore& store,
                                               std::optional<Render::TextureSlot> slot)
{
    if (!slot.has_value())
        return {};
    const std::optional<std::uint16_t> known = art.SlotOf(store, *slot);
    const auto uploaded = store.Find(*slot);
    if (!known.has_value() || !uploaded.has_value())
        return std::format("GUI slot {}, none of the cursor's art", slot->value);
    if (*known >= FirstBannerArtSlot)
        return BannerNameOf(uploaded->texture.pixels);
    return std::format("slot {:x}", *known);
}

// The art file of the recordings' name, for a picture drawn from them.
[[nodiscard]] inline std::string CursorArtFileOf(const BarArt& art, const std::string& recorded)
{
    for (const Data::Textures::LoadedTexture& loaded : art.Loaded())
    {
        const std::string name = loaded.slot >= FirstBannerArtSlot ? BannerNameOf(loaded.texture.pixels)
                                                                   : std::format("slot {:x}", loaded.slot);
        if (name == recorded)
            return art.FileOf(loaded.slot);
    }
    return recorded;
}

// The quads the frame's last GuiFlush drew, in the game's slots of the cursor's art; none if it ends with something
// else. A scene test reads the front end's cursor with it: its document is the last thing drawn.
[[nodiscard]] inline std::vector<FrameEvent> LastDocumentQuads(const std::vector<FrameEvent>& events,
                                                               const FakeTextureStore& store)
{
    if (events.empty() || events.back().kind != FrameEvent::Kind::GuiFlush)
        return {};
    return GuiFlushesAsQuads({events.back()}, store, CursorDocumentsArt());
}

[[nodiscard]] inline bool DocumentOpen(const Gui::GuiHost& host, std::string_view document)
{
    return std::ranges::any_of(host.OpenFiles(),
                               [document](const Gui::GuiWindowFiles& window)
                               {
                                   return std::ranges::any_of(window.skinFiles, [document](const std::string& file)
                                                              { return file.ends_with(document); });
                               });
}

[[nodiscard]] inline float LeftOf(const FrameEvent& quad)
{
    return std::ranges::min(quad.vertices, {}, &Render::SpriteVertex::x).x;
}
} // namespace Client::Tests
