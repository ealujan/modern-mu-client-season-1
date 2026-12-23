#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/QuestWindows.h"
#include "Gui/SkinFiles.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Quests/QuestWindow.h"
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

// The quest window's season1 document on a host, and the port that hands the HUD's view to it and draws it into the
// host's list, at the point of the frame where the HUD calls the port (character Task 9).
namespace Client::Tests
{
struct QuestWindowsRig
{
    explicit QuestWindowsRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                             std::string skinName = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skinName))
    {
        quests = documents.OpenWindows<GameGui::QuestWindows>();
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    }

    // The port the HUD's turn gets: the document shown and drawn, as the scene does, and its zones' layout.
    Quests::QuestPorts Ports()
    {
        return Quests::QuestPorts{.show = [this](const Quests::QuestView& view) -> std::optional<Kernel::QuestLayout>
                                  {
                                      if (view.window == 0 && !view.buttonShown)
                                          return std::nullopt;
                                      const std::optional<Kernel::QuestLayout> layout = quests->Show(view, Canvas());
                                      quests->Draw(Canvas(), documents.list);
                                      return layout;
                                  }};
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::QuestWindows> quests;
};

// The quest's turn of `state` on a fresh scene with `ports`, started as the recording entered it; the caller keeps the
// state's interface size for as long as it uses the scene.
inline Core::Expected<void, std::string> DrawTheQuestState(CharacterScene& scene, const FamilyState& state,
                                                           Core::PixelSize screen, const Quests::QuestPorts& ports)
{
    scene.sprites.Begin(screen);
    state.setUp(scene);
    EnterAsInTheFrame(scene.sprites, scene.world.Panels(), FamilyWindow::Quest);
    scene.world.States().quest.ports = ports;
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = CharacterContextOf(scene);
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    return Quests::DrawTheQuestWindow(context, panels, scene.world.States().quest, scene.world.States().tables);
}
} // namespace Client::Tests
