#pragma once

#include "CastleSiege/SiegeView.h"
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

// The castle battle's season1 documents (interface step 6, family 8): the siege weapon's and the gate's windows and the
// minimap's panel on the Right canvas, the battle skill's bar, its help and the clock on the Hud canvas and the switch
// holders on the Left one, all bound to a model "asedio" that holds the views of CastleSiege/SiegeView.h. The documents
// take no input: the game keeps every press, and reads the places it lights and clicks from their zones (Zone).
namespace Client::GameGui
{
class SiegeModel;

inline constexpr std::string_view SiegeModelName = "asedio";
inline constexpr std::array<std::string_view, 3> SiegeRightDocuments{"asedio-arma", "asedio-puerta", "asedio-minimapa"};
inline constexpr std::array<std::string_view, 3> SiegeHudDocuments{"asedio-habilidad", "asedio-habilidad-ayuda",
                                                                   "asedio-reloj"};
inline constexpr std::array<std::string_view, 1> SiegeLeftDocuments{"asedio-interruptores"};

// What the battle's kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view SiegeContractNotes =
    "- `mode` is the weapon's (1: three small choices and a big one; 2: two and a big one; other: none, and no\n"
    "  title). A choice's `kind` is `normal`, `encima` or `elegida`; the big one is the last. `actionOn` says the\n"
    "  weapon's action can be pressed.\n"
    "- `font`, `textColor` and `background` are what the weapon's notes, labels and an action that is off are written\n"
    "  with: the title's, or what an earlier piece left when the mode has no title.\n"
    "- `blend` is the blend that the weapon's window finds (`alpha`, `opaque` or `additive`): what it draws before\n"
    "  its first choice, and all of it in a mode without choices, goes out with it.\n"
    "- `opened` is the gate's door and `lit` says the mouse is on its action.\n"
    "- `enough` says the hero has the skill's points; `up` and `down` are `normal` or `apretada`, or empty for no\n"
    "  arrows. `iconUv` is the skill's art in its atlas, as `uv` of `mu-img` takes it, and `iconCell` its cell in an\n"
    "  atlas of 8 columns that starts at the skill 57, for a skin with its own.\n"
    "- The clock's `clockX` and `clockY` are where the server's clock stands, and `dot` its blinking colon.\n"
    "- Zones: the weapon's `ventana`, `arma` (0 to 3, each choice's box, the big one last), `accion`, `accion-clic`\n"
    "  (what the game clicks) and `cerrar`; the gate's `ventana`, `accion`, `accion-clic` (what lights it and the\n"
    "  game clicks) and `cerrar`; the skill's `barra` (where the wheel and the arrows count), `icono` (its tooltip\n"
    "  goes 30 to its right and 65 under its top), `subir`, `bajar` and `ayuda` (where the mouse shows the help). A\n"
    "  box a document lacks stays the original's.\n"
    "- The minimap: `x` and `y` are its corner and `mapUv` the map's crop. `dotPoints` (the actors and the hero) and\n"
    "  `memberPoints` are `mu-dots`' points, a dot's colour the number of its kind: `neutral`, `amigo`, `enemigo`,\n"
    "  `npc`, `heroe`, `miembro`, `miembro-1`, `miembro-2` and `miembro-sin-color` (white at the panel's alpha).\n"
    "  The hero's is also at `heroLeft` and `heroTop`, and looks `heroTurn` degrees counterclockwise from the\n"
    "  map's top, as `mu-img`'s `rotated` turns.\n"
    "  `panelTint` is white at that alpha and `rowTint` a row's that is not chosen. A mark (and\n"
    "  the one in the hand, `hands`) has its `art`, empty past the order 7, its `uv`, its `tint` and the size of its\n"
    "  number's `digits`; a row says whether it is `chosen`, with its highlight's size and `uv`.\n"
    "- Zones of the minimap: `panel` (over it the mouse is on the interface), `mapa` (moved, not resized: its side\n"
    "  is the map's scale), `zoom`, `opacidad` (the figure), `opacidad-clic`, `fila` (0 to 6) and `orden` (0 to 2).";

class GAME_API SiegeDocuments
{
public:
    // The skin's documents (season1's where it lacks them all) bound to a model "asedio". `host` and `log` outlive
    // them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<SiegeDocuments>, std::string> Open(Gui::GuiHost& host,
                                                                                           Core::Log& log);
    // Closes them.
    ~SiegeDocuments();
    SiegeDocuments(const SiegeDocuments&) = delete;
    SiegeDocuments& operator=(const SiegeDocuments&) = delete;
    SiegeDocuments(SiegeDocuments&&) = delete;
    SiegeDocuments& operator=(SiegeDocuments&&) = delete;

    // The layer's view, its document laid out on `canvas` and updated. False for a layer without a document.
    [[nodiscard]] bool Show(CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views,
                            const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(CastleSiege::SiegeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the layer's document as last laid out, in whole units by truncation.
    [[nodiscard]] std::optional<Ui::Rect> Zone(CastleSiege::SiegeLayer layer, std::string_view zone, int index) const;

private:
    explicit SiegeDocuments(Core::Log& log);
    void WarnOfAResizedMap();

    // Before the layers, which read it.
    std::unique_ptr<SiegeModel> m_model;
    std::unique_ptr<DocumentLayers> m_right;
    std::unique_ptr<DocumentLayers> m_hud;
    std::unique_ptr<DocumentLayers> m_left;
    Core::Log& m_log;
    bool m_resizedMapLogged = false;
};
} // namespace Client::GameGui
