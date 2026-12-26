#include "Core/Expected.h"
#include "Gui/CursorWindow.h"
#include "Gui/MapBannerWindow.h"
#include "Hud/MapBannerView.h"
#include "Kernel/WorldState.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"
#include "Ui/CursorView.h"

#include <memory>
#include <string>
#include <utility>

// The cursor's and the map banner's documents (over the world Task 7): opened at Enter, closed at Leave, with their
// ports for the HUD. Each is drawn where the HUD calls its port, over what the frame drew before it.
namespace Client::Scenes
{
Core::Expected<void, std::string> OpenTheCursor(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheCursor(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto cursor = GameGui::OpenTheCursorWindow(*frame.context.gui);
    if (!cursor.HasValue())
        return Core::Unexpected("el cursor no abre: " + cursor.Error());
    auto banner = GameGui::OpenTheMapBannerWindow(*frame.context.gui);
    if (!banner.HasValue())
        return Core::Unexpected("el cartel del mapa no abre: " + banner.Error());
    frame.cursor = std::move(cursor).Value();
    frame.mapBanner = std::move(banner).Value();
    Session::RuntimeStates& states = frame.context.world->States();
    states.cursorPorts.show = [&frame](const Ui::CursorView& view)
    {
        if (frame.canvas != nullptr)
            GameGui::DrawTheCursorWindow(*frame.cursor, view, *frame.canvas);
    };
    states.mapBannerPorts.show = [&frame](const Hud::MapBannerView& view)
    {
        if (frame.canvas != nullptr)
            GameGui::DrawTheMapBannerWindow(*frame.mapBanner, view, *frame.canvas);
    };
    return {};
}

void CloseTheCursor(GameFrame& frame)
{
    if (frame.context.world != nullptr)
    {
        frame.context.world->States().cursorPorts = {};
        frame.context.world->States().mapBannerPorts = {};
    }
    frame.cursor.reset();
    frame.mapBanner.reset();
}
} // namespace Client::Scenes
