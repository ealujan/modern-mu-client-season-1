#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/CharacterWindows.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The character window's document (interface step 6): opened at Enter, closed at Leave, with its port for the HUD. It
// is shown on the Right canvas at the window's turn, and in a draw it is drawn there, after the batch with the ported
// 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
Hud::CharacterPorts CharacterPortsOf(GameFrame& frame, GameGui::CharacterWindows& windows)
{
    auto show = [&frame, &windows](const Hud::CharacterView& view) -> std::optional<Kernel::CharacterLayout>
    {
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        const std::optional<Kernel::CharacterLayout> layout = windows.Show(view, right);
        if (frame.canvas != nullptr)
        {
            frame.canvas->flushSprites();
            windows.Draw(right, frame.canvas->gui);
            frame.canvas->flushGui();
        }
        return layout;
    };
    return Hud::CharacterPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheCharacter(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the window they capture goes.
    CloseTheCharacter(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto character = GameGui::CharacterWindows::Open(*frame.context.gui);
    if (!character.HasValue())
        return Core::Unexpected("la ventana del personaje no abre: " + character.Error());
    frame.character = std::move(character).Value();
    frame.context.world->States().characterPorts = CharacterPortsOf(frame, *frame.character);
    return {};
}

void CloseTheCharacter(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().characterPorts = {};
    frame.character.reset();
}
} // namespace Client::Scenes
