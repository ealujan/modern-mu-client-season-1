#pragma once

#include "Gui/CharacterWindows.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/CharacterScenes.h"
#include "support/SkinDocuments.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Hud/GameCharacterHud.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// The character window's season1 document on a host, and the port that hands the HUD's view to it and draws it into
// the host's list, at the point of the frame where the HUD calls the port (character Task 7).
namespace Client::Tests
{
struct CharacterDocuments
{
    explicit CharacterDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                                std::string skinName = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skinName))
    {
        character = documents.OpenWindows<GameGui::CharacterWindows>();
    }

    [[nodiscard]] Render::CanvasTransform Right() const
    {
        return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    }

    // The port the HUD's turn gets: the view shown and drawn, and its zones' layout.
    Hud::CharacterPorts Ports()
    {
        return Hud::CharacterPorts{
            .show = [this](const Hud::CharacterView& view) -> std::optional<Kernel::CharacterLayout>
            {
                const std::optional<Kernel::CharacterLayout> layout = character->Show(view, Right());
                character->Draw(Right(), documents.list);
                return layout;
            }};
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::CharacterWindows> character;
};

// The window's turn of `state` on a fresh scene with `ports`, started as the recording entered it.
inline Core::Expected<void, std::string> DrawTheCharacterState(CharacterScene& scene, const FamilyState& state,
                                                               Core::PixelSize screen, const Hud::CharacterPorts& ports)
{
    scene.sprites.Begin(screen);
    state.setUp(scene);
    EnterAsInTheFrame(scene.sprites, scene.world.Panels(), FamilyWindow::Character);
    Ui::GameHudContext context = CharacterContextOf(scene);
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    return Hud::DrawTheCharacterWindow(context, &ports);
}
} // namespace Client::Tests
