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
    auto rasterizer = fonts(Render::ScreenLayout::For(screen));
    if (!rasterizer.HasValue())
    {
        return Core::Unexpected(rasterizer.Error());
    }
    // The constructor is private: make_unique cannot reach it.
    return std::unique_ptr<SceneText>(
        new SceneText(store, batch, std::move(fonts), std::move(rasterizer).Value(), screen, log));
}

SceneText::SceneText(Render::ITextureStore& store, Render::SpriteBatch& batch, RasterizerFactory fonts,
                     std::unique_ptr<Render::Text::IGlyphRasterizer> rasterizer, Core::PixelSize screen, Core::Log& log)
    : m_fonts(std::move(fonts)), m_log(log), m_rasterizer(std::move(rasterizer)), m_screen(screen),
      m_cache(*m_rasterizer, store), m_drawer(m_cache, batch, log)
{
}

void SceneText::FollowScreenLayout(Core::PixelSize screen)
{
    if (screen == m_screen || m_failedScreen == screen)
    {
        return;
    }
    auto rasterizer = m_fonts(Render::ScreenLayout::For(screen));
    if (!rasterizer.HasValue())
    {
        m_failedScreen = screen;
        m_log.Error("las fuentes para {} × {} no abren, siguen las de {} × {}: {}", screen.width, screen.height,
                    m_screen.width, m_screen.height, rasterizer.Error());
        return;
    }
    // The cache drops the old rasterizer before it is destroyed.
    std::unique_ptr<Render::Text::IGlyphRasterizer> next = std::move(rasterizer).Value();
    m_cache.ChangeRasterizer(*next);
    m_rasterizer = std::move(next);
    m_screen = screen;
    m_failedScreen.reset();
}

ITextDrawer& SceneText::Drawer()
{
    return m_drawer;
}
} // namespace Client::Render::Frame
