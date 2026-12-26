#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DialogMixFields.h"
#include "Gui/DialogPanelFields.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/MoveFields.h"
#include "Hud/MoveWindowView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/Dialogs.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The game's dialogs in season1 (interface step 6, family 7): dialogo-menu.rml (the Esc menu), dialogo-aviso.rml (the
// notices' frame with its buttons, texts and EDIT), dialogo-caja.rml (the message boxes), dialogo-pregunta.rml (the
// questions, with the zone `objeto` of the dialog's 3D item) and dialogo-mezcla.rml (the chaos box mode and the jewel
// mix, with its bundle list), bound to one model "dialogs" that holds a Ui::DialogView. dialogo-paneles.rml (the
// panels' dialog, model "panels") and mover.rml (the /move window, model "move") are shown at their own points, each on
// its own model, so that two shown in one frame do not write each other's rows again.
// The documents take no input: the game keeps every press, on the boxes of their documents' zones.

namespace Client::GameGui
{
inline constexpr std::string_view DialogModelName = "dialogs";
// The dialogs' documents, one for each Ui::DialogLayer they draw, in its order; the panels' is the last.
using Ui::DialogDocumentNames;
inline constexpr std::string_view MoveDocumentName = "mover";
// The zones of the documents: each button's art, where the mouse lights it, and its `-clic`, where a press takes it;
// one zone where both tests are the same (`boton`, `respuesta`, the shop's `aceptar` and `cancelar`, /move's `fila`
// and `cerrar`, and the mix's
// `opcion`, `joya-separar`, `aceptar`, `cancelar` and `cerrar`); `lista`, the bundle list's frame; and `objeto`, where
// the dialog's 3D item stands.
inline constexpr std::array<std::string_view, 24> DialogZoneNames{
    "fila",    "fila-clic", "aceptar",   "aceptar-clic", "cancelar",     "si",           "si-clic", "no",
    "no-clic", "boton",     "flecha",    "flecha-clic",  "respuesta",    "objeto",       "modo",    "modo-clic",
    "opcion",  "joya",      "joya-clic", "paquete",      "paquete-clic", "joya-separar", "cerrar",  "lista"};

// The kinds the model "dialogs" gives, for contracts.md.
inline constexpr std::string_view DialogContractNotes =
    "- The dialogs name a look by a word, in Spanish. `dialogKind` is `menu` (the Esc menu), `aceptar`, `si-no`,\n"
    "  `numero`, `dinero`, `mensaje`, `paginas`, `respuestas`, `evento`, `advertencia`, `suerte`, `tienda` or\n"
    "  `confirmar`; a button's `art` is `menu`, `aceptar`, `cancelar` or `suerte` and its `state` `normal` or\n"
    "  `encima` (the mouse over it); `noItem` is the yes of a question whose item is missing. A text's `font` is\n"
    "  `normal`, `bold` or `bigbold`, and it is centred at its `x` when `centered`.\n"
    "- A text's `kind` in the menu and the notices is its ink: `normal` (white) or `rojo`. In the boxes and the\n"
    "  questions it is the tint over the ink `color` on `background`: `normal` (white), `rojo`, `amarillo`,\n"
    "  `respuesta-encima`, `naranja`, `alerta`, `celeste`, `titulo`, `cabecera` and `propio` (season1's colours are\n"
    "  in dialogo.rcss).\n"
    "- `dialogLeftArrow` and `dialogRightArrow` are empty without an arrow, else `tope`, `normal`, `encima` or\n"
    "  `apretada`. `dialogFrame` holds the pieces of a box's frame, `borde` or `fila`, each with its `top` and\n"
    "  `height`.\n"
    "- A skin moves a button by moving its zones with it: the game tests the mouse and the press on them. `fila` and\n"
    "  `fila-clic` (index 0 to 4) are the Esc menu's rows, `aceptar` the OK of a notice, `si` and `no` the two of a\n"
    "  question and of a number box. The zone without `-clic` lights the button (its edges are the mouse test's), the\n"
    "  `-clic` one takes the press. `objeto` (in dialogo-pregunta) is where the dialog's 3D item stands. Their places\n"
    "  and sizes are in dp. A dialog uses the game's boxes until its first draw.\n"
    "- In the boxes and the questions, `boton` (index 0 to 2) is a button of a box or a question, `aceptar` and\n"
    "  `cancelar` the two of the personal shop's box, `flecha` and `flecha-clic` (index 0 the left, 1 the right) the\n"
    "  arrows of a paged box, and `respuesta` (index 0 to 9) an NPC's answer. A button stands where the game puts it\n"
    "  (`x`, `y`, from the opener) and a skin moves it from there, with the `.dentro` inside it. An answer is a place\n"
    "  too, at the game's `top`, whose `.dentro` holds its zone and its text. `boton`, `respuesta` and the shop's\n"
    "  `aceptar` and `cancelar` take both the light and the press. Only `left` and `top` in dp place an element or a\n"
    "  zone (its own and its parents'), never margin, padding, `transform`, `right`, `bottom` or %.\n"
    "- The chaos box and the jewel mix add the `dialogKind` words `modo-mezcla`, `joyas-menu`, `joyas-eleccion`,\n"
    "  `joyas-separar`, `joyas-espera` and `joyas-resultado`, the `art` `caja`, `caja-clara` (0xa1's cancel and "
    "0xa6's\n"
    "  OK, lighter at rest) and `caja-blanca` (0xa4's OK, never tinted), the `state` `elegido`, `no-elegido` and "
    "`gris`,\n"
    "  and the `kind` `rotulo` (a button's ink), `titulo-mezcla` (the title's ink) and `heredado` (an ink the game "
    "did\n"
    "  not choose): in the mix a text's `kind` is its ink. The mix's texts and buttons are pieces (`dialogMixBefore`,\n"
    "  `dialogMixAfter`), in the order the game draws them: `tint` and `textTint` are the colour laid over the art "
    "and\n"
    "  the text (`normal`, `apagado`, `claro`, `gris` or `elegido`) and `ink` the `kind` of the text's own colour.\n"
    "- The mix's zones: `modo` and `modo-clic` (index 0 and 1) are the chaos box's two modes; `opcion` (0 and 1) the\n"
    "  jewel menu's two buttons; `joya` and `joya-clic` (0 and 1) the two jewels of the choice and `joya-separar` (0\n"
    "  and 1) those of the unmix; `paquete` and `paquete-clic` (0 to 2) the three bundles; `aceptar`, `cancelar` and\n"
    "  `cerrar` (the unmix's cancel while no jewel is chosen) the OK and the cancels; and `lista` the bundle list's\n"
    "  frame, whose rows, bar and arrows the game counts from it. As elsewhere, a zone with `-clic` takes the press\n"
    "  and the one without it lights the button; the rest do both. A skin moves a button by its `.dentro` (the\n"
    "  `.sitio` has its zone as `zona` and its index as `indice`), and the list by `.lista .dentro`. The six dialogs "
    "share a\n"
    "  document: its parent has the open dialog's `dialogKind` word as its class, so that a rule moves one dialog's\n"
    "  piece alone (`.joyas-menu .sitio[zona=\"cancelar\"] .dentro`).";

// What the documents show of a text and of a button: the fields as they read them.
struct DialogRowFields
{
    std::string text;
    int x = 0;
    int y = 0;
    bool centered = false;
    std::string font;
    std::string kind;
    std::string color;
    std::string background;

    friend bool operator==(const DialogRowFields&, const DialogRowFields&) = default;
};

struct DialogButtonFields
{
    std::string art;
    std::string state;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string uv; // <mu-img>'s, of a box's OK and no
    bool noItem = false;
    int zone = 0;
    std::string label;
    int labelX = 0;
    int labelY = 0;
    bool labelCentered = false;
    std::string labelFont;
    std::string labelKind;
    std::string labelColor;
    std::string labelBackground;

    friend bool operator==(const DialogButtonFields&, const DialogButtonFields&) = default;
};

// A piece of a box's frame: "borde" (0xfc) or "fila" (0xfb).
struct DialogPieceFields
{
    std::string art;
    int top = 0;
    int height = 0;

    friend bool operator==(const DialogPieceFields&, const DialogPieceFields&) = default;
};

// A row of 0x8d's answers: the top of its place, and its text (empty for an answer without one), whose `textX` is the
// game's and whose top is the place's.
struct DialogAnswerFields
{
    int top = 0;
    std::string text{};
    int textX = 0;
    bool centered = false;
    std::string font{};
    std::string kind{};
    std::string color{};
    std::string background{};

    friend bool operator==(const DialogAnswerFields&, const DialogAnswerFields&) = default;
};

struct DialogFields
{
    bool open = false;
    std::string kind;
    std::vector<DialogRowFields> rows;
    std::vector<DialogButtonFields> buttons;
    std::vector<DialogPieceFields> frame;
    std::vector<DialogAnswerFields> answers;
    DialogMixFields mix;
    std::string leftArrow;
    std::string rightArrow;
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
    std::vector<Gui::GuiRecord> m_frame;
    std::vector<Gui::GuiRecord> m_answers;
    std::vector<Gui::GuiRecord> m_mixBefore;
    std::vector<Gui::GuiRecord> m_listBar;
    std::vector<Gui::GuiRecord> m_listRows;
    std::vector<Gui::GuiRecord> m_mixAfter;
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

    // The open dialog's document is the one `view` names, filled with it; the others are not drawn. A view of the
    // panels' layer fills the panels' document alone.
    void ShowTheDialog(const Ui::DialogView& view);
    // `layer`'s document laid out on `canvas` and drawn into `list`, if it is the open dialog's.
    void Draw(Ui::DialogLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The /move window's document filled with `view`, and laid out on `canvas` and drawn into `list`.
    void ShowTheMoveWindow(const Hud::MoveWindowView& view);
    void DrawTheMoveWindow(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // Where the open dialog's document put its buttons, for Ui::DialogPorts::zones.
    [[nodiscard]] const Ui::DialogZones& Zones() const;
    // The same for the panels' dialog's document and for the /move window's.
    [[nodiscard]] const Ui::DialogZones& PanelZones() const;
    [[nodiscard]] const Ui::DialogZones& MoveZones() const;
    // Where dialogo-pregunta's zone `objeto` puts the dialog's 3D item; the original's box until the document's first
    // draw after each opening.
    [[nodiscard]] Ui::DialogItemBox ItemBox(const Ui::DialogState& dialogs) const;

private:
    DialogWindows();
    [[nodiscard]] std::optional<Ui::Rect> ZoneOf(std::string_view zone, int index) const;

    // Before the layers, which read it.
    DialogModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    PanelDialogModel m_panelModel;
    std::unique_ptr<DocumentLayers> m_panelLayers;
    MoveModel m_moveModel;
    std::unique_ptr<DocumentLayers> m_moveLayers;
    bool m_panelOpen = false;
    bool m_moveOpen = false;
    std::optional<Ui::DialogLayer> m_openLayer;
    Ui::DialogZones m_zones;
    Ui::DialogZones m_panelZones;
    Ui::DialogZones m_moveZones;
};
} // namespace Client::GameGui
