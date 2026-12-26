#pragma once

#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// The castle windows' season1 documents (interface step 6, family 8): asedio-registro.rml and asedio-caza.rml on the
// Right canvas, bound to a model "castillo" that holds a CastleRegistrationView or a CastleHuntView. The documents take
// no input: the game keeps every press, and reads the places it clicks from their zones (Zone). Senior's window has no
// document.
namespace Client::GameGui
{
class CastleModel;

inline constexpr std::string_view CastleModelName = "castillo";
inline constexpr std::array<std::string_view, 2> CastleDocumentNames{"asedio-registro", "asedio-caza"};

// What the castle's kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view CastleContractNotes =
    "- `page` is the registration's (`estado`, `inscripcion`, `marcas`, `aviso` or `lista`), `mode` the hunting\n"
    "  ground's (`administrador`, `visitante`, `cerrada` or `simple`).\n"
    "- A tab's `kind` is `elegida` or `normal`; a row's is `elegida`, `inscripta` or empty. A line's `kind` is its\n"
    "  color and font (`titulo`, `normal`, `nota`, `rosa`, `negro`, `alcanza` or `no-alcanza`) and `slot` its place.\n"
    "- `columns` are the game's measure of a text, as `mu-text` reads them; the headers, rows and `bar` are in the\n"
    "  canvas's units, inside the box of `lista`.\n"
    "- `ventana` is the window; `solapa` (0 to 2) the tabs' art and `solapa-clic` what the game clicks; `boton` the\n"
    "  buttons by their number (register 0, apply 8, more 9, less 10, enter 11); `lista` the guilds' list;\n"
    "  `casilla` the checkbox and `casilla-clic` what the game clicks; `cerrar` the close button.";

class GAME_API CastleDocuments
{
public:
    // The skin's documents (season1's where it lacks them all) bound to a model "castillo". `host` and `log` outlive
    // them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<CastleDocuments>, std::string> Open(Gui::GuiHost& host,
                                                                                            Core::Log& log);
    // Closes them.
    ~CastleDocuments();
    CastleDocuments(const CastleDocuments&) = delete;
    CastleDocuments& operator=(const CastleDocuments&) = delete;
    CastleDocuments(CastleDocuments&&) = delete;
    CastleDocuments& operator=(CastleDocuments&&) = delete;

    // The layer's document laid out with the view's page, for its zones to answer.
    void Place(CastleSiege::CastleLayer layer, const CastleSiege::CastleViews& views,
               const Render::CanvasTransform& canvas);
    // The layer's view, its document laid out on `canvas` and updated. False for a window without a document.
    [[nodiscard]] bool Show(CastleSiege::CastleLayer layer, const CastleSiege::CastleViews& views,
                            const Render::CanvasTransform& canvas);
    // The layer's window, as last shown, into `list`.
    void Draw(CastleSiege::CastleLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the layer's document as last laid out, in whole units by truncation.
    [[nodiscard]] std::optional<Ui::Rect> Zone(CastleSiege::CastleLayer layer, std::string_view zone, int index) const;

private:
    CastleDocuments();

    // Before the layers, which read it.
    std::unique_ptr<CastleModel> m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    Core::Log* m_log = nullptr;
};
} // namespace Client::GameGui
