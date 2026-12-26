#pragma once

#include "Combat/DamageView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Render/GuiDrawList.h"

#include <glm/ext/vector_int4.hpp>

#include <memory>
#include <span>
#include <string>
#include <string_view>

// The damage numbers' skin document (over the world Task 9): season1's danio.rml on the model "damage", in the screen's
// pixels. The game opens one and draws it inside the world pass, after the last model and before the scene ends, so it
// is drawn at the render scale. It takes no input.
namespace Client::GameGui
{
struct DamageFields
{
    // The list as <mu-glyphs> reads it (engine's MuGlyphs.h): one element draws them all, since an element each costs
    // too much with a full pool.
    std::string glyphs;
};

template <> struct FrontEndFields<Combat::DamageView>
{
    using Fields = DamageFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const Combat::DamageView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("glyphs", shown.glyphs, view.glyphs);
    }
};

using DamageWindow = FrontEndWindow<Combat::DamageView>;

inline constexpr std::string_view DamageContractNotes =
    "- `glyphs` is the list a `<mu-glyphs>` draws: the digits and the words of a miss, in the order they are drawn (a "
    "later one is over an earlier one), ten numbers each, separated by spaces.\n"
    "- The ten are left, top, width and height in screen pixels; the digit, 0 to 9; 1 for the word of a miss instead "
    "(and 0 as its digit), else 0; and the color's red, green, blue and alpha, 0 to 1, with the fog on it.\n"
    "- Where each digit and the word of a miss are in the art is the document's (`rect` and `miss-rect`).\n"
    "- The game cuts what goes past the world's viewport.";

// The numbers' document (the skin's, or season1's); `host` outlives the window.
[[nodiscard]] GAME_API Core::Expected<std::unique_ptr<DamageWindow>, std::string>
OpenTheDamageWindow(Gui::GuiHost& host);

// The window shown with `view` and drawn into `list`, cut to the world's viewport (GL's x, y from the bottom, width and
// height) on a screen of `screen`.
GAME_API void DrawTheDamageWindow(DamageWindow& window, const Combat::DamageView& view, const glm::ivec4& viewport,
                                  Core::PixelSize screen, Render::GuiDrawList& list);
} // namespace Client::GameGui
