#include "Gui/Season1/Season1Services.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiTextures.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"

#include <format>
#include <memory>
#include <set>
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

Season1Services::Season1Services(Render::ITextureStore& store, GuiRenderInterface& render,
                                 Render::Frame::RasterizerFactory fonts, Render::Text::SizedRasterizerFactory letters,
                                 Core::Log& log)
    : m_store(store), m_straightStore(store), m_render(render), m_fonts(std::move(fonts)),
      m_letters(std::move(letters)), m_log(log)
{
}

void Season1Services::Follow(Core::PixelSize screen)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    if (!m_fonts || m_layout == layout)
    {
        return;
    }
    m_layout = layout;
    m_sized.clear();
    auto opened = m_fonts(layout);
    if (!opened.HasValue())
    {
        m_log.Error("season1's fonts for {} × {} at a letter scale of {} do not open: {}", screen.width, screen.height,
                    layout.WindowsScale(), opened.Error());
        return;
    }
    // The caches drop the old rasterizer before it is destroyed.
    std::unique_ptr<Render::Text::IGlyphRasterizer> next = std::move(opened).Value();
    if (m_cache != nullptr)
    {
        m_cache->ChangeRasterizer(*next);
        m_straightCache->ChangeRasterizer(*next);
        m_labelCache->ChangeRasterizer(*next);
    }
    else
    {
        MakeTheCaches(*next);
    }
    m_rasterizer = std::move(next);
}

void Season1Services::MakeTheCaches(const Render::Text::IGlyphRasterizer& rasterizer)
{
    m_cache = std::make_unique<Render::Text::TextCache>(rasterizer, m_store, Render::FirstGuiTextTextureSlot,
                                                        Render::GuiTextTextureSlotCount);
    m_straightCache = std::make_unique<Render::Text::TextCache>(
        rasterizer, m_straightStore, Render::FirstGuiStraightTextTextureSlot, Render::GuiStraightTextTextureSlotCount);
    m_labelCache = std::make_unique<Render::Text::TextCache>(
        rasterizer, m_straightStore, Render::FirstGuiLabelTextTextureSlot, Render::GuiLabelTextTextureSlotCount);
    // Each element has a batch of its own: what earlier elements drew is in the list, and keeps its letters.
    const auto stillToDraw = [&render = m_render](Render::TextureSlot slot)
    {
        const Render::GuiDrawList* list = render.Filling();
        return list != nullptr && list->Uses(slot);
    };
    m_cache->KeepWhile(stillToDraw);
    m_straightCache->KeepWhile(stillToDraw);
    m_labelCache->KeepWhile(stillToDraw);
}

void Season1Services::ForgetTheTexts()
{
    if (m_cache == nullptr)
    {
        return;
    }
    // New caches, not Clear: a cache gives its slots back in the order it released them, and a new one gives them from
    // the first.
    m_cache.reset();
    m_straightCache.reset();
    m_labelCache.reset();
    MakeTheCaches(*m_rasterizer);
    m_loggedTexts.clear();
}

Render::Text::TextCache* Season1Services::Text(Render::GuiBlend blend)
{
    return blend == Render::GuiBlend::Premultiplied ? m_cache.get() : m_straightCache.get();
}

Render::Text::TextCache* Season1Services::LabelText()
{
    return m_labelCache.get();
}

const Render::Text::IGlyphRasterizer* Season1Services::Letters(int pixelsPerEm)
{
    if (const auto opened = m_sized.find(pixelsPerEm); opened != m_sized.end())
    {
        return opened->second.get();
    }
    std::unique_ptr<Render::Text::IGlyphRasterizer>& sized = m_sized[pixelsPerEm];
    if (!m_letters)
    {
        WarnOnce("mu-text: the host has no fonts at the size mu-letter-size asks for, drawn in the game's letters");
        return nullptr;
    }
    auto opened = m_letters(pixelsPerEm);
    if (!opened.HasValue())
    {
        WarnOnce(std::format("mu-text: the fonts at {} pixels per em do not open, drawn in the game's letters: {}",
                             pixelsPerEm, opened.Error()));
        return nullptr;
    }
    sized = std::move(opened).Value();
    return sized.get();
}

std::set<std::string>& Season1Services::LoggedTexts()
{
    return m_loggedTexts;
}

Core::Log& Season1Services::Log() const
{
    return m_log;
}

GuiRenderInterface& Season1Services::Render() const
{
    return m_render;
}

void Season1Services::WarnOnce(const std::string& warning)
{
    if (m_warned.insert(warning).second)
    {
        m_log.Warning("{}", warning);
    }
}
} // namespace Client::Gui
