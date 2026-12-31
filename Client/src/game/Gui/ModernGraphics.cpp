#include "Gui/ModernGraphics.h"

#include "Gui/OptionsPanel.h"
#include "Render/SceneEffects.h"

#include <array>

namespace Client::GameGui
{
namespace
{
struct Row
{
    bool OptionsView::*shown;
    bool Render::SceneEffects::*effect;
};

constexpr std::array<Row, 8> Rows{{
    {.shown = &OptionsView::smoothEdges, .effect = &Render::SceneEffects::edges},
    {.shown = &OptionsView::sharpTextures, .effect = &Render::SceneEffects::filtering},
    {.shown = &OptionsView::lightGlow, .effect = &Render::SceneEffects::glow},
    {.shown = &OptionsView::realShadows, .effect = &Render::SceneEffects::shadows},
    {.shown = &OptionsView::detailedLight, .effect = &Render::SceneEffects::light},
    {.shown = &OptionsView::contactShadows, .effect = &Render::SceneEffects::contact},
    {.shown = &OptionsView::softEffects, .effect = &Render::SceneEffects::softness},
    {.shown = &OptionsView::mapColors, .effect = &Render::SceneEffects::grading},
}};
} // namespace

ModernGraphics ModernGraphicsOf(const OptionsView& view)
{
    ModernGraphics graphics{.on = view.modernGraphics};
    for (const Row& row : Rows)
        graphics.effects.*row.effect = view.*row.shown;
    return graphics;
}

void ShowModernGraphics(const ModernGraphics& graphics, OptionsView& view)
{
    view.modernGraphics = graphics.on;
    for (const Row& row : Rows)
        view.*row.shown = graphics.effects.*row.effect;
}
} // namespace Client::GameGui
