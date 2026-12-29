#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Log.h"
#include "EngineApi.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/Windows1252Measure.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

// The original creates the fonts once, with the window width (FontSet.h, FontHeightFor); in MuRet the screen's layout
// can change (another size, or another interface size), and another layout opens other fonts.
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

    // Between frames, with the new frame's screen: if its layout changed (its size or the interface size), the layout's
    // fonts (Text::FontHeightFor) and an empty cache. If they fail, the old ones stay and the error is logged once per
    // layout.
    void FollowScreenLayout(Core::PixelSize screen);

    ITextDrawer& Drawer();
    // What the game measures its texts with, in the canvas and outside the frame.
    [[nodiscard]] const Render::Text::ITextMeasure& GameMeasure() const;

private:
    SceneText(Render::ITextureStore& store, Render::SpriteBatch& batch, RasterizerFactory fonts,
              std::unique_ptr<Render::Text::IGlyphRasterizer> rasterizer, const Render::ScreenLayout& layout,
              Core::Log& log);

    RasterizerFactory m_fonts;
    Core::Log& m_log;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_rasterizer;
    Render::ScreenLayout m_layout;
    // The last layout that failed, so its error is not repeated.
    std::optional<Render::ScreenLayout> m_failedLayout;
    Render::Text::TextCache m_cache;
    TextCacheDrawer m_drawer;
    Render::Text::Windows1252Measure m_gameMeasure{m_drawer};
};
} // namespace Client::Render::Frame
