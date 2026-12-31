#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "EngineApi.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"

#include <set>
#include <string>
#include <string_view>

// A text that cannot be drawn (the store did not upload a box, it does not fit the slots, or making room would evict
// one still to be drawn) is skipped and logged once: the same text comes every frame. No message carries the text.
namespace Client::Render::Frame
{
class ENGINE_API TextCacheDrawer final : public ITextDrawer
{
public:
    // The cache, the batch, the log and `logged` must outlive it. Drawers that share `logged` log each error once
    // between them; without it, each logs its own.
    TextCacheDrawer(Render::Text::TextCache& cache, Render::SpriteBatch& batch, Core::Log& log,
                    std::set<std::string>* logged = nullptr);
    ~TextCacheDrawer() override = default;

    // A copy of a drawer that logs on its own would log what the first already did.
    TextCacheDrawer(const TextCacheDrawer&) = delete;
    TextCacheDrawer& operator=(const TextCacheDrawer&) = delete;
    TextCacheDrawer(TextCacheDrawer&&) = delete;
    TextCacheDrawer& operator=(TextCacheDrawer&&) = delete;

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override;
    // The growth of the letters on the batch's window (Render::Text::LetterGrowth).
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override;
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override;
    // Render::Text::TextCache::DrawFrom.
    void DrawFrom(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn);
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override;
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override;
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override;

private:
    void LogOnce(const Core::Expected<void, std::string>& drawn);

    Render::Text::TextCache& m_cache;
    Render::SpriteBatch& m_batch;
    Core::Log& m_log;
    std::set<std::string> m_own;
    std::set<std::string>* m_logged;
};
} // namespace Client::Render::Frame
