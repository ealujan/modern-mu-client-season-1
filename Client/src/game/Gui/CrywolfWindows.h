#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/Crywolf/CrywolfView.h"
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

// Crywolf's season1 documents (interface step 6, family 8): the state's (results, notice and defense) and the altar
// contract's, both on the Hud canvas and bound to a model "crywolf" that holds the views of
// Events/Crywolf/CrywolfView.h. The documents take no input: the game keeps every press, and reads the places it lights
// and clicks from their zones (Zone).
namespace Client::GameGui
{
class CrywolfModel;

inline constexpr std::string_view CrywolfModelName = "crywolf";
inline constexpr std::array<std::string_view, 2> CrywolfDocumentNames{"crywolf", "crywolf-contrato"};

// What Crywolf's kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view CrywolfContractNotes =
    "- The art fields (`bannerArt`, `rankArt`, `digitArts`, `altar0` to `altar4`) are paths, empty for nothing.\n"
    "- For a document that writes with its own letters: `rankLetter` and `experience` are what `rankArt` and "
    "`digitArts`\n"
    "  draw, and `monsters` the number inside `count`.\n"
    "- `result` is `ganado` or `perdido`; `resultButton`, `firstButton` and `secondButton` are `normal`, `encima` or\n"
    "  `apretado`. `question` is the contract's: the No (`firstButton`) and the Yes (`secondButton`), or the OK alone\n"
    "  (`firstButton`).\n"
    "- `contractText` is the number in `Text.bmd` of the contract's first line, for a skin's own words where the "
    "game's\n"
    "  are empty: 2006 asks, 1952 is its No, 1953 signed, 1956 not with a mount, 2002 an altar that has its contract,\n"
    "  2003 one with no contracts left, and 2004 and 2008 failed, under level 350 and from it. season1 does not read "
    "it.\n"
    "- `contractTint` and `contractBlend` are the color and the blend (`alpha`, `opaque` or `additive`) that the\n"
    "  piece before the contract left and it draws with, and `contractFont` the font in the DC.\n"
    "- Zones: the state's `aceptar` (the results' button); the contract's `no`, `si` and `aceptar`. The game tests\n"
    "  them without their edges, and a box a document lacks stays the original's.";

class GAME_API CrywolfWindows
{
public:
    // The skin's documents (season1's where it lacks them all) bound to a model "crywolf". `host` and `log` outlive
    // them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<CrywolfWindows>, std::string> Open(Gui::GuiHost& host,
                                                                                           Core::Log& log);
    // Closes them.
    ~CrywolfWindows();
    CrywolfWindows(const CrywolfWindows&) = delete;
    CrywolfWindows& operator=(const CrywolfWindows&) = delete;
    CrywolfWindows(CrywolfWindows&&) = delete;
    CrywolfWindows& operator=(CrywolfWindows&&) = delete;

    // The layer's view, its document laid out on `canvas` and updated. False without the layer's view.
    [[nodiscard]] bool Show(Events::Crywolf::CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views,
                            const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Events::Crywolf::CrywolfLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the layer's document as last laid out, in whole units by truncation.
    [[nodiscard]] std::optional<Ui::Rect> Zone(Events::Crywolf::CrywolfLayer layer, std::string_view zone,
                                               int index) const;

private:
    explicit CrywolfWindows(Core::Log& log);

    // Before the layers, which read it.
    std::unique_ptr<CrywolfModel> m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    Core::Log& m_log;
};
} // namespace Client::GameGui
