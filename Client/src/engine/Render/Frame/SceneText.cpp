#include "Render/Frame/SceneText.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/ITextDrawer.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Render::Frame
{
Core::Expected<std::unique_ptr<SceneText>, std::string> SceneText::Create(Render::ITextureStore& store,
                                                                          Render::SpriteBatch& batch,
                                                                          RasterizerFactory fonts,
                                                                          Core::PixelSize screen, Core::Log& log)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    auto rasterizer = fonts(layout);
    if (!rasterizer.HasValue())
    {
        return Core::Unexpected(rasterizer.Error());
    }
    // The constructor is private: make_unique cannot reach it.
    return std::unique_ptr<SceneText>(
        new SceneText(store, batch, std::move(fonts), std::move(rasterizer).Value(), layout, log));
}

SceneText::SceneText(Render::ITextureStore& store, Render::SpriteBatch& batch, RasterizerFactory fonts,
                     std::unique_ptr<Render::Text::IGlyphRasterizer> rasterizer, const Render::ScreenLayout& layout,
                     Core::Log& log)
    : m_fonts(std::move(fonts)), m_log(log), m_rasterizer(std::move(rasterizer)), m_layout(layout),
      m_cache(*m_rasterizer, store), m_drawer(m_cache, batch, log)
{
}

void SceneText::FollowScreenLayout(Core::PixelSize screen)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    if (layout == m_layout || m_failedLayout == layout)
    {
        return;
    }
    auto rasterizer = m_fonts(layout);
    if (!rasterizer.HasValue())
    {
        m_failedLayout = layout;
        const Core::PixelSize kept = m_layout.Screen();
        m_log.Error(
            "las fuentes para {} × {} con las letras a escala {} no abren, siguen las de {} × {} a escala {}: {}",
            screen.width, screen.height, layout.WindowsScale(), kept.width, kept.height, m_layout.WindowsScale(),
            rasterizer.Error());
        return;
    }
    // The cache drops the old rasterizer before it is destroyed.
    std::unique_ptr<Render::Text::IGlyphRasterizer> next = std::move(rasterizer).Value();
    m_cache.ChangeRasterizer(*next);
    m_rasterizer = std::move(next);
    m_layout = layout;
    m_failedLayout.reset();
}

ITextDrawer& SceneText::Drawer()
{
    return m_drawer;
}

const Render::Text::ITextMeasure& SceneText::GameMeasure() const
{
    return m_gameMeasure;
}
} // namespace Client::Render::Frame
