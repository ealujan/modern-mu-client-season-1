#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuildWindows.h"
#include "Gui/SkinFiles.h"
#include "Guild/GuildView.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/FakeTextureStore.h"
#include "support/GuildScenes.h"
#include "support/GuiParity.h"
#include "support/PartyDocuments.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The guild's documents (season1's, or another skin's) on one host, and the ports that hand the HUD's views to them and
// draw them into the host's list, at the point of the frame where the HUD calls the port (social Task 6).
namespace Client::Tests
{
// The slots the guild's documents draw besides the bar's: the backgrounds, the frames' lines, the close button, the
// swatches' frame, the tabs and the buttons, the scroll bar, the boxes and the name field.
inline constexpr std::array<std::uint16_t, 13> GuildArtSlots{0x104, 0x105, 0x117, 0x118, 0x116, 0x646, 0x10f,
                                                             0xfb,  0xfc,  0x649, 0x64a, 0x65b, 0x650};

inline Render::Canvas CanvasOfLayer(Guild::GuildLayer layer)
{
    return layer == Guild::GuildLayer::Window || layer == Guild::GuildLayer::Create ? Render::Canvas::Right
                                                                                    : Render::Canvas::Hud;
}

// What the game painted in the marks' and the swatches' slots of `from`, copied to `to`, which the documents draw them
// from.
inline void CopyThePainted(const FakeTextureStore& from, FakeTextureStore& to)
{
    for (std::uint16_t slot = Render::FirstGuildMarkTextureSlot.value; slot < Render::FirstGuiImageTextureSlot.value;
         ++slot)
    {
        if (const std::optional<Data::Textures::LoadedTexture> painted = from.Find(Render::TextureSlot{slot}))
        {
            const std::array<Data::Textures::LoadedTexture, 1> upload{*painted};
            static_cast<void>(to.Load(upload));
        }
    }
}

struct GuildDocuments
{
    // `files` and `skin`: other skin files than the repository's (a rule that resizes a zone) and another skin than
    // season1.
    explicit GuildDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                            std::string skin = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skin))
    {
        guild = documents.OpenWindows<GameGui::GuildWindows>(documents.log);
    }

    [[nodiscard]] bool Opened() const
    {
        return guild != nullptr;
    }

    // The ports the scene's guild gets: `scene`'s paintings are copied to the host before each layer is shown.
    Guild::GuildPorts Ports(const GuildScene& scene)
    {
        Guild::GuildPorts ports;
        ports.place = [this](Guild::GuildLayer layer, const Guild::GuildViews& views)
        { return guild->Place(layer, views, CanvasFor(screen, CanvasOfLayer(layer))); };
        ports.show = [this, &scene](Guild::GuildLayer layer, const Guild::GuildViews& views)
        {
            CopyThePainted(scene.store, documents.store);
            const Render::CanvasTransform on = CanvasFor(screen, CanvasOfLayer(layer));
            guild->Show(layer, views, on);
            guild->Draw(layer, on, documents.list);
        };
        return ports;
    }

    // The drawn vertices: the game's art by its file, the paintings by their pixels.
    [[nodiscard]] std::vector<DrawnVertex> Vertices(const BarArt& art) const
    {
        return VerticesOf(documents.list,
                          [this, &art](std::optional<Render::TextureSlot> slot)
                          {
                              if (slot.has_value() && slot->value >= Render::FirstGuildMarkTextureSlot.value &&
                                  slot->value < Render::FirstGuiImageTextureSlot.value)
                                  return GuildTextureName(documents.store, slot);
                              return art.NameOf(documents.store, slot);
                          });
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::GuildWindows> guild;
};
} // namespace Client::Tests
