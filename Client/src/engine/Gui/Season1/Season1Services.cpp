#include "Gui/Season1/Season1Services.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiTextures.h"
#include "Render/Frame/SceneText.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"

#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Gui
{
Season1Services::PremultipliedStore::PremultipliedStore(Render::ITextureStore& store) : m_store(store) {}

Core::Expected<void, std::string>
Season1Services::PremultipliedStore::Load(std::span<const Data::Textures::LoadedTexture> textures)
{
    std::vector<Data::Textures::LoadedTexture> premultiplied(textures.begin(), textures.end());
    for (Data::Textures::LoadedTexture& texture : premultiplied)
    {
        if (texture.texture.format == Data::Textures::PixelFormat::Rgba)
        {
            Premultiply(texture.texture);
        }
    }
    return m_store.Load(premultiplied);
}

void Season1Services::PremultipliedStore::Release(Render::TextureSlot slot)
{
    m_store.Release(slot);
}

Season1Services::Season1Services(Render::ITextureStore& store, Render::Frame::RasterizerFactory fonts, Core::Log& log)
    : m_store(store), m_fonts(std::move(fonts)), m_log(log)
{
}

void Season1Services::Follow(Core::PixelSize screen)
{
    if (!m_fonts || m_screen == screen)
    {
        return;
    }
    m_screen = screen;
    auto opened = m_fonts(Render::ScreenLayout::For(screen));
    if (!opened.HasValue())
    {
        m_log.Error("season1's fonts for {} × {} do not open: {}", screen.width, screen.height, opened.Error());
        return;
    }
    // The cache drops the old rasterizer before it is destroyed.
    std::unique_ptr<Render::Text::IGlyphRasterizer> next = std::move(opened).Value();
    if (m_cache != nullptr)
    {
        m_cache->ChangeRasterizer(*next);
    }
    else
    {
        m_cache = std::make_unique<Render::Text::TextCache>(*next, m_store, Render::FirstGuiTextTextureSlot,
                                                            Render::GuiTextTextureSlotCount);
    }
    m_rasterizer = std::move(next);
}

Render::Text::TextCache* Season1Services::Text()
{
    return m_cache.get();
}

Core::Log& Season1Services::Log() const
{
    return m_log;
}

void Season1Services::WarnOnce(const std::string& warning)
{
    if (m_warned.insert(warning).second)
    {
        m_log.Warning("{}", warning);
    }
}
} // namespace Client::Gui
