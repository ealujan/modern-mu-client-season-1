#pragma once

#include "Combat/DamageView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/GuiDrawList.h"

#include <glm/ext/vector_int4.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The damage numbers' skin document (over the world Task 9): season1's danio.rml on the model "damage", in the screen's
// pixels. The game opens one and draws it inside the world pass, after the last model and before the scene ends, so it
// is drawn at the render scale. It takes no input.
namespace Client::GameGui
{
// A digit or the word of a miss as `glyph.<name>` in data-for.
struct DamageGlyphItem
{
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::int32_t digit = 0;
    bool miss = false;
    std::string tint;
};

struct DamageFields
{
    std::vector<DamageGlyphItem> glyphs;
};

template <> struct FrontEndFields<Combat::DamageView>
{
    using Fields = DamageFields;
    struct Lists
    {
        std::vector<Gui::GuiRecord> glyphs;
    };

    [[nodiscard]] static GAME_API Fields Of(const Combat::DamageView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    struct EachGlyph
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("left", shown.left, view.left);
            visit("top", shown.top, view.top);
            visit("width", shown.width, view.width);
            visit("height", shown.height, view.height);
            visit("digit", shown.digit, view.digit);
            visit("miss", shown.miss, view.miss);
            visit("tint", shown.tint, view.tint);
        }
    };

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& lists, Visit& visit)
    {
        const FieldList<DamageGlyphItem, EachGlyph> glyphs{.shown = shown.glyphs, .records = lists.glyphs, .each = {}};
        visit("glyphs", glyphs, view.glyphs);
    }
};

using DamageWindow = FrontEndWindow<Combat::DamageView>;

inline constexpr std::string_view DamageContractNotes =
    "- `glyphs` are the digits and the words of a miss, in the order they are drawn: a later one is over an earlier "
    "one.\n"
    "- `left`, `top`, `width` and `height` are screen pixels; `digit` is 0 to 9, and `miss` says the glyph is the word "
    "of a miss instead.\n"
    "- `tint` is the color's red, green, blue and alpha, 0 to 1, with the fog on it.\n"
    "- The game cuts what goes past the world's viewport.";

// The numbers' document (the skin's, or season1's); `host` outlives the window.
[[nodiscard]] GAME_API Core::Expected<std::unique_ptr<DamageWindow>, std::string>
OpenTheDamageWindow(Gui::GuiHost& host);

// The window shown with `view` and drawn into `list`, cut to the world's viewport (GL's x, y from the bottom, width and
// height) on a screen of `screen`.
GAME_API void DrawTheDamageWindow(DamageWindow& window, const Combat::DamageView& view, const glm::ivec4& viewport,
                                  Core::PixelSize screen, Render::GuiDrawList& list);
} // namespace Client::GameGui
