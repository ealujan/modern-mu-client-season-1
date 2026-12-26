#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Ui/CursorView.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::Render::Frame
{
struct SceneCanvas;
}

// The cursor's skin document (over the world Task 7): season1's cursor.rml on the model "cursor", on the Projected
// canvas in the 640 x 480 reference. The game, the login and the selection each open one. It takes no input, and it is
// the last thing each of them draws.
namespace Client::GameGui
{
// The word a document knows the kind by.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::CursorKind kind);

struct CursorFields
{
    std::string kind = "normal";
    float left = 0.0f;
    float top = 0.0f;
    float width = 24.0f;
    std::int32_t talkFrame = 0;
};

template <> struct FrontEndFields<Ui::CursorView>
{
    using Fields = CursorFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const Ui::CursorView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("kind", shown.kind, view.kind);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        visit("talkFrame", shown.talkFrame, view.talkFrame);
    }
};

using CursorWindow = FrontEndWindow<Ui::CursorView>;

inline constexpr std::string_view CursorContractNotes =
    "- `kind` is one of `normal`, `apretado`, `no-mover`, `recoger`, `hablar`, `apoyarse`, `sentarse`, `atacar`, "
    "`atacar-asedio`, `comandos`, `reparar`, `reparar-girado` or `reparar-derecho`.\n"
    "- `left` and `top` are the art's top left corner, or its centre with `reparar-girado` and `reparar-derecho`; "
    "`width` is the art's: 24 units, less on a screen wider than 4:3.\n"
    "- `talkFrame` is `hablar`'s frame, 0 to 5.";

// The cursor's document (the skin's, or season1's); `host` outlives the window.
[[nodiscard]] GAME_API Core::Expected<std::unique_ptr<CursorWindow>, std::string>
OpenTheCursorWindow(Gui::GuiHost& host);

// The window shown with `view` and drawn over what the frame drew so far.
GAME_API void DrawTheCursorWindow(CursorWindow& window, const Ui::CursorView& view, Render::Frame::SceneCanvas& canvas);
} // namespace Client::GameGui
