#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DialogWindows.h"
#include "Gui/SkinFiles.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/ModuleStates.h"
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
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // The open dialog of `scene` as the HUD draws it, with these documents in place of the ported drawing.
    Core::Expected<void, std::string> Draw(DialogScene& scene)
    {
        Ui::GameHudContext context = DialogContextOf(scene);
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
        states.dialogs = &ports;
        return Hud::Dialogs::DrawTheGameDialogs(context, states);
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::DialogWindows> windows;
    Ui::DialogPorts ports;
};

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
} // namespace Client::Tests
