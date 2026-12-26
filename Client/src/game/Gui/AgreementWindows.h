#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>

// Window 0x2000's season1 document (interface step 6, shop family): acuerdo.rml (stage 18), bound to one model
// "agreement" that holds an Npc::AgreementView. It takes no input: the game keeps every press, and reads the window's
// places back from its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view AgreementModelName = "agreement";
inline constexpr std::array<std::string_view, 1> AgreementDocuments{"acuerdo"};
// The contract's word on the window's zones, printed into contracts.md with its section.
inline constexpr std::string_view AgreementContractNotes =
    "- `window` is the window's corner and size; `checkbox`, `accept`, `back` and `close` count from it. A document\n"
    "  without a zone keeps the original's box. The original draws nothing where `close` is.";

// The model "agreement": the eight lines as line0 to line7, and accepted, acceptance, acceptLabel and backLabel. Its
// zones are window, checkbox, accept, back and close.
class GAME_API AgreementModel
{
public:
    AgreementModel();
    // The model keeps pointers to its own variables.
    AgreementModel(const AgreementModel&) = delete;
    AgreementModel& operator=(const AgreementModel&) = delete;
    AgreementModel(AgreementModel&&) = delete;
    AgreementModel& operator=(AgreementModel&&) = delete;
    ~AgreementModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Npc::AgreementView& view);

private:
    Gui::GuiModel m_model{std::string(AgreementModelName)};
    // What the document shows.
    Npc::AgreementView m_shown;
};

class GAME_API AgreementWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "agreement". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<AgreementWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~AgreementWindows();
    AgreementWindows(const AgreementWindows&) = delete;
    AgreementWindows& operator=(const AgreementWindows&) = delete;
    AgreementWindows(AgreementWindows&&) = delete;
    AgreementWindows& operator=(AgreementWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::AgreementLayout Show(const Npc::AgreementView& view, const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    AgreementWindows();

    // Before the layers, which read it.
    AgreementModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
