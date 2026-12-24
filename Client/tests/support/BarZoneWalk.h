#pragma once

#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Ui/GameCursor.h"
#include "Ui/Widget.h"
#include "support/OriginalBarZones.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <vector>

// The bar's zones walked pixel by pixel: at each pixel of the bar's band, each zone of the documents holds the mouse
// exactly when the table's rectangle holds the reference point the game makes of that pixel.
namespace Client::Tests
{
// The band: from the raven's orders, the highest of the bar's zones, down.
inline constexpr int ZoneBandTop = 320;
// The pixels within that many of a zone's edge are all walked; elsewhere one in ZoneSparse.
inline constexpr float ZoneEdgeReach = 3.0f;
inline constexpr int ZoneSparse = 7;

// The game's mouse on the Hud canvas for a pixel: GameUiContext's mouseX and mouseY (Ui::OnCanvas).
inline Ui::Point ReferenceOf(Core::PixelSize screen, int x, int y)
{
    Input::InputState input;
    input.Apply(Input::InputEvent{
        .kind = Input::InputEvent::Kind::Motion, .x = static_cast<float>(x), .y = static_cast<float>(y)});
    return Ui::MouseInReferenceUnits(input, Render::ScreenLayout::For(screen), Render::Canvas::Hud);
}

// Whether the pixel is within ZoneEdgeReach of one of the zones' edges on `hud`.
inline bool NearAnEdge(const Render::CanvasTransform& hud, const std::vector<OriginalBarZone>& zones, int x, int y)
{
    const auto px = static_cast<float>(x);
    const auto py = static_cast<float>(y);
    return std::ranges::any_of(
        zones,
        [&hud, px, py](const OriginalBarZone& zone)
        {
            const float left = hud.X(static_cast<float>(zone.left));
            const float right = hud.X(static_cast<float>(zone.right));
            const float top = hud.Y(static_cast<float>(zone.top));
            const float bottom = hud.Y(static_cast<float>(zone.bottom));
            const bool across = px >= left - ZoneEdgeReach && px <= right + ZoneEdgeReach;
            const bool down = py >= top - ZoneEdgeReach && py <= bottom + ZoneEdgeReach;
            return across && down &&
                   (std::fabs(px - left) <= ZoneEdgeReach || std::fabs(px - right) <= ZoneEdgeReach ||
                    std::fabs(py - top) <= ZoneEdgeReach || std::fabs(py - bottom) <= ZoneEdgeReach);
        });
}

// Every pixel within ZoneEdgeReach of a zone's edge on `screen`'s Hud canvas, and one in ZoneSparse elsewhere.
inline std::function<bool(int x, int y)> EdgesAndSomeOf(Core::PixelSize screen,
                                                        const std::vector<OriginalBarZone>& zones)
{
    return [screen, &zones, hud = HudOf(screen)](int x, int y)
    { return (y * screen.width + x) % ZoneSparse == 0 || NearAnEdge(hud, zones, x, y); };
}

// At each pixel of the band `walk` takes, every zone of the table against the documents' zones of the same name.
inline void ExpectTheZones(SkinDocuments& documents, const GameGui::BarWindows& windows,
                           const std::vector<OriginalBarZone>& zones, Core::PixelSize screen,
                           const std::function<bool(int x, int y)>& walk)
{
    std::vector<std::string> wrong;
    std::size_t walked = 0;
    for (int y = 0; y < screen.height; ++y)
    {
        if (ReferenceOf(screen, 0, y).y < ZoneBandTop)
            continue;
        for (int x = 0; x < screen.width; ++x)
        {
            if (!walk(x, y))
                continue;
            ++walked;
            const Ui::Point reference = ReferenceOf(screen, x, y);
            static_cast<void>(documents.host->MouseMove({static_cast<float>(x), static_cast<float>(y)}));
            for (const OriginalBarZone& zone : zones)
            {
                const bool inTable = InOriginalBarZone(zones, zone.name, zone.index, reference);
                if (windows.InZone(zone.name, zone.index) != inTable && wrong.size() < 20)
                    wrong.push_back(std::format("pixel ({}, {}), reference ({}, {}): {} {} should be {}", x, y,
                                                reference.x, reference.y, zone.name, zone.index, inTable));
            }
        }
    }
    EXPECT_GT(walked, 0u);
    std::string lines;
    for (const std::string& line : wrong)
        lines += line + "\n";
    EXPECT_TRUE(wrong.empty()) << std::format("{} × {}:\n{}", screen.width, screen.height, lines);
}
} // namespace Client::Tests
