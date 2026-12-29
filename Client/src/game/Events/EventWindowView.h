#pragma once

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
    // Whether the hero's level is one of its levels. The original draws Devil Square's rows all alike.
    bool open = false;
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
    // Empty when the NPC table lacks 236.
    std::string title;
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

// What the HUD asks of the event windows' documents. Without them, the windows are not drawn.
struct EventWindowPorts
{
    // The layer's document shown and drawn with its view.
    std::function<void(EventWindowLayer layer, const EventWindowViews& views)> show;
};

// Hands the views of `layer` to the ports. False without them.
[[nodiscard]] inline bool ShowTheViews(const EventWindowPorts* ports, EventWindowLayer layer,
                                       const EventWindowViews& views)
{
    if (ports == nullptr || !ports->show)
        return false;
    ports->show(layer, views);
    return true;
}
} // namespace Client::Events
