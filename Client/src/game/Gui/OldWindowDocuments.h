#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>

// season1's documents for the old windows (interface step 6, family 4c): one document per kind (marco.rml for a bare
// frame, caja.rml for the message boxes, agregar-amigo.rml, and the others as they land), bound to one model
// "oldWindows" that holds the frame's fields and the fields of the kind shown. The game places the windows, so the
// documents have no zones and take no input: they draw where the views say.
namespace Client::GameGui
{
inline constexpr std::string_view OldWindowsModelName = "oldWindows";

// What the old windows' documents must know that no field says (a paragraph of contracts.md): the words their `kind`
// attributes take. The documents bind the kind, never a palette index.
inline constexpr std::string_view OldWindowsContractNotes =
    "- The old windows' documents name a look by its `kind`, in Spanish: a button is `normal`, `encima`, `apretado` "
    "or\n"
    "  `deshabilitado`; a chosen row's band is `elegida` (or `elegida-con-teclas`); a chat line is `sistema` or\n"
    "  `miembro`; a letter is `leida` or `nueva`; a window that lost the focus is `apagada`; a stripe of the window\n"
    "  list is `elegida` or `en-espera`. The friend icons of the bar live in this model too (`icons...`): there is no\n"
    "  separate `friendIcons` section.";

// The old windows' documents, in the order of their layers.
inline constexpr std::array<std::string_view, 9> OldWindowDocumentNames{
    "marco",  "caja",   "agregar-amigo", "lista-ventanas", "amigos-barra",
    "amigos", "charla", "carta-leer",    "carta-escribir"};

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

private:
    struct State;
    Gui::GuiModel m_model{std::string(OldWindowsModelName)};
    std::unique_ptr<State> m_state;
};

class GAME_API OldWindowDocuments
{
public:
    // The kinds' documents on `host`, which outlives them (the skin's, or season1's where it lacks one).
    [[nodiscard]] static Core::Expected<std::unique_ptr<OldWindowDocuments>, std::string> Open(Gui::GuiHost& host);
    ~OldWindowDocuments();
    OldWindowDocuments(const OldWindowDocuments&) = delete;
    OldWindowDocuments& operator=(const OldWindowDocuments&) = delete;
    OldWindowDocuments(OldWindowDocuments&&) = delete;
    OldWindowDocuments& operator=(OldWindowDocuments&&) = delete;

    // Whether a document draws this kind (the others are drawn by Ui::DrawTheOldWindowView until their documents land).
    [[nodiscard]] static bool Draws(Ui::OldWindowKind kind);
    // The kind's document shows `view` (Changed for what differs from what it last showed), laid out on `canvas`.
    void Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas);
    // The kind's document, as last shown, into `list`.
    void Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

    // The bar's friends icons (0x4a5120), which its own document shows: `amigos-barra.rml`, between the bar's layers.
    void ShowTheIcons(const Ui::FriendIconsView& view, const Render::CanvasTransform& canvas);
    void DrawTheIcons(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    OldWindowDocuments();

    // Before the layers, which read it.
    OldWindowsModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
