#pragma once

#include "Core/Expected.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/FontSet.h"
#include "Tooltips/TooltipBox.h"
#include "Ui/GameHudContext.h"
#include "Ui/TooltipView.h"

#include <cstdint>
#include <string>
#include <vector>

// The tooltips' port of a test without documents, and what the boxes it takes hold (tooltips Task 9).
namespace Client::Tests
{
// Keeps each view and takes it, so that nothing is drawn. Given to a HUD's context as `&ports`.
struct KeptViews
{
    std::vector<Ui::TooltipView> views{};
    Ui::TooltipPorts ports{.show = [this](const Ui::TooltipView& view, const Render::CanvasTransform&)
                           {
                               views.push_back(view);
                               return true;
                           }};
};

// A line of a view, with its letters' font.
struct ViewText
{
    std::string text;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t firstColumn = 0;
    std::int32_t columns = 0;
    Render::Text::FontKind font{};
    Ui::TooltipKind kind{};
};

// Every view's lines and then its cells, in the order a box draws them.
inline std::vector<ViewText> TextsOf(const KeptViews& kept)
{
    std::vector<ViewText> texts;
    for (const Ui::TooltipView& view : kept.views)
    {
        for (const std::vector<Ui::TooltipLineView>* lines : {&view.lines, &view.cells})
        {
            for (const Ui::TooltipLineView& line : *lines)
                texts.push_back({.text = line.text,
                                 .x = line.left,
                                 .y = line.top,
                                 .firstColumn = line.firstColumn,
                                 .columns = line.columns,
                                 .font = line.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal,
                                 .kind = line.kind});
        }
    }
    return texts;
}

// The box of the first `count` lines of HudState::tooltip, as a caller of 0x5af090 puts it.
[[nodiscard]] inline Core::Expected<void, std::string> PutBox(Ui::GameHudContext& context, std::int32_t x,
                                                              std::int32_t y, std::int32_t count, std::int32_t width,
                                                              std::int32_t mode, bool framed)
{
    return Tooltips::PutTheTooltip(context, {.source = Ui::TooltipSource::Item,
                                             .x = x,
                                             .y = y,
                                             .count = count,
                                             .width = width,
                                             .mode = mode,
                                             .framed = framed});
}
} // namespace Client::Tests
