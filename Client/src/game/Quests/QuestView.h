#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/Text/FontSet.h"
#include "Ui/HelpView.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The quest window and its button as plain data (interface step 6): what their turn reads of the game, with its writes,
// for the window's document to show. Texts in UTF-8, as the game composes them; a colour is a kind.
namespace Client::Quests
{
// normal, faltan and apretado.
enum class FinishKind : std::uint8_t
{
    Normal,
    Missing,
    Pressed,
};

// An answer of the dialog.
struct QuestRow
{
    std::string text;
    std::int32_t top = 0;
    // encima.
    bool hovered = false;
};

// "%s x %d": tiene or falta.
struct AskedItem
{
    std::string text;
    bool missing = false;
};

// The finish button's label's colour: the body's with every item asked, the answers' with one missing and the last one
// there, the missing item's with the last one missing.
enum class FinishLabelKind : std::uint8_t
{
    Complete,
    LastPresent,
    LastMissing,
};

struct QuestView
{
    // 0 none, 1 the dialog, 2 the list.
    std::uint8_t window = 0;
    // The corner the step chose: beside the character.
    bool beside = false;
    Ui::HelpView closeHelp;
    // The NPC (or none) and the quest; the list: "Quest" and the highest, or the tab's title.
    std::string title;
    std::string questName;
    bool titleShown = false;
    // Not for the special NPC.
    bool questNameShown = true;
    std::vector<std::string> lines;
    std::int32_t linesTop = 0;
    // The DC's font then.
    bool linesBold = false;
    // Tops as 0x41b680 steps them.
    std::vector<QuestRow> answers;
    bool finishShown = false;
    FinishKind finish{};
    std::string finishLabel;
    std::vector<AskedItem> askedItems;
    FinishLabelKind finishLabelKind{};
    bool zenShown = false;
    std::string zenLabel;
    std::string zenAmount;
    Ui::ZenKind zenKind{};
    // The zen's texts take whatever font the DC holds when the window draws.
    Render::Text::FontKind zenFont{};
    std::uint8_t tab = 0;
    std::array<std::string, 3> tabNames{};
    // 930 to 932, empty for none.
    std::string state;
    std::vector<std::string> thirdTabLines;
    std::string thirdTabCount;
    // With the character open.
    bool buttonShown = false;
    bool buttonOpen = false;
    Ui::HelpView buttonHelp;
};

// What the HUD asks of the quest's document.
struct QuestPorts
{
    // The document shown and drawn with `view`; the layout from its zones, none without them.
    std::function<std::optional<Kernel::QuestLayout>(const QuestView& view)> show;
};
} // namespace Client::Quests
