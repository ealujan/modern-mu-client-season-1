#pragma once

#include "Gui/ListBarFields.h"
#include "Ui/DialogView.h"

#include <string>
#include <vector>

// The chaos box mode and the jewel mix as dialogo-mezcla.rml reads them: what the game draws, in its order, as pieces
// before the bundle list, the list and pieces after it.
namespace Client::GameGui
{
// A text, or a button with its text: `art` is empty for a text alone. `tint` is the button's glColor3f as a word
// (Ui::MixTintOf) and `textTint` the text's; `ink` is the word of the text's own color. `mode` is the blend of both.
// `textX` and `textY` are from (x, y). `zone` is where the mouse lights the button (at `zoneX`, the button's height)
// and `press`, when it is another box, where a press takes it, also from (x, y); `zoneIndex` is both's.
struct DialogMixPieceFields
{
    std::string art{};
    std::string state{};
    std::string tint{};
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string mode{};
    std::string zone{};
    std::string press{};
    int zoneIndex = -1;
    float zoneX = 0.0f;
    float zoneWidth = 0.0f;
    float pressX = 0.0f;
    float pressY = 0.0f;
    float pressWidth = 0.0f;
    std::string text{};
    float textX = 0.0f;
    float textY = 0.0f;
    bool centered = false;
    std::string font{};
    std::string ink{};
    std::string textTint{};
    std::string color{};
    std::string background{};

    friend bool operator==(const DialogMixPieceFields&, const DialogMixPieceFields&) = default;
};

// A row of the bundle list; the chosen one has a white veil under it (`veilX`, `veilY`, `veilWidth`).
struct DialogListRowFields
{
    std::string text;
    int x = 0;
    int y = 0;
    std::string color;
    std::string background;
    std::string mode;
    bool chosen = false;
    float veilX = 0.0f;
    float veilY = 0.0f;
    float veilWidth = 0.0f;

    friend bool operator==(const DialogListRowFields&, const DialogListRowFields&) = default;
};

struct DialogMixFields
{
    std::vector<DialogMixPieceFields> before;
    std::vector<ListBarFields> bar; // one with the list, else none
    std::vector<DialogListRowFields> listRows;
    std::vector<DialogMixPieceFields> after;
};

// Empty for another layer's view.
[[nodiscard]] DialogMixFields MixFieldsOf(const Ui::DialogView& view);
} // namespace Client::GameGui
