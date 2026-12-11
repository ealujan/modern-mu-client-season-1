#include "Render/Frame/TextCacheDrawer.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <string>
#include <string_view>

namespace Client::Render::Frame
{
TextCacheDrawer::TextCacheDrawer(Render::Text::TextCache& cache, Render::SpriteBatch& batch, Core::Log& log)
    : m_cache(cache), m_batch(batch), m_log(log)
{
}

Render::Text::TextExtent TextCacheDrawer::Measure(Render::Text::FontKind font, std::string_view text) const
{
    return m_cache.Measure(font, text);
}

float TextCacheDrawer::LetterGrowth(Render::Text::FontKind font) const
{
    return Render::Text::LetterGrowth(font, Render::ScreenLayout::For(m_batch.PixelScreen()));
}

void TextCacheDrawer::Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    LogOnce(m_cache.Draw(m_batch, x, y, text, style));
}

void TextCacheDrawer::DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    LogOnce(m_cache.DrawClippedAtLeft(m_batch, x, y, text, style));
}

void TextCacheDrawer::DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                                  int firstColumn, int columns)
{
    LogOnce(m_cache.DrawColumns(m_batch, x, y, text, style, firstColumn, columns));
}

void TextCacheDrawer::DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text,
                                          const Render::Text::TextStyle& style, int firstColumn, int columns)
{
    LogOnce(m_cache.DrawColumnsAtPixels(m_batch, pixelX, pixelY, text, style, firstColumn, columns));
}

void TextCacheDrawer::DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                                const Render::Text::BoxShape& box, bool clampY)
{
    LogOnce(m_cache.DrawBoxed(m_batch, x, y, text, style, box, clampY));
}

void TextCacheDrawer::LogOnce(const Core::Expected<void, std::string>& drawn)
{
    if (!drawn.HasValue() && m_logged.insert(drawn.Error()).second)
    {
        m_log.Error("un texto no se dibuja: {}", drawn.Error());
    }
}
} // namespace Client::Render::Frame
