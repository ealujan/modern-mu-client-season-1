#pragma once

#include "GameApi.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Ui/BoxedText.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/OldControlViews.h"
#include "Ui/Widget.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The castle's registration, Senior and hunting ground windows as plain data (interface step 6, family 8): what their
// turn of stage 18 reads of the game, with its writes, for a port to show. Texts in UTF-8, as the game composes them; a
// look is a kind.
namespace Client::CastleSiege
{
enum class CastleLayer : std::uint8_t
{
    Registration,
    Senior,
    Hunt,
};

// The zone's index in `boton`.
enum class CastleButtonId : std::uint8_t
{
    Register,
    NpcAct,
    UpgradeLife,
    UpgradeDefense,
    UpgradeRecovery,
    ApplyTaxes,
    TakeMoney,
    Craft,
    HuntCommit,
    HuntPlus,
    HuntMinus,
    HuntEnter,
};

struct CastleButtonView
{
    CastleButtonId id{};
    bool shown = false;
    Ui::OldButtonView look{};
    // The font the DC holds when the button draws its label.
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
};

struct CastleTextView
{
    Ui::BoxedText text;
    // "titulo" (white, bold), "normal", "nota", "rosa" and "negro" (bold), "alcanza" or "no-alcanza" (the visitor's
    // zen).
    std::string kind;
    // The text's place in its page, and where the game puts it.
    std::string slot;
    std::int32_t left = 0;
    std::int32_t top = 0;
};

struct CastleTabView
{
    Ui::BoxedText label;
    // "elegida", "normal" or "prohibida".
    std::string kind;
};

// A text that ends at its anchor (Text::EndingAt), from where it starts.
struct CastleColumnView
{
    std::string text;
    std::int32_t left = 0;
};

struct CastleGuildRowView
{
    std::int32_t top = 0;
    // "elegida" (alpha 0.5), "inscripta" (alpha 0.2) or empty.
    std::string kind;
    // The DC's: a registered row lit keeps the last one's.
    Render::PackedColor color{};
    std::string name;
    // Two for the registered guilds, three for the siege's.
    std::vector<CastleColumnView> columns;
};

struct CastleRegistrationView
{
    Ui::BoxedText title;
    Ui::BoxedText master;
    Ui::BoxedText guild;
    std::array<CastleTabView, 3> tabs;
    // "estado", "inscripcion", "marcas", "aviso" or "lista".
    std::string page;
    // The page's texts; the list's headers are those of slot "cabecera".
    std::vector<CastleTextView> lines;
    CastleButtonView button;
    // The registered or the siege guilds.
    std::optional<Ui::OldListFrame> list;
    bool registeredList = false;
    // The ones shown, in their order.
    std::vector<CastleGuildRowView> rows;
    Ui::HelpView closeHelp;
};

struct CastleHuntView
{
    // "administrador", "visitante", "cerrada" or "simple".
    std::string mode;
    Ui::BoxedText title;
    std::vector<CastleTextView> lines;
    // The checkbox.
    bool allowed = false;
    // The price in force, the one being edited (ending at 540) and the unit (ending at 550).
    std::string fee;
    std::string edited;
    std::string unit;
    std::int32_t editedLeft = 0;
    std::int32_t unitLeft = 0;
    std::array<CastleButtonView, 4> buttons;
    Ui::HelpView closeHelp;
};

struct CastleNpcView // a gate or a statue on the plan
{
    bool shown = false, alive = false, chosen = false, statue = false;
    float full = 0, life = 0, defense = 0, recovery = 0; // the bars' exact widths
};

struct CastleSeniorView
{
    std::int32_t x = 0; // 450, or 257 with the craft tab
    Ui::BoxedText title;
    // A "prohibida" tab may be the chosen one: `page` says which page is open.
    std::array<CastleTabView, 4> tabs;
    bool fourthTabTall = false;      // the fourth tab's height follows the third's choice (0x6698d0)
    std::string page;                // "puertas", "estatuas", "impuestos", "mezcla", "sin-permiso" or none
    std::vector<CastleNpcView> npcs; // 6 gates or 4 statues
    std::vector<CastleTextView> lines;
    // The taxes': chaos up and down, the store's up and down; "normal" or "apretada".
    std::array<std::string, 4> arrows{"normal", "normal", "normal", "normal"};
    // By `id`: NpcAct to Craft.
    std::array<CastleButtonView, 7> buttons{{{.id = CastleButtonId::NpcAct},
                                             {.id = CastleButtonId::UpgradeLife},
                                             {.id = CastleButtonId::UpgradeDefense},
                                             {.id = CastleButtonId::UpgradeRecovery},
                                             {.id = CastleButtonId::ApplyTaxes},
                                             {.id = CastleButtonId::TakeMoney},
                                             {.id = CastleButtonId::Craft}}};
    // The craft's 8 x 4 grid: the art ("libre" or "ocupada") and its tint (CellWord).
    std::vector<std::string> cells;
    Ui::HelpView closeHelp;
};

// A cell of the craft's grid as a word: "libre" (empty, untinted), "ocupada" (an item, gray) and "encima" (an item
// under the mouse, blue); any other art and tint, the art and the tint: "libre-encima", "ocupada-rechazada"...
[[nodiscard]] GAME_API std::string CellWord(bool filled, Ui::ItemMark mark);

struct CastleViews
{
    const CastleRegistrationView* registration = nullptr;
    const CastleSeniorView* senior = nullptr;
    const CastleHuntView* hunt = nullptr;
};

// What the HUD asks of the castle windows' documents. Senior's window has none yet: for one it does not show, the
// ported drawing draws Senior's view, and the other two windows are not drawn.
struct CastlePorts
{
    // The layer's document laid out with its view: its zones answer for this frame.
    std::function<void(CastleLayer layer, const CastleViews& views)> place;
    std::function<std::optional<Ui::Rect>(CastleLayer layer, std::string_view zone, int index)> zone;
    // Whether a document shows the layer.
    std::function<bool(CastleLayer layer, const CastleViews& views)> show;
};
} // namespace Client::CastleSiege
