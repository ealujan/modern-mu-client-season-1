#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/DialogView.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The game's dialogs in season1 (interface step 6, family 7): dialogo-menu.rml (the Esc menu) and dialogo-aviso.rml
// (the notices' frame with its buttons, texts and EDIT), bound to one model "dialogs" that holds a Ui::DialogView.
// The documents take no input: the game keeps every press.
namespace Client::GameGui
{
inline constexpr std::string_view DialogModelName = "dialogs";
// The dialogs' documents, one for each Ui::DialogLayer they draw, in its order.
inline constexpr std::array<std::string_view, 2> DialogDocumentNames{"dialogo-menu", "dialogo-aviso"};

// The kinds the model "dialogs" gives, for contracts.md.
inline constexpr std::string_view DialogContractNotes =
    "- The dialogs name a look by a word, in Spanish. `dialogKind` is `menu` (the Esc menu), `aceptar`, `si-no`,\n"
    "  `numero` or `dinero`; a button's `art` is `menu`, `aceptar` or `cancelar` and its `state` `normal` or `encima`\n"
    "  (the mouse over it); a text's `kind` is `normal` (white) or `rojo`, and its `font` `normal`, `bold` or\n"
    "  `bigbold`. A text is centred at its `x` when `centered`.";

// What the documents show of a text and of a button: the fields as they read them.
struct DialogRowFields
{
    std::string text;
    int x = 0;
    int y = 0;
    bool centered = false;
    std::string font;
    std::string kind;

    friend bool operator==(const DialogRowFields&, const DialogRowFields&) = default;
};

struct DialogButtonFields
{
    std::string art;
    std::string state;

    friend bool operator==(const DialogButtonFields&, const DialogButtonFields&) = default;
};

struct DialogFields
{
    bool open = false;
    std::string kind;
    std::vector<DialogRowFields> rows;
    std::vector<DialogButtonFields> buttons;
    bool fieldShown = false;
    float fieldX = 0.0f;
    float fieldY = 0.0f;
    float fieldWidth = 0.0f;
    float fieldHeight = 0.0f;
    std::string fieldColor;
    std::string fieldBackground;
    EditFields field;
};

// The model "dialogs": each field of a Ui::DialogView the documents read, under its name after `dialog`
// (dialogKind, dialogRows...). The texts and the buttons are lists of records (item.text, item.x...; item.art,
// item.state), and the EDIT's are dialogFieldText, dialogFieldMasked and so on (contracts.md).
class GAME_API DialogModel
{
public:
    DialogModel();
    // The model keeps pointers to its own variables.
    DialogModel(const DialogModel&) = delete;
    DialogModel& operator=(const DialogModel&) = delete;
    DialogModel(DialogModel&&) = delete;
    DialogModel& operator=(DialogModel&&) = delete;
    ~DialogModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(const Ui::DialogView& view);

private:
    Gui::GuiModel m_model{std::string(DialogModelName)};
    // What the documents show.
    DialogFields m_shown;
    std::vector<Gui::GuiRecord> m_rows;
    std::vector<Gui::GuiRecord> m_buttons;
    EditNames m_fieldNames{"dialogField"};
};

class GAME_API DialogWindows
{
public:
    // The skin's dialog documents (season1's where it lacks one) bound to one model "dialogs". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<DialogWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~DialogWindows();
    DialogWindows(const DialogWindows&) = delete;
    DialogWindows& operator=(const DialogWindows&) = delete;
    DialogWindows(DialogWindows&&) = delete;
    DialogWindows& operator=(DialogWindows&&) = delete;

    // The open dialog's document is the one `view` names, filled with it; the others are not drawn.
    void ShowTheDialog(const Ui::DialogView& view);
    // `layer`'s document laid out on `canvas` and drawn into `list`, if it is the open dialog's.
    void Draw(Ui::DialogLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    DialogWindows();

    // Before the layers, which read it.
    DialogModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    std::optional<Ui::DialogLayer> m_openLayer;
};
} // namespace Client::GameGui
