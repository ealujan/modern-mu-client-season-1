#pragma once

#include "Core/Log.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"

#include <optional>

// A season1 element's Render::Frame::TextCacheDrawer on the element's own batch. It is kept from one draw to the next,
// so a text that cannot be drawn is logged once, and made again when the element draws from another cache (its mode
// changed). The caches live as long as the host, and the batch and the log as long as the element.
namespace Client::Gui
{
class ElementTextDrawer
{
public:
    [[nodiscard]] Render::Frame::TextCacheDrawer& On(Render::Text::TextCache& cache, Render::SpriteBatch& batch,
                                                     Core::Log& log);

private:
    std::optional<Render::Frame::TextCacheDrawer> m_drawer;
    const Render::Text::TextCache* m_cache = nullptr;
};
} // namespace Client::Gui
