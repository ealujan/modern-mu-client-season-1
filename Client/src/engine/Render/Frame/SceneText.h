#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Log.h"
#include "EngineApi.h"
#include "Render/ITextureStore.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

// The original creates the fonts once, with the window width (FontSet.h, FontHeightFor); in MuRet the drawing area can
// change (another screen density), and another width opens other fonts.
namespace Client::Render
{
class ScreenLayout;
} // namespace Client::Render

namespace Client::Render::Frame
{
using RasterizerFactory = std::function<Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>(
    const Render::ScreenLayout& layout)>;

class ENGINE_API SceneText
{
public:
    // The store, the batch and the log must outlive it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<SceneText>, std::string>
    Create(Render::ITextureStore& store, Render::SpriteBatch& batch, RasterizerFactory fonts, Core::PixelSize screen,
           Core::Log& log);

    SceneText(const SceneText&) = delete;
    SceneText& operator=(const SceneText&) = delete;
    SceneText(SceneText&&) = delete;
    SceneText& operator=(SceneText&&) = delete;
    ~SceneText() = default;

    // Between frames, with the new frame's screen: if it changed, its layout's fonts (Text::FontHeightFor) and an empty
    // cache. If they fail, the old ones stay and the error is logged once per screen.
    void FollowScreenLayout(Core::PixelSize screen);

    ITextDrawer& Drawer();

private:
    SceneText(Render::ITextureStore& store, Render::SpriteBatch& batch, RasterizerFactory fonts,
              std::unique_ptr<Render::Text::IGlyphRasterizer> rasterizer, Core::PixelSize screen, Core::Log& log);

    RasterizerFactory m_fonts;
    Core::Log& m_log;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_rasterizer;
    Core::PixelSize m_screen;
    // The last screen that failed, so its error is not repeated.
    std::optional<Core::PixelSize> m_failedScreen;
    Render::Text::TextCache m_cache;
    TextCacheDrawer m_drawer;
};
} // namespace Client::Render::Frame
