#pragma once

#include "Render/Text/FontSet.h"
#include "Ui/BoxedText.h"
#include "Ui/EditView.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The event NPC windows and the chips' window as plain data (interface step 6, family 8): what their turn of stage 18
// reads of the game, with its writes, for a port to show. Texts in UTF-8, as the game composes them; a look is a kind.
namespace Client::Events
{
enum class EventWindowLayer : std::uint8_t
{
    DevilSquare,
    BloodCastle,
    Chips,
};

struct EventRowView
{
    Ui::BoxedText text;
    // "normal", "encima" or "cerrada".
    std::string kind;
};

struct EventNpcView
{
    std::string title;
    // 6 squares or 7 bridges.
    std::vector<EventRowView> rows;
    // 670 to 675, or 832 in lines of 26 bytes.
    std::vector<std::string> story;
};

struct EventChipView
{
    // The inventory's corner, as the draw writes it.
    std::int32_t x = 0;
    std::int32_t y = 0;
    // "rena", "piedra", "serie", "muto" or "fondo" (5).
    std::string type;
    // Empty, and not `titled`, when the NPC table lacks 236.
    std::string title;
    bool titled = false;
    // The font the DC holds when the window draws: the title's, window 4's button's and the serial entry's texts'.
    Render::Text::FontKind titleFont = Render::Text::FontKind::Normal;
    // "normal", "sin-fichas" or "apretado".
    std::string button;
    std::string buttonText;
    // The type's four, and with 1 and 2 the counts' two labels after them.
    std::vector<std::string> texts;
    // "x%d".
    std::array<std::string, 2> counts;
    // 893, 916, 917 and 894.
    std::array<std::string, 4> serialTexts;
    // The EDIT, with type "serie".
    std::optional<Ui::EditView> field;
    // "normal", "encima" or "apretado".
    std::string confirm;
    std::string confirmText;
    // 9D's text, empty without one.
    std::string result;
    // "claro" or "apagado", by the sine's sign.
    std::string resultKind;
    Ui::HelpView closeHelp;
};

struct EventWindowViews
{
    const EventNpcView* npc = nullptr;
    const EventChipView* chips = nullptr;
};

// What the HUD asks of the event windows' documents.
struct EventWindowPorts
{
    // True once a document shows the layer; false for a layer with no document, which the game then draws itself.
    std::function<bool(EventWindowLayer layer, const EventWindowViews& views)> show;
};

// Hands the views of `layer` to the ports. False without them or without a document for the layer.
[[nodiscard]] inline bool ShowTheViews(const EventWindowPorts* ports, EventWindowLayer layer,
                                       const EventWindowViews& views)
{
    return ports != nullptr && ports->show && ports->show(layer, views);
}
} // namespace Client::Events
