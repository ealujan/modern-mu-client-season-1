#pragma once

#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/ITextureStore.h"
#include "Render/TextureSlot.h"

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace Client::Tests
{
// What the game paints into `slot`: an 8 x 8 white image, as Guild::GuildMarkTextures uploads it. False if the store
// refuses it.
[[nodiscard]] inline bool PaintTheGameSlot(Render::ITextureStore& store, Render::TextureSlot slot)
{
    constexpr int Side = 8;
    Data::Textures::Texture image{.width = Side,
                                  .height = Side,
                                  .textureWidth = Side,
                                  .textureHeight = Side,
                                  .format = Data::Textures::PixelFormat::Rgba,
                                  .pixels = std::vector<std::uint8_t>(Side * Side * 4, 0xff)};
    const std::array<Data::Textures::LoadedTexture, 1> upload{
        Data::Textures::LoadedTexture{.slot = slot.value, .texture = std::move(image)}};
    return store.Load(upload).HasValue();
}
} // namespace Client::Tests
