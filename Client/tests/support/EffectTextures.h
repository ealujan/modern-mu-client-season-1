#pragma once

#include "Data/Models/Model.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"
#include "Models/TextureMetadata.h"
#include "Assets/TextureSets.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace Client::Tests
{
// The effect textures that GameModels uploads with the models (0x61ccb0, EffectTextureSet), which the world's particles
// and sprites ask for: in the tests, 32×32 RGB buffers in their own slot.
[[nodiscard]] inline bool IsEffectTexture(std::uint32_t selector)
{
    return std::ranges::any_of(Assets::EffectTextureSet, [selector](const Data::Textures::TextureSetEntry& entry)
                               { return entry.slot == selector; });
}

[[nodiscard]] inline std::optional<Models::TextureMetadata> EffectTextureMetadata(std::uint32_t selector)
{
    if (!IsEffectTexture(selector))
    {
        return std::nullopt;
    }
    Models::TextureMetadata metadata(Data::Textures::Texture{});
    metadata.size = {32.0f, 32.0f};
    metadata.components = 3;
    return metadata;
}

[[nodiscard]] inline std::optional<Render::TextureSlot> EffectTextureSlot(std::uint32_t selector)
{
    return IsEffectTexture(selector) ? std::optional(Render::TextureSlot{static_cast<std::uint16_t>(selector)})
                                     : std::nullopt;
}

// A test model library with GameModels' effect textures on top.
class WithEffectTextures final : public Models::IModelLibrary
{
public:
    explicit WithEffectTextures(const Models::IModelLibrary& base) : m_base(base) {}

    [[nodiscard]] const Data::Models::Model* Find(Client::Models::ModelId model) const override
    {
        return m_base.get().Find(model);
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Client::Models::ModelId model) const override
    {
        return m_base.get().SkeletonOf(model);
    }
    [[nodiscard]] std::span<const Render::TextureSlot> MeshTextures(Client::Models::ModelId model) const override
    {
        return m_base.get().MeshTextures(model);
    }
    [[nodiscard]] std::optional<Models::TextureMetadata> TextureMetadataOf(std::uint32_t selector) const override
    {
        return IsEffectTexture(selector) ? EffectTextureMetadata(selector) : m_base.get().TextureMetadataOf(selector);
    }
    [[nodiscard]] std::optional<Render::TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        return IsEffectTexture(selector) ? EffectTextureSlot(selector) : m_base.get().TextureSlotOf(selector);
    }
    [[nodiscard]] std::optional<glm::vec2> TextureSize(Render::TextureSlot slot) const override
    {
        return IsEffectTexture(slot.value) ? std::optional(glm::vec2(32.0f, 32.0f)) : m_base.get().TextureSize(slot);
    }

private:
    std::reference_wrapper<const Models::IModelLibrary> m_base;
};
} // namespace Client::Tests
