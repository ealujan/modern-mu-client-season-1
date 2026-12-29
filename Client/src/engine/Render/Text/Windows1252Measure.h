#pragma once

#include "EngineApi.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <string_view>

namespace Client::Render::Text
{
// The measure the game's code gets while some of its texts are still Windows-1252 bytes, as the original's tables and
// the packets bring them: reads each text in either encoding (Core::ReadMixed) and measures it in `measure`, which
// takes UTF-8. It goes away when the game's texts are UTF-8 (docs/superpowers/plans/2026-12-14-utf8-text-and-i18n.md,
// tasks C3 to C5).
class ENGINE_API Windows1252Measure final : public ITextMeasure
{
public:
    // `measure` outlives it.
    explicit Windows1252Measure(const ITextMeasure& measure);

    [[nodiscard]] TextExtent Measure(FontKind font, std::string_view text) const override;
    [[nodiscard]] float LetterGrowth(FontKind font) const override;

private:
    const ITextMeasure& m_measure;
};
} // namespace Client::Render::Text
