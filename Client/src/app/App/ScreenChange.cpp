#include "App/ScreenChange.h"

#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/WindowPlan.h"

namespace Client::App
{
Core::Result<Platform::WindowPlan> ChangeTheScreen(IScreen& screen, Platform::Resolution resolution,
                                                   Platform::DisplayMode mode)
{
    const DisplayOffer offer = screen.ReadDisplay();
    auto plan = Platform::WindowPlanFor(mode, resolution, offer.desktop, offer.monitorModes);
    if (!plan.HasValue())
    {
        return plan;
    }
    if (auto changed = screen.ChangeScreen(plan.Value()); !changed.HasValue())
    {
        return Core::Unexpected(changed.Error());
    }
    return plan;
}
} // namespace Client::App
