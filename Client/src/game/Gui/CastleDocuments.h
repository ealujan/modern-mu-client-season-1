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
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// The castle windows' season1 documents (interface step 6, family 8): asedio-registro.rml, asedio-caza.rml and
// asedio-senior.rml on the Right canvas, bound to a model "castillo" that holds a CastleRegistrationView, a
// CastleHuntView or a CastleSeniorView. The documents take no input: the game keeps every press, and reads the places
// it clicks from their zones (Zone).
namespace Client::GameGui
{
class CastleModel;

inline constexpr std::string_view CastleModelName = "castillo";
inline constexpr std::array<std::string_view, 3> CastleDocumentNames{"asedio-registro", "asedio-caza", "asedio-senior"};

// What the castle's words, kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view CastleContractNotes =
    "- `page` is the registration's (`estado`, `inscripcion`, `marcas`, `aviso` or `lista`) or Senior's (`puertas`,\n"
    "  `estatuas`, `impuestos`, `mezcla`, `sin-permiso` or empty), `mode` the hunting ground's (`administrador`,\n"
    "  `visitante`, `cerrada` or `simple`).\n"
    "- A line's `slot` is its place: `aviso`, `aviso-2`, `inicio`, `fin`, `estado`, `proximo`, `proximo-fecha`,\n"
    "  `restante`, `marcas`, `propias` or `inscriptas` in the registration; `cabeza`, `nota-1` to `nota-3`,\n"
    "  `casilla`, `precio`, `maximo`, `paso-titulo`, `paso`, `entrada-1`, `entrada-2` or `cerrada-1` to `cerrada-4`\n"
    "  in the hunting ground. Its `kind` is its color and font: `normal`, `titulo` (bold), `alcanza` or\n"
    "  `no-alcanza` (the visitor's price, which the hero can pay or not; bold).\n"
    "- A tab's `kind` is `elegida` or `normal`; a row's is `elegida`, `inscripta` or empty. A button's `kind` is\n"
    "  `normal`, `encima`, `apretado` or `deshabilitado`.\n"
    "- `closeMode` is the close button's blend: `opaque`, `alpha` or `alpha-notest`, what the draw before it left.\n"
    "- `columns` are the game's measure of a text, as `mu-text` reads them. The list's `listBar`, `headers` and\n"
    "  `rows` are in the canvas's units, from the box of `lista`: the headers 12 units above it, the rows inside.\n"
    "  The list shows 18 rows whatever the box's height.\n"
    "- `ventana` is the window; `solapa` (0 to 2) the tabs' art and `solapa-clic` what the game clicks; `boton` the\n"
    "  buttons by their number: register 0 (`pageButton`), apply 8 (`commitButton`), more 9 (`plusButton`), less 10\n"
    "  (`minusButton`) and enter 11 (`enterButton`); `lista` the guilds' list; `casilla` the checkbox and\n"
    "  `casilla-clic` what the game clicks; `cerrar` the close button. The game reads nothing from `solapa` and\n"
    "  `casilla`; a box a document lacks stays the original's.\n"
    "- Senior's lines: `titulo`, `vida`, `defensa`, `recuperacion`, `mejora`, `mejora-vida`, `mejora-defensa` and\n"
    "  `mejora-recuperacion` (a gate's or a statue's); `impuesto-caos`, `impuesto-tienda`, `nota-1` to `nota-3`,\n"
    "  `explicacion-1` to `explicacion-6`, `dinero` and `retiro-1` to `retiro-3` (the taxes); `sin-permiso`, `nota-1`\n"
    "  to `nota-3` and `aviso-1` to `aviso-6` (the craft). Their kinds also are `rosa` and `negro`.\n"
    "- A tab of Senior's also says whether it is `open` (`elegida` or `normal`, by the page: a `prohibida` one may be\n"
    "  open) and `tall` (`si` or `no`: the fourth follows the third).\n"
    "- `npcs` are the 6 gates or the 4 statues: `shown`, `alive`, `chosen` and `statue` (`si` or `no`), `mode` the\n"
    "  art's blend and `full`, `life`, `defense` and `recovery` the bars' widths. `dead` says the chosen one is\n"
    "  destroyed. `cells` are the craft's 32, as the other grids' (`filled` and `mark`). `arrow0` to `arrow3` are\n"
    "  `normal` or `apretada`.\n"
    "- Senior's zones: `ventana`; `solapa` and `solapa-clic` (0 to 3); `puerta` and `puerta-clic` (0 to 5), `estatua`\n"
    "  and `estatua-clic` (0 to 3) and `plano-clic`, which the game asks before them; `flecha` (0 to 3); `boton` by\n"
    "  their number: repair or buy 1 (`actButton`), life 2, defense 3, recovery 4, taxes 5 (`applyButton`), money 6 "
    "and\n"
    "  craft 7; `grilla`, the craft's cells, and `cerrar`. The craft's window is `ventana` moved 3 units to the right\n"
    "  and its grid starts 2 units above `grilla`. The game reads nothing from `solapa`, `puerta` and `estatua`.";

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

    // The layer's document laid out with the view's page, for its zones to answer. It is laid out once: nothing
    // happens while that document, page and canvas are the last ones laid out.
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
    // What a document's zones depend on.
    struct LaidOut
    {
        std::size_t document = 0;
        std::string page;
        std::string mode;
        bool dead = false;
        Render::CanvasTransform canvas;

        friend bool operator==(const LaidOut&, const LaidOut&) = default;
    };

    explicit CastleDocuments(Core::Log& log);
    // The layer's document and page on `canvas`.
    [[nodiscard]] static LaidOut LayoutOf(CastleSiege::CastleLayer layer, const CastleSiege::CastleViews& views,
                                          const Render::CanvasTransform& canvas);

    // Before the layers, which read it.
    std::unique_ptr<CastleModel> m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    Core::Log& m_log;
    // The one laid out last: the documents share the model, so another's update may change it.
    std::optional<LaidOut> m_laidOut;
};
} // namespace Client::GameGui
