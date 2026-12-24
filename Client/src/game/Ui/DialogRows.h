#pragma once

#include "GameApi.h"
#include "Render/Text/FontSet.h"
#include "Ui/DialogView.h"

#include <string_view>
#include <vector>

namespace Client::Ui
{
struct GameHudContext;

// A view's word for a font ("normal", "bold" or "bigbold"), and the font of the word.
[[nodiscard]] GAME_API std::string_view FontNameOf(Render::Text::FontKind font);
[[nodiscard]] GAME_API Render::Text::FontKind FontKindOf(std::string_view name);

// Where a text of 0x62db60 goes.
struct DialogRowPlace
{
    int x = 0; // its left, or its centre with `centered`
    int y = 0;
    bool centered = true;
    std::string_view kind = "normal";
};

// A text of the boxes and the questions as a row of the view, in the DC's font and the colors of 0x6c8e5c and 0x6c8e64:
// the game measures it (empty or not) and its size in 640 × 480 stays in 0x77f31b8 and 0x77f31bc.
GAME_API void AddDialogRow(GameHudContext& context, std::vector<DialogRowView>& rows, const DialogRowPlace& place,
                           std::string_view bytes);
} // namespace Client::Ui
