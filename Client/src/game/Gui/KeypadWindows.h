#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Warehouse/KeypadView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The warehouse keypad's season1 document (interface step 6, shop family): teclado.rml (stage 30), bound to one model
// "keypad" that holds a Warehouse::KeypadView. It takes no input: the game keeps every press, and reads the places it
// clicks back from its zones (Show). The typed number is never handed over: its asterisks
// are, and the key under the mouse with its digit, as it is seen.
namespace Client::GameGui
{
inline constexpr std::string_view KeypadModelName = "keypad";
inline constexpr std::array<std::string_view, 1> KeypadDocuments{"teclado"};
// The contract's word on the keypad's zones and kinds, printed into contracts.md with its section.
inline constexpr std::string_view KeypadContractNotes =
    "- `key` (index 0 to 10, the last one erases), `ok` and `cancel` are where the game clicks, on the screen's "
    "units.\n"
    "  A document without a zone keeps the original's box.\n"
    "- `keys` has an item for each key: its `digit` (empty for the erase key) and `look` (`normal`, `encima` or\n"
    "  `apretada`).\n"
    "- `barLeft` and `barWidth` are the typed bar's exact place. `stars` is one asterisk for each typed digit, at\n"
    "  `starsLeft`: the typed number is never handed over; the key under the mouse is, with its digit, as it is seen.";

struct KeyFields
{
    std::string digit;
    std::string look;

    friend bool operator==(const KeyFields&, const KeyFields&) = default;
};

// What the document shows: a Warehouse::KeypadView with its kinds as words.
struct KeypadFields
{
    std::string title;
    std::string prompt;
    float barLeft = 0.0f;
    float barWidth = 0.0f;
    int starsLeft = 0;
    std::string stars;
    std::vector<KeyFields> keys;
    bool okHovered = false;
    bool cancelHovered = false;
};

// The model "keypad": each field of a Warehouse::KeypadView under its name; the keys are records (key.digit,
// key.look). Its zones are key, ok and cancel.
class GAME_API KeypadModel
{
public:
    KeypadModel();
    // The model keeps pointers to its own variables.
    KeypadModel(const KeypadModel&) = delete;
    KeypadModel& operator=(const KeypadModel&) = delete;
    KeypadModel(KeypadModel&&) = delete;
    KeypadModel& operator=(KeypadModel&&) = delete;
    ~KeypadModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Warehouse::KeypadView& view);

private:
    Gui::GuiModel m_model{std::string(KeypadModelName)};
    // What the document shows.
    KeypadFields m_shown;
    std::vector<Gui::GuiRecord> m_keys;
};

class GAME_API KeypadWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "keypad". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<KeypadWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~KeypadWindows();
    KeypadWindows(const KeypadWindows&) = delete;
    KeypadWindows& operator=(const KeypadWindows&) = delete;
    KeypadWindows(KeypadWindows&&) = delete;
    KeypadWindows& operator=(KeypadWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give; the original's box for a zone the document
    // lacks or hides.
    [[nodiscard]] Kernel::KeypadLayout Show(const Warehouse::KeypadView& view, const Render::CanvasTransform& canvas);
    // The keypad, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    KeypadWindows();

    // Before the layers, which read it.
    KeypadModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
