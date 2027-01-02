#include "Core/Expected.h"
#include "Gui/PetWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Pets/PetView.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The pet window's and the raven label's documents (interface step 6): opened at Enter, closed at Leave, with their
// port for the HUD. Each layer is shown on its canvas at the pet's turn, and in a draw it is drawn there, over what
// came before it and under what follows. A layer with nothing to show is not shown.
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
        const Render::CanvasTransform canvas =
            CanvasOf(frame, window ? Render::Canvas::Right : Render::Canvas::RightTop);
        const std::optional<Kernel::PetLayout> layout = windows.Show(layer, view, canvas);
        DrawTheDocument(frame, windows, canvas, layer);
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
    if (auto opened = OpenInto(frame.pet, frame, "la ventana de la mascota no abre"); !opened.HasValue())
        return opened;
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
