#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Hud/MapBannerView.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::Render::Frame
{
struct SceneCanvas;
}

// The map banner's skin document (over the world Task 7): season1's cartel-del-mapa.rml on the model "mapBanner", on
// the Hud canvas in area pixels. It takes no input.
namespace Client::GameGui
{
struct MapBannerFields
{
    bool shown = false;
    std::string image;
    std::string name;
    float opacity = 0.0f;
    float left = 0.0f;
    float top = 0.0f;
};

template <> struct FrontEndFields<Hud::MapBannerView>
{
    using Fields = MapBannerFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const Hud::MapBannerView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("shown", shown.shown, view.shown);
        visit("image", shown.image, view.image);
        visit("name", shown.name, view.name);
        visit("opacity", shown.opacity, view.opacity);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
    }
};

// The contract's word on the banner's fields, printed into contracts.md with its section.
inline constexpr std::string_view MapBannerContractNotes =
    "- `image` is the picture that has the map's name painted, 166 x 90 pixels at (`left`, `top`); `name` is the same\n"
    "  name as text, for a document that writes it with its own letters. A document draws one of the two.";

using MapBannerWindow = FrontEndWindow<Hud::MapBannerView>;

// The banner's document (the skin's, or season1's); `host` outlives the window.
[[nodiscard]] GAME_API Core::Expected<std::unique_ptr<MapBannerWindow>, std::string>
OpenTheMapBannerWindow(Gui::GuiHost& host);

// While the banner is on, the window shown with `view` and drawn over what the frame drew so far; off, nothing.
GAME_API void DrawTheMapBannerWindow(MapBannerWindow& window, const Hud::MapBannerView& view,
                                     Render::Frame::SceneCanvas& canvas);
} // namespace Client::GameGui
