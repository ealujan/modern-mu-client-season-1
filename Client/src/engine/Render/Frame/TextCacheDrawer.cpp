#include "Render/Frame/TextCacheDrawer.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Render/CanvasTransform.h"
#include "Render/SpikeRecorder.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <cmath>
#include <string>
#include <string_view>

namespace Client::Render::Frame
{
namespace
{
// On a grown canvas (ScreenLayout::Grown) the letters keep the size they are rasterized at: they are drawn on the
// canvas at its drawn size, where the reference coordinates land on the same pixels, and the arguments in the area's
// pixels or the text's columns grow with it. Measures shrink by it, so a window lays its texts out as at 1,024 × 768.
class DrawnSizeScope
{
public:
    explicit DrawnSizeScope(Render::SpriteBatch& batch)
        : m_batch(batch), m_previous(batch.ActiveCanvas()), m_growth(m_previous.magnification)
    {
        if (m_growth != 1.0f)
            m_batch.SetCanvas(m_previous.AtDrawnSize());
    }
    ~DrawnSizeScope()
    {
        m_batch.SetCanvas(m_previous);
    }
    DrawnSizeScope(const DrawnSizeScope&) = delete;
    DrawnSizeScope& operator=(const DrawnSizeScope&) = delete;
    DrawnSizeScope(DrawnSizeScope&&) = delete;
    DrawnSizeScope& operator=(DrawnSizeScope&&) = delete;

    [[nodiscard]] int Grown(int pixels) const
    {
        return static_cast<int>(std::lround(static_cast<double>(pixels) * m_growth));
    }

private:
    Render::SpriteBatch& m_batch;
    Render::CanvasTransform m_previous;
    float m_growth;
};

// Spike (never merged): whether the batch's recorder took the text (SpikeRecorder.h).
bool SpikeTaken(Render::SpriteBatch& batch, const Render::SpikeTextDraw& text)
{
    Render::ISpikeRecorder* recorder = batch.SpikeRecorder();
    return recorder != nullptr && recorder->Text(batch, text);
}

int Shrunk(int pixels, float growth)
{
    return static_cast<int>(std::lround(static_cast<double>(pixels) / growth));
}
} // namespace

TextCacheDrawer::TextCacheDrawer(Render::Text::TextCache& cache, Render::SpriteBatch& batch, Core::Log& log)
    : m_cache(cache), m_batch(batch), m_log(log)
{
}

Render::Text::TextExtent TextCacheDrawer::Measure(Render::Text::FontKind font, std::string_view text) const
{
    const Render::Text::TextExtent extent = m_cache.Measure(font, text);
    const float growth = m_batch.ActiveCanvas().magnification;
    if (growth == 1.0f)
        return extent;
    return {.width = Shrunk(extent.width, growth), .height = Shrunk(extent.height, growth)};
}

void TextCacheDrawer::Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    if (SpikeTaken(m_batch, {.call = Render::SpikeTextCall::Draw, .x = x, .y = y, .text = text, .style = style}))
        return;
    const DrawnSizeScope drawn(m_batch);
    LogOnce(m_cache.Draw(m_batch, x, y, text, style));
}

// A negative x counts the columns cut at the left edge.
void TextCacheDrawer::DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    if (SpikeTaken(m_batch,
                   {.call = Render::SpikeTextCall::ClippedAtLeft, .x = x, .y = y, .text = text, .style = style}))
        return;
    const DrawnSizeScope drawn(m_batch);
    LogOnce(m_cache.DrawClippedAtLeft(m_batch, x < 0 ? drawn.Grown(x) : x, y, text, style));
}

void TextCacheDrawer::DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                                  int firstColumn, int columns)
{
    if (SpikeTaken(m_batch, {.call = Render::SpikeTextCall::Columns,
                             .x = x,
                             .y = y,
                             .text = text,
                             .style = style,
                             .firstColumn = firstColumn,
                             .columns = columns}))
        return;
    const DrawnSizeScope drawn(m_batch);
    LogOnce(m_cache.DrawColumns(m_batch, x, y, text, style, drawn.Grown(firstColumn), drawn.Grown(columns)));
}

void TextCacheDrawer::DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text,
                                          const Render::Text::TextStyle& style, int firstColumn, int columns)
{
    if (SpikeTaken(m_batch, {.call = Render::SpikeTextCall::ColumnsAtPixels,
                             .x = pixelX,
                             .y = pixelY,
                             .text = text,
                             .style = style,
                             .firstColumn = firstColumn,
                             .columns = columns}))
        return;
    const DrawnSizeScope drawn(m_batch);
    LogOnce(m_cache.DrawColumnsAtPixels(m_batch, drawn.Grown(pixelX), drawn.Grown(pixelY), text, style,
                                        drawn.Grown(firstColumn), drawn.Grown(columns)));
}

void TextCacheDrawer::DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                                const Render::Text::BoxShape& box, bool clampY)
{
    if (SpikeTaken(m_batch, {.call = Render::SpikeTextCall::Boxed,
                             .x = x,
                             .y = y,
                             .text = text,
                             .style = style,
                             .box = box,
                             .clampY = clampY}))
        return;
    const DrawnSizeScope drawn(m_batch);
    const Render::Text::BoxShape grown{.width = drawn.Grown(box.width),
                                       .rows = drawn.Grown(box.rows),
                                       .prefixColumns = drawn.Grown(box.prefixColumns),
                                       .prefixColor = box.prefixColor};
    LogOnce(m_cache.DrawBoxed(m_batch, drawn.Grown(x), drawn.Grown(y), text, style, grown, clampY));
}

void TextCacheDrawer::LogOnce(const Core::Expected<void, std::string>& drawn)
{
    if (!drawn.HasValue() && m_logged.insert(drawn.Error()).second)
    {
        m_log.Error("un texto no se dibuja: {}", drawn.Error());
    }
}
} // namespace Client::Render::Frame
