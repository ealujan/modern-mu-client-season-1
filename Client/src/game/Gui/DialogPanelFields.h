#pragma once

#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiModel.h"
#include "Gui/OldWindowFields.h"
#include "Ui/DialogView.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// The panels' dialog (0x660830) as dialogo-paneles.rml reads it, on its own model: the box in pieces, the lines, the
// field with its background, the timer's two bars and at most two old buttons.
namespace Client::GameGui
{
inline constexpr std::string_view PanelDialogModelName = "panels";

// The kinds the model "panels" gives, for contracts.md.
inline constexpr std::string_view PanelDialogContractNotes =
    "- The panels' dialog: `panelsFrame` holds its box, `borde` or `fila`, each with its `top`, `height` and `uv` "
    "(the\n"
    "  last row is what is left of the height). A button's `kind` is `normal`, `encima`, `apretado` or\n"
    "  `deshabilitado` and `over` is `si` with the mouse on it; a skin places it with `.sitio .dentro`. There are "
    "two:\n"
    "  `panelsButton0` and `panelsButton1`, at `panelsLeft0`, `panelsTop0` and so on.\n"
    "- The panels' dialog's zone `boton` (index 0 the OK, Yes or Confirm; 1 the No or Cancel) is where a button "
    "lights\n"
    "  and takes the press, so a skin that moves it inside `.dentro` moves the click. Only `left` and `top` in dp "
    "place\n"
    "  it. The dialog uses the game's boxes until its first draw.";

struct PanelPieceFields
{
    std::string art;
    float top = 0.0f;
    float height = 0.0f;
    std::string uv;

    friend bool operator==(const PanelPieceFields&, const PanelPieceFields&) = default;
};

struct PanelRowFields
{
    std::string text;
    int x = 0;
    int y = 0;
    std::string font;
    std::string color;
    std::string background;

    friend bool operator==(const PanelRowFields&, const PanelRowFields&) = default;
};

// The buttons the dialog's flags show: the OK, or two.
inline constexpr std::size_t PanelButtons = 2;

struct PanelDialogFields
{
    bool open = false;
    std::vector<PanelPieceFields> frame;
    std::vector<PanelRowFields> rows;
    bool fieldShown = false;
    float fieldX = 0.0f;
    float fieldY = 0.0f;
    float fieldWidth = 0.0f;
    float fieldHeight = 0.0f;
    float fieldBackLeft = 0.0f;
    float fieldBackTop = 0.0f;
    std::string fieldColor;
    std::string fieldBackground;
    EditFields field;
    bool timerShown = false;
    float timerTop = 0.0f;
    float timerWidth = 0.0f;
    std::string timerUv;
    std::array<std::vector<OldButtonFields>, PanelButtons> buttons;
    std::array<float, PanelButtons> lefts{};
    std::array<float, PanelButtons> tops{};
};

// The model "panels": the fields of a panels' Ui::DialogView (contracts.md).
class GAME_API PanelDialogModel
{
public:
    PanelDialogModel();
    // The model keeps pointers to its own variables.
    PanelDialogModel(const PanelDialogModel&) = delete;
    PanelDialogModel& operator=(const PanelDialogModel&) = delete;
    PanelDialogModel(PanelDialogModel&&) = delete;
    PanelDialogModel& operator=(PanelDialogModel&&) = delete;
    ~PanelDialogModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Ui::DialogView& view);

private:
    template <typename Visit> void EachField(const PanelDialogFields& view, Visit& visit);

    Gui::GuiModel m_model{std::string(PanelDialogModelName)};
    // What the document shows.
    PanelDialogFields m_shown;
    std::vector<Gui::GuiRecord> m_frame;
    std::vector<Gui::GuiRecord> m_rows;
    std::array<std::vector<Gui::GuiRecord>, PanelButtons> m_buttons;
    EditNames m_fieldNames{"panelsField"};
};
} // namespace Client::GameGui
