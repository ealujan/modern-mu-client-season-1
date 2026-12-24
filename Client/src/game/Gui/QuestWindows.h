#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/QuestView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The quest window's season1 document (interface step 6): misiones.rml (the dialog, the list and the character window's
// quest button, on the Right canvas), bound to a model "quest" that holds a Quests::QuestView. The document takes no
// input: the game keeps every press, and reads the window's places back from its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view QuestModelName = "quest";
inline constexpr std::array<std::string_view, 1> QuestDocuments{"misiones"};

// What the quest's kinds are, which no field says (contracts.md).
inline constexpr std::string_view QuestContractNotes =
    "- `window` is 0 with no window (only the button shows), 1 with an NPC's dialog and 2 with the list.\n"
    "- `finish` is the finish button's look: `normal`, `faltan` (an item is missing) or `apretado`.\n"
    "- `finishLabelKind` colours the button's label: `completa` with every item asked, `ultimo-tiene` with one "
    "missing\n"
    "  and the last one there, `ultimo-falta` with the last one missing.\n"
    "- An answer's `kind` is `encima` under the mouse and `normal` otherwise; an asked item's, `tiene` or `falta`.\n"
    "- The tabs' kinds, `elegida` and `otra`, are not words of their own: `tab` is the chosen tab's index (0 to 2),\n"
    "  and the others are `otra`.\n"
    "- `zenKind` is the inventory's zen kind (`poco`, `cien-mil`, `millon` or `diez-millones`), and `zenFont` is the\n"
    "  font the original's DC held, one of a `mu-text`'s.\n"
    "- A row's `top` is the game's, in units from the screen's top, where its click is too.";

// A line of the dialog's text.
struct QuestLineItem
{
    std::string text;
    int top = 0;
};

// A line of the third tab; the skin places it by its index.
struct QuestTextItem
{
    std::string text;
};

struct QuestAnswerItem
{
    std::string text;
    int top = 0;
    std::string kind;
};

// An item the quest asks for; its row is its index.
struct QuestAskedItem
{
    std::string text;
    std::string kind;
};

// What the document shows: kinds are words.
struct QuestFields
{
    int window = 0;
    bool beside = false;
    bool closeHelpShown = false;
    std::string closeHelpText;
    std::string title;
    std::string questName;
    bool titleShown = false;
    bool questNameShown = false;
    std::vector<QuestLineItem> lines;
    bool linesBold = false;
    std::vector<QuestAnswerItem> answers;
    bool finishShown = false;
    std::string finish;
    std::string finishLabel;
    std::vector<QuestAskedItem> askedItems;
    std::string finishLabelKind;
    bool zenShown = false;
    std::string zenLabel;
    std::string zenAmount;
    std::string zenKind;
    std::string zenFont{"normal"};
    int tab = 0;
    std::array<std::string, 3> tabNames{};
    std::string state;
    std::vector<QuestTextItem> thirdTabLines;
    std::string thirdTabCount;
    bool buttonShown = false;
    bool buttonOpen = false;
    bool buttonHelpShown = false;
    std::string buttonHelpText;
};

// The records the document's lists read.
struct QuestRecords
{
    std::vector<Gui::GuiRecord> lines;
    std::vector<Gui::GuiRecord> answers;
    std::vector<Gui::GuiRecord> askedItems;
    std::vector<Gui::GuiRecord> thirdTabLines;
};

// The model "quest": each field of a Quests::QuestView under its name, a help as <name>Shown and <name>Text, kinds as
// words, tabNames as tabName<i> and the lists as records. Its zones are the window's places the game asks about
// (contracts.md).
class GAME_API QuestModel
{
public:
    QuestModel();
    // The model keeps pointers to its own variables.
    QuestModel(const QuestModel&) = delete;
    QuestModel& operator=(const QuestModel&) = delete;
    QuestModel(QuestModel&&) = delete;
    QuestModel& operator=(QuestModel&&) = delete;
    ~QuestModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Quests::QuestView& view);

private:
    Gui::GuiModel m_model{std::string(QuestModelName)};
    // What the document shows, and the records its lists read.
    QuestFields m_shown;
    QuestRecords m_records;
};

class GAME_API QuestWindows
{
public:
    // The skin's misiones.rml (season1's where it lacks one) bound to a model "quest". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<QuestWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~QuestWindows();
    QuestWindows(const QuestWindows&) = delete;
    QuestWindows& operator=(const QuestWindows&) = delete;
    QuestWindows(QuestWindows&&) = delete;
    QuestWindows& operator=(QuestWindows&&) = delete;

    // The view's fields (Changed for what differs), the document laid out on `canvas` and updated; the layout from its
    // zones (the original's box for one it lacks or hides), whole units by truncation. The window's corner is written
    // only for the state shown (alone or beside); the other keeps the last one shown in it. None without `misiones`.
    [[nodiscard]] std::optional<Kernel::QuestLayout> Show(const Quests::QuestView& view,
                                                          const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    QuestWindows();

    // Before the layers, which read it.
    QuestModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
    // The corners each state was last shown at.
    Kernel::QuestLayout m_corners;
};
} // namespace Client::GameGui
