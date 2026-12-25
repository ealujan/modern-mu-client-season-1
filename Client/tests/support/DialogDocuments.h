#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DialogWindows.h"
#include "Gui/GuildWindows.h"
#include "Gui/SkinFiles.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/Dialogs/GameDialogFill.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildState.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Hud/MoveWindowView.h"
#include "Kernel/WorldState.h"
#include "Render/ScreenLayout.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelRegistry.h"
#include "Session/SessionContexts.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/DialogView.h"
#include "Ui/UiCanvas.h"
#include "support/DialogScenes.h"
#include "support/SkinDocuments.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The dialogs' season1 documents on a host, and the port that hands the HUD's view to them and draws them into the
// host's list, at the point of the frame where the HUD calls it (dialogs Task 4).
namespace Client::Tests
{
struct DialogDocuments
{
    // `files` and `skin`: a skin of the test's own instead of the repository's.
    explicit DialogDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                             std::string skin = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skin))
    {
        windows = documents.OpenWindows<GameGui::DialogWindows>();
        if (windows != nullptr)
            ports.zones = &windows->Zones();
        ports.show = [this](const Ui::DialogView& view)
        {
            windows->ShowTheDialog(view);
            windows->Draw(view.layer, HudOf(screen), documents.list);
        };
        // The game opens the guild's documents after the dialogs', and each load forgets the templates read before it:
        // a document that looks one up after its own load fails here as in the game.
        later = documents.OpenWindows<GameGui::GuildWindows>(documents.log);
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // The panels' dialog or the /move window of `scene` (the piece of `state`), each at its function of the HUD with
    // these documents as its ports; the others as Draw.
    Core::Expected<void, std::string> DrawThePiece(DialogScene& scene, DialogPiece piece)
    {
        if (piece != DialogPiece::PanelDialog && piece != DialogPiece::Move)
            return Draw(scene);
        Ui::GameHudContext context = DialogContextOf(scene);
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        if (piece == DialogPiece::PanelDialog)
        {
            scene.world.States().guild.dialogPorts = ports;
            scene.world.States().guild.dialogPorts.zones = &windows->PanelZones();
            return Guild::DrawThePanelDialog(context, scene.world.Panels().delegated.panelDialog,
                                             scene.world.States().guild);
        }
        movePorts.zones = &windows->MoveZones();
        movePorts.show = [this](const Hud::MoveWindowView& view)
        {
            windows->ShowTheMoveWindow(view);
            windows->DrawTheMoveWindow(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Left),
                                       documents.list);
        };
        Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
        states.move = &movePorts;
        return Hud::DrawTheOverlays(context, states);
    }

    // The open dialog of `scene` as the HUD draws it, with these documents as its ports.
    Core::Expected<void, std::string> Draw(DialogScene& scene)
    {
        Ui::GameHudContext context = DialogContextOf(scene);
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        ports.itemBox = [this, &scene] { return std::optional(windows->ItemBox(scene.world.Dialogs())); };
        Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
        states.dialogs = &ports;
        return Hud::Dialogs::DrawTheGameDialogs(context, states);
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::DialogWindows> windows;
    std::unique_ptr<GameGui::GuildWindows> later;
    Ui::DialogPorts ports;
    Hud::MovePorts movePorts;
};

// The states of the panels' dialog and of the /move window recorded on `screen` (season1 draws them from Task 13 on).
// The /move window's design widths have screens of their own.
[[nodiscard]] inline std::vector<const DialogState*> PanelAndMoveStates(Core::PixelSize screen)
{
    std::vector<const DialogState*> states;
    for (const DialogState& state : DialogStates())
    {
        if (state.piece != DialogPiece::PanelDialog && state.piece != DialogPiece::Move)
            continue;
        const std::vector<Core::PixelSize> screens = DialogScreensOf(state);
        if (std::ranges::find(screens, screen) != screens.end())
            states.push_back(&state);
    }
    return states;
}

// The states of Task 1 whose open dialog is the Esc menu or a notice (the groups season1 draws from Task 4 on).
[[nodiscard]] inline std::vector<const DialogState*> MenuAndNoticeStates(const Tables::GameData& data)
{
    std::vector<const DialogState*> states;
    for (const DialogState& state : DialogStates())
    {
        if (state.piece != DialogPiece::Dialogs)
            continue;
        DialogScene scene(data);
        scene.sprites.Begin(Core::PixelSize{1024, 768});
        scene.Open(state);
        constexpr std::int32_t Ids[] = {0,    0x6e, 0x70, 0x6f, 0x1a, 0x1c, 0x87, 0x88, 0x8f, 0x72, 0x79, 0x7a, 0x7e,
                                        0x74, 0x75, 0x85, 0x86, 0x89, 0x90, 0x77, 0x78, 0x7f, 0x7d, 0x95, 0x73};
        if (std::ranges::find(Ids, scene.world.Dialogs().current) != std::end(Ids))
            states.push_back(&state);
    }
    return states;
}

// The states of the dialogs' stage whose open dialog is a message box or a question (the groups season1 draws from Task
// 7 on).
[[nodiscard]] inline std::vector<const DialogState*> BoxAndQuestionStates(const Tables::GameData& data)
{
    constexpr std::int32_t Ids[] = {0x8a, 0x8b, 0x8c, 0x8d, 0x97, 0x9b, 0x91, 0x94, 0x96,
                                    0x98, 0x99, 0x9a, 0x9c, 0xa3, 0xa8, 0xa9, 0xaa};
    std::vector<const DialogState*> states;
    for (const DialogState& state : DialogStates())
    {
        if (state.piece != DialogPiece::Dialogs)
            continue;
        DialogScene scene(data);
        scene.sprites.Begin(Core::PixelSize{1024, 768});
        scene.Open(state);
        if (std::ranges::find(Ids, scene.world.Dialogs().current) != std::end(Ids))
            states.push_back(&state);
    }
    return states;
}

// The states of the chaos box mode and the jewel mix (season1 draws them from Task 10 on).
[[nodiscard]] inline std::vector<const DialogState*> MixDocumentStates(const Tables::GameData& data)
{
    constexpr std::int32_t Ids[] = {0x8e, 0xa1, 0xa2, 0xa4, 0xa5, 0xa6};
    std::vector<const DialogState*> states;
    for (const DialogState& state : DialogStates())
    {
        if (state.piece != DialogPiece::Dialogs)
            continue;
        DialogScene scene(data);
        scene.sprites.Begin(Core::PixelSize{1024, 768});
        scene.Open(state);
        if (std::ranges::find(Ids, scene.world.Dialogs().current) != std::end(Ids))
            states.push_back(&state);
    }
    return states;
}

// Those whose fill goes to the end. The mix titles it stops at are not shown (the fill stops and the game ends): their
// four cases in quads.txt are the original's record, without a reader.
[[nodiscard]] inline std::vector<const DialogState*> BoxAndQuestionDocumentStates(const Tables::GameData& data)
{
    std::vector<const DialogState*> states = BoxAndQuestionStates(data);
    std::erase_if(states,
                  [&data](const DialogState* state)
                  {
                      DialogScene scene(data);
                      scene.sprites.Begin(Core::PixelSize{1024, 768});
                      scene.Open(*state);
                      Ui::GameHudContext context = DialogContextOf(scene);
                      const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
                      const Hud::ModuleStates modules = Session::HudModuleStatesOf(scene.world);
                      Ui::DialogView view;
                      return !Hud::Dialogs::FillTheOpenDialog(context, modules, view).HasValue();
                  });
    return states;
}
} // namespace Client::Tests
