#include "Combat/DamageNumberDrawing.h"
#include "Combat/DamageView.h"
#include "Core/Expected.h"
#include "Gui/DamageWindow.h"
#include "Kernel/DrawTailState.h"
#include "Math/OriginalRotation.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>

// The damage numbers' document (over the world Task 9): opened at Enter, closed at Leave, filled and drawn at the
// tail's last stage.
namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheDamage(GameFrame& frame)
{
    CloseTheDamage(frame);
    if (frame.context.gui == nullptr)
        return {};
    auto opened = GameGui::OpenTheDamageWindow(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("los numeros de dano no abren: " + opened.Error());
    frame.damage = std::move(opened).Value();
    return {};
}

void CloseTheDamage(GameFrame& frame)
{
    frame.damage.reset();
}

void DrawTheDamage(GameFrame& frame, std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                   const Math::OriginalMatrix& view)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Combat::DamageView filled =
        Combat::FillTheDamage(canvas.models, damage, mode, view, frame.drawPass, canvas.screen);
    if (frame.damage == nullptr || filled.glyphs.empty())
        return;
    canvas.flushModels();
    canvas.flushSprites();
    GameGui::DrawTheDamageWindow(*frame.damage, filled, frame.drawPass.viewport, canvas.screen, canvas.gui);
    canvas.flushGui();
}
} // namespace Client::Scenes
