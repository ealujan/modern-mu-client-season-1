#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/PetWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Pets/PetView.h"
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

// The pet window's and the raven label's documents (interface step 6): opened at Enter, closed at Leave, with their
// port for the HUD. Each layer is shown on its canvas at the pet's turn, and in a draw it is drawn there, after the
// batch with the ported 2D before it and before what follows. A layer with nothing to show is not shown.
namespace Client::Scenes
{
namespace
{
Pets::PetPorts PetPortsOf(GameFrame& frame, GameGui::PetWindows& windows)
{
    auto show = [&frame, &windows](Pets::PetLayer layer, const Pets::PetView& view) -> std::optional<Kernel::PetLayout>
    {
        const bool window = layer == Pets::PetLayer::Window;
        if (!(window ? view.characterOpen : view.ravenShown))
            return std::nullopt;
        const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
        const Render::CanvasTransform canvas =
            Render::ScreenLayout::For(screen).Transform(window ? Render::Canvas::Right : Render::Canvas::RightTop);
        const std::optional<Kernel::PetLayout> layout = windows.Show(layer, view, canvas);
        if (frame.canvas != nullptr)
        {
            frame.canvas->flushSprites();
            windows.Draw(layer, canvas, frame.canvas->gui);
            frame.canvas->flushGui();
        }
        return layout;
    };
    return Pets::PetPorts{.show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenThePet(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseThePet(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto pet = GameGui::PetWindows::Open(*frame.context.gui);
    if (!pet.HasValue())
        return Core::Unexpected("la ventana de la mascota no abre: " + pet.Error());
    frame.pet = std::move(pet).Value();
    frame.context.world->States().petWindow.ports = PetPortsOf(frame, *frame.pet);
    return {};
}

void CloseThePet(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().petWindow.ports = {};
    frame.pet.reset();
}
} // namespace Client::Scenes
