#pragma once

#include "Render/PackedColor.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"
#include "Ui/Widget.h"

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

// A clickable place of the chaos box mode and the jewel mix: its zone of dialogo-mezcla.rml (empty for none) and the
// original's box of the mouse test over it, edges included.
struct DialogPlace
{
    std::string_view zone{};
    int index = -1;
    Rect box{};
};

struct DialogButtonView
{
    // "aceptar" (ok/ok2), "cancelar" (cancel/cancel2), "menu", "suerte" (0x646), and the mix's "caja", "caja-clara" and
    // "caja-blanca" (0xf0, tinted by MixTintOf), and the panels' "ventana".
    std::string art{};
    // "normal" or "encima"; the mix's, also "elegido", "no-elegido" and "gris"; the panels', also "apretado" and
    // "deshabilitado"
    std::string state{};
    float x = 0.0f; // exact, as drawn
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string label{};      // UTF-8, empty without one
    DialogRowView labelRow{}; // its place and kind when drawn
    bool noItem = false;      // 0x9a's yes without the item, in (1; 0.3; 0.3)
    // The index of its zone `boton`: its place in 0x7d368b8 (0xa8's third, 2), or 0x9c's yes and no.
    int zone = 0;
    // The panels' dialog's (art "ventana", state ViewOfTheButton's kind): the gray it is painted in follows the mouse,
    // and a pressed button with the mouse outside is painted as idle.
    bool mouseOver = false;
    // The mix's: how many of the view's rows are drawn before this button.
    std::size_t rowsBefore = 0;
    // The mix's: where the mouse lights it, and where a press takes it when that is another box (`-clic`).
    DialogPlace light{};
    DialogPlace press{};
};

// The mix's places. 0x8e's two modes are drawn 10 lower than their step takes them (Q-C945).
[[nodiscard]] constexpr DialogPlace ChaosModeLight(int mode)
{
    return {.zone = "modo", .index = mode, .box = {.x = 245, .y = 190 + 85 * mode, .width = 150, .height = 35}};
}
[[nodiscard]] constexpr DialogPlace ChaosModePress(int mode)
{
    return {.zone = "modo-clic", .index = mode, .box = {.x = 245, .y = 180 + 85 * mode, .width = 150, .height = 35}};
}
// 0xa1's two buttons and its cancel.
[[nodiscard]] constexpr DialogPlace JewelMenuButton(int button)
{
    return {.zone = "opcion", .index = button, .box = {.x = 245, .y = 190 + 65 * button, .width = 150, .height = 35}};
}
[[nodiscard]] constexpr DialogPlace JewelMenuClose()
{
    return {.zone = "cancelar", .box = {.x = 279, .y = 320, .width = 81, .height = 25}};
}
// 0xa2's jewels, drawn every 90 from 235 and taken every 80 from 245 (Q-C951); its bundles, drawn 170 wide and taken
// 150 wide; and its cancel.
[[nodiscard]] constexpr DialogPlace JewelKindLight(int kind)
{
    return {.zone = "joya", .index = kind, .box = {.x = 235 + 90 * kind, .y = 185, .width = 80, .height = 25}};
}
[[nodiscard]] constexpr DialogPlace JewelKindPress(int kind)
{
    return {.zone = "joya-clic", .index = kind, .box = {.x = 245 + 80 * kind, .y = 185, .width = 80, .height = 25}};
}
[[nodiscard]] constexpr DialogPlace JewelBundleLight(int bundle)
{
    return {.zone = "paquete", .index = bundle, .box = {.x = 235, .y = 225 + 45 * bundle, .width = 170, .height = 35}};
}
[[nodiscard]] constexpr DialogPlace JewelBundlePress(int bundle)
{
    return {
        .zone = "paquete-clic", .index = bundle, .box = {.x = 245, .y = 225 + 45 * bundle, .width = 150, .height = 35}};
}
[[nodiscard]] constexpr DialogPlace JewelChoiceClose()
{
    return {.zone = "cancelar", .box = {.x = 279, .y = 365, .width = 81, .height = 25}};
}
// 0xa4. Its float edges (279.5, 234.5, 324.5, 80 wide) over a mouse in whole units are these boxes. The cancel alone
// has a zone of its own: until the next draw after a jewel is chosen the document still holds it, far from the other.
[[nodiscard]] constexpr DialogPlace UnmixKind(int kind)
{
    return {.zone = "joya-separar", .index = kind, .box = {.x = 235 + 80 * kind, .y = 160, .width = 80, .height = 25}};
}
[[nodiscard]] constexpr DialogPlace UnmixCloseAlone()
{
    return {.zone = "cerrar", .box = {.x = 280, .y = 200, .width = 79, .height = 25}};
}
// 10 under the list, whose bottom is its height and 0xf0.
[[nodiscard]] constexpr DialogPlace UnmixOk(int listHeight)
{
    return {.zone = "aceptar", .box = {.x = 235, .y = listHeight + 250, .width = 79, .height = 25}};
}
[[nodiscard]] constexpr DialogPlace UnmixCancel(int listHeight)
{
    return {.zone = "cancelar", .box = {.x = 325, .y = listHeight + 250, .width = 79, .height = 25}};
}
// 0xa6's OK.
[[nodiscard]] constexpr DialogPlace JewelResultOk()
{
    return {.zone = "aceptar", .box = {.x = 287, .y = 170, .width = 65, .height = 25}};
}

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
    float timerY = 0.0f;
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
