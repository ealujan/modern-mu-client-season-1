#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// season1's documents for the old windows (interface step 6, family 4c): one document per kind (marco.rml for a bare
// frame, caja.rml for the message boxes, agregar-amigo.rml), bound to one model
// "oldWindows" that holds the frame's fields and the fields of the kind shown. The game places the windows, so the
// documents take no input and draw where the views say; only carta-retrato.rml has a zone, `help`, which the click on
// the portrait's help icon follows.
namespace Client::GameGui
{
inline constexpr std::string_view OldWindowsModelName = "oldWindows";

// What the old windows' documents must know that no field says (a paragraph of contracts.md): the words their `kind`
// attributes take, and which colours are data. A look that is a closed set is a `kind` and its colour is the skin's
// (RCSS `mu-tint`): the buttons, the bands, the window list's background, edges and stripes, the chat lines. The text
// colours of a row are not: they are the colours the original's DC held when it drew the row (a chat's by the line's
// own kind number, a friend's by its state, a letter's by its row), computed per row, so they travel as data (`color`,
// `background`, `nameColor`...) and a skin recolours a kind of text with `mu-tint`.
inline constexpr std::string_view OldWindowsContractNotes =
    "- The old windows' documents name a look by its `kind`, in Spanish: a button is `normal`, `encima`, `apretado` "
    "or\n"
    "  `deshabilitado`; a chosen row's band is `elegida` (or `elegida-con-teclas`); a chat line is `sistema` or\n"
    "  `miembro`; a letter is `leida` or `nueva`; a window that lost the focus is `apagada`; a stripe of the window\n"
    "  list is `elegida` or `en-espera`; the window list's own pieces are `fondo` and `borde`, and the blink reaches "
    "them\n"
    "  as a number (`listBlink`, `listBackBlink`: the alpha the original's palette makes of it). A text's colour is\n"
    "  data: the colours the original's DC held for that row, not a closed set. The friend icons of the bar live in "
    "this model too (`icons...`): there is no\n"
    "  separate `friendIcons` section.\n"
    "- The letter's portrait, `carta-retrato`, is drawn after the 3D character, over it. `portraitBlank` (the black "
    "square\n"
    "  and the logo) and `portraitHelp` (the help's icon) exclude each other. Its zone `help` is where a click shows "
    "or\n"
    "  hides the help, from the portrait's corner; without it the click stays at the original's box.";

// The old windows' documents, in the order of their layers.
inline constexpr std::array<std::string_view, 10> OldWindowDocumentNames{
    "marco",  "caja",   "agregar-amigo", "lista-ventanas", "amigos-barra",
    "amigos", "charla", "carta-leer",    "carta-escribir", "carta-retrato"};

// The model "oldWindows": the frame's fields and the fields of the kind shown, each from a view. The model keeps
// pointers to its own variables.
class GAME_API OldWindowsModel
{
public:
    OldWindowsModel();
    OldWindowsModel(const OldWindowsModel&) = delete;
    OldWindowsModel& operator=(const OldWindowsModel&) = delete;
    OldWindowsModel(OldWindowsModel&&) = delete;
    OldWindowsModel& operator=(OldWindowsModel&&) = delete;
    ~OldWindowsModel();

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields of the window's kind and its frame from `view`, each that differs from what the documents show marked
    // Changed.
    void Fill(const Ui::OldWindowView& view);
    void FillTheIcons(const Ui::FriendIconsView& view);
    void FillThePortrait(const Ui::LetterPortraitView& view);

private:
    struct State;
    Gui::GuiModel m_model{std::string(OldWindowsModelName)};
    std::unique_ptr<State> m_state;
};

class GAME_API OldWindowDocuments
{
public:
    // The kinds' documents on `host`, which outlives them (one skin's: DocumentLayers::Open).
    [[nodiscard]] static Core::Expected<std::unique_ptr<OldWindowDocuments>, std::string> Open(Gui::GuiHost& host);
    ~OldWindowDocuments();
    OldWindowDocuments(const OldWindowDocuments&) = delete;
    OldWindowDocuments& operator=(const OldWindowDocuments&) = delete;
    OldWindowDocuments(OldWindowDocuments&&) = delete;
    OldWindowDocuments& operator=(OldWindowDocuments&&) = delete;

    // The kind's document shows `view` (Changed for what differs from what it last showed), laid out on `canvas`.
    void Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas);
    // The kind's document, as last shown, into `list`.
    void Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

    // What the scene's stage and the tests do for each old window at its turn (the one place that does it): `view`'s
    // document is shown and drawn into `list`; when it drew, the batch is flushed and then the list; and whether it
    // drew or not, the batch is left as the ported window left it (the next piece finds it so). The window list's
    // document draws nothing while the list is hidden, which is most frames: the hand-off is still its own.
    void Present(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas, Render::GuiDrawList& list,
                 Render::SpriteBatch& sprites, const std::function<void()>& flushSprites,
                 const std::function<void()>& flushGui);

    // The bar's friends icons (0x4a5120), which its own document shows: `amigos-barra.rml`, between the bar's layers.
    void ShowTheIcons(const Ui::FriendIconsView& view, const Render::CanvasTransform& canvas);
    void DrawTheIcons(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

    // The letters' portrait's 2D pieces (`carta-retrato.rml`), which the scene draws after the 3D portrait: shown,
    // drawn into `list` and, when it drew, the batch flushed and then the list. Returns where the document put the zone
    // `help`, from the portrait's corner (none when it has none).
    std::optional<Kernel::LayoutBox> PresentThePortrait(const Ui::LetterPortraitView& view,
                                                        const Render::CanvasTransform& canvas,
                                                        Render::GuiDrawList& list,
                                                        const std::function<void()>& flushSprites,
                                                        const std::function<void()>& flushGui);

private:
    OldWindowDocuments();

    // Before the layers, which read it.
    OldWindowsModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
