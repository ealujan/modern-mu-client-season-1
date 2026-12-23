#pragma once

#include "Render/PackedColor.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The game's dialogs and the panels' dialog as one view (interface step 6, family 7): what the frame's fill works out
// of the dialog's globals, as plain data that a season1 document shows. The writes the drawing did (the measures, the
// DC's font and colors, the EDITs' counters) happen in the fill, so showing the view writes nothing.
namespace Client::Ui
{
// The document that shows a dialog: dialogo-menu, dialogo-aviso, dialogo-caja, dialogo-pregunta, dialogo-mezcla and
// dialogo-paneles.
enum class DialogLayer : std::uint8_t
{
    Menu,
    Notice,
    Box,
    Question,
    Mix,
    Panels,
};

// The documents season1 has, one for each DialogLayer, in its order. The game, the scene and the documents read this
// table: a group without its document is drawn by the game.
inline constexpr std::array<std::string_view, 5> DialogDocumentNames{"dialogo-menu", "dialogo-aviso", "dialogo-caja",
                                                                     "dialogo-pregunta", "dialogo-mezcla"};

[[nodiscard]] constexpr bool HasADocument(DialogLayer layer)
{
    return static_cast<std::size_t>(layer) < DialogDocumentNames.size();
}

// One text the game draws, in its order.
struct DialogRowView
{
    std::string text{}; // UTF-8
    std::int32_t x = 0; // its left, or its centre with `centered` (0x623690)
    std::int32_t y = 0; // its top, as the game computes it
    bool centered = false;
    std::string font{}; // "normal", "bold" or "bigbold"
    // The color's. In the notices, "normal" or "rojo", the text's own ink. In the boxes and the questions it is the
    // glColor3f that tints the ink below: "normal" (white), "rojo", "amarillo", "respuesta-encima", "naranja",
    // "alerta", "celeste", and the events' "titulo", "cabecera" and "propio".
    std::string kind{};
    Render::PackedColor color{};
    Render::PackedColor background{};
    // In the mix, `kind` is the ink's ("normal", "rotulo", "titulo-mezcla" or "heredado", the one the game left) and
    // this the glColor3f that tints it: a word of MixTintOf.
    std::string tint{};
};

struct DialogButtonView
{
    // "aceptar" (ok/ok2), "cancelar" (cancel/cancel2), "menu", "suerte" (0x646), and the mix's "caja", "caja-clara" and
    // "caja-blanca" (0xf0, tinted by MixTintOf).
    std::string art{};
    std::string state{}; // "normal" or "encima"; the mix's, also "elegido", "no-elegido" and "gris"
    float x = 0.0f;      // exact, as drawn
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string label{};      // UTF-8, empty without one
    DialogRowView labelRow{}; // its place and kind when drawn
    bool noItem = false;      // 0x9a's yes without the item, in (1; 0.3; 0.3)
    // The index of its zone `boton`: its place in 0x7d368b8 (0xa8's third, 2), or 0x9c's yes and no.
    int zone = 0;
    // The mix's: how many of the view's rows are drawn before this button.
    std::size_t rowsBefore = 0;
};

// The mix's glColor3f by a button's art and state, as a word: "normal" (white: hovered, or left so), "apagado" (0.7),
// "claro" (0.8, 0xa1's cancel and 0xa6's OK), "gris" (0.5) or "elegido" (1; 1; 0.2). 0xa4's OK ("caja-blanca") stays
// white whatever its state. What is drawn after the button keeps it.
[[nodiscard]] constexpr std::string_view MixTintOf(std::string_view art, std::string_view state)
{
    if (art == "caja-blanca")
        return "normal";
    if (state == "normal")
        return art == "caja-clara" ? "claro" : "apagado";
    if (state == "elegido")
        return "elegido";
    return state == "encima" ? "normal" : "gris";
}

// 0x8c's left and right.
struct DialogArrow
{
    bool shown = false;
    std::string state;
};

struct DialogView
{
    bool open = false;
    std::int32_t id = 0;
    std::uint32_t openings = 0; // DialogState::openings of the dialog filled: the zones of a reopened one start over
    DialogLayer layer = DialogLayer::Notice;
    // "menu", "aceptar", "si-no", "numero", "dinero", "mensaje", "paginas", "respuestas", "evento", "advertencia",
    // "suerte", "tienda", "confirmar", "modo-mezcla", "joyas-menu", "joyas-eleccion", "joyas-separar",
    // "joyas-espera", "joyas-resultado" or "paneles".
    std::string kind;
    std::int32_t frameTop = 0; // the computed frames: 0x8d's rows, 0x9c's height, the panels' box
    std::int32_t frameRows = 0;
    std::int32_t frameHeight = 0;
    std::vector<DialogRowView> rows;
    std::vector<DialogButtonView> buttons;
    std::array<DialogArrow, 2> arrows{};
    // The tops of 0x8d's answers, those without a text included: their zones `respuesta`.
    std::vector<std::int32_t> answerTops;
    bool fieldShown = false;
    EditView field;
    float fieldX = 0.0f;
    float fieldY = 0.0f;
    float fieldWidth = 0.0f;
    float fieldHeight = 0.0f;
    // The EDIT's own ink and box (+0x9c and +0xa0): its owners leave them as they set them last.
    Render::PackedColor fieldColor{};
    Render::PackedColor fieldBackground{};
    bool timerShown = false;
    float timerWidth = 0.0f;
    float timerDu = 0.0f;
    bool listShown = false;
    OldListFrame list;
    std::vector<DialogRowView> listRows;
    // The list is drawn before the button of this index (its rows are `listRows`, their kind RowKindOf's).
    std::size_t buttonsBeforeList = 0;
    // The glColor3f the boxes and the questions leave set, as a row's kind; the next piece gets it.
    std::string leftKind = "normal";
    bool itemShown = false; // 0x633110 draws the dialog item this frame
};

// Where the dialog's 3D item stands, the original's box by default.
struct DialogItemBox
{
    float x = 245.0f;
    float y = 115.0f;
    float width = 40.0f;
    float height = 60.0f;
};

class DialogZones;

// What shows the view in place of the ported drawing.
struct DialogPorts
{
    std::function<void(const DialogView& view)> show;      // at the dialog's point
    std::function<std::optional<DialogItemBox>()> itemBox; // the zone `objeto`, as last laid out
    const DialogZones* zones = nullptr;                    // where the documents put the buttons; null: the original's
};
} // namespace Client::Ui
