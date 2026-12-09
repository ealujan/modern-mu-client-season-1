#include "Render/Gl/TextureTable.h"

#include "Core/Expected.h"
#include "Data/Textures/TextureSet.h"
#include "Diagnostics/Profiler.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlTexture.h"
#include "Render/TextureSlot.h"

#include <format>
#include <span>
#include <string>
#include <utility>

namespace Client::Render::Gl
{
TextureTable::TextureTable(const Platform::Sdl::GlFunctions& gl) : m_gl(&gl), m_slots(TextureSlotCount) {}

Core::Expected<void, std::string> TextureTable::Load(std::span<const Data::Textures::LoadedTexture> textures)
{
    MU_PROFILE_ZONE("TextureTable::Load");
    for (const Data::Textures::LoadedTexture& texture : textures)
    {
        if (texture.slot >= m_slots.size())
        {
            return Core::Unexpected(std::format("el slot {:#x} no está en la tabla, que tiene {} (los {} del original, "
                                                "los {} del texto, los {} de las marcas de los gremios, los {} de "
                                                "sus colores y los {} de los renglones de la alianza)",
                                                texture.slot, TextureSlotCount, OriginalTextureSlotCount,
                                                TextTextureSlotCount, GuildMarkTextureSlotCount,
                                                GuildSwatchTextureSlotCount, GuildUnionMarkTextureSlotCount));
        }
        Core::Expected<GlTexture, std::string> uploaded = GlTexture::Upload(*m_gl, texture.texture, texture.sampling);
        if (!uploaded.HasValue())
        {
            return Core::Unexpected(
                std::format("no se subió la textura del slot {:#x}: {}", texture.slot, uploaded.Error()));
        }
        // emplace destroys the previous one: its GlName releases it with glDeleteTextures.
        m_slots[texture.slot].emplace(std::move(uploaded).Value());
    }
    return {};
}

const GlTexture* TextureTable::Find(TextureSlot slot) const
{
    if (slot.value >= m_slots.size() || !m_slots[slot.value].has_value())
    {
        return nullptr;
    }
    return &*m_slots[slot.value];
}

void TextureTable::Release(TextureSlot slot)
{
    if (slot.value < m_slots.size())
    {
        m_slots[slot.value].reset();
    }
}
} // namespace Client::Render::Gl
