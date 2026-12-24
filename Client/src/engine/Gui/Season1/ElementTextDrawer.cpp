#include "Gui/Season1/ElementTextDrawer.h"

#include "Core/Log.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"

namespace Client::Gui
{
Render::Frame::TextCacheDrawer& ElementTextDrawer::On(Render::Text::TextCache& cache, Render::SpriteBatch& batch,
                                                      Core::Log& log)
{
    if (!m_drawer.has_value() || m_cache != &cache)
    {
        m_drawer.emplace(cache, batch, log);
        m_cache = &cache;
    }
    return *m_drawer;
}
} // namespace Client::Gui
