#include "Gui/Season1/ElementTextDrawer.h"

#include "Gui/Season1/Season1Services.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"

namespace Client::Gui
{
Render::Frame::TextCacheDrawer& ElementTextDrawer::On(Render::Text::TextCache& cache, Render::SpriteBatch& batch,
                                                      Season1Services& season1)
{
    if (!m_drawer.has_value() || m_cache != &cache)
    {
        m_drawer.emplace(cache, batch, season1.Log(), &season1.LoggedTexts());
        m_cache = &cache;
    }
    return *m_drawer;
}
} // namespace Client::Gui
