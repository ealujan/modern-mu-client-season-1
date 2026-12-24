#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/PetWindows.h"
#include "Gui/SkinFiles.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/GamePetWindow.h"
#include "Pets/PetView.h"
#include "Pets/PetWindowState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/CharacterScenes.h"
#include "support/SkinDocuments.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The pet window's and the raven label's season1 documents on a host, and the port that hands the HUD's view to them
// and draws them into the host's list, at the point of the frame where the HUD calls the port (character Task 8).
namespace Client::Tests
{
struct PetWindowsRig
{
    explicit PetWindowsRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                           std::string skinName = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skinName))
    {
        pet = documents.OpenWindows<GameGui::PetWindows>();
    }

    [[nodiscard]] Render::CanvasTransform Canvas(Pets::PetLayer layer) const
    {
        return Render::ScreenLayout::For(screen).Transform(layer == Pets::PetLayer::Window ? Render::Canvas::Right
                                                                                           : Render::Canvas::RightTop);
    }

    // The port the HUD's turn gets: the layer shown and drawn, as the scene does, and its zones' layout.
    Pets::PetPorts Ports()
    {
        return Pets::PetPorts{
            .show = [this](Pets::PetLayer layer, const Pets::PetView& view) -> std::optional<Kernel::PetLayout>
            {
                if (!(layer == Pets::PetLayer::Window ? view.characterOpen : view.ravenShown))
                    return std::nullopt;
                const std::optional<Kernel::PetLayout> layout = pet->Show(layer, view, Canvas(layer));
                pet->Draw(layer, Canvas(layer), documents.list);
                return layout;
            }};
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::PetWindows> pet;
};

// The pet's turn of `state` on a fresh scene with `ports`, started as the recording entered it; the caller keeps the
// state's interface size for as long as it uses the scene.
inline Core::Expected<void, std::string> DrawThePetState(CharacterScene& scene, const FamilyState& state,
                                                         Core::PixelSize screen, const Pets::PetPorts& ports)
{
    scene.sprites.Begin(screen);
    state.setUp(scene);
    EnterAsInTheFrame(scene.sprites, scene.world.Panels(), FamilyWindow::Pet);
    scene.world.States().petWindow.ports = ports;
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = CharacterContextOf(scene);
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    return Pets::DrawThePetWindow(context, panels, scene.world.States().petWindow);
}
} // namespace Client::Tests
