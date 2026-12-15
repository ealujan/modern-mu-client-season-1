#pragma once

#include "Core/PixelSize.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/InventoryView.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <optional>

// The views the HUD fills at stages 18 and 28 for each state of InventoryScenes.h (inventory Task 4): what the
// documents are shown, and what the recorded quads (data/inventory/quads.txt) were drawn from.
namespace Client::Tests
{
// What a stage showed the documents and what it left in the batch for the next ported piece.
struct InventoryStage
{
    Hud::InventoryView view;
    BatchHandOff leaves;
};

// The view `layer` shows for `state` on `screen`, as the HUD fills it (the corner and the layout the game holds by
// default), and the batch as the stage leaves it. `shown` is what the documents do at that point, if anything. The
// numbers' corner is the window's, or the event chips' for a state that has them.
inline InventoryStage
InventoryStageOf(const Tables::GameData& data, const InventoryState& state, Core::PixelSize screen,
                 Hud::InventoryLayer layer,
                 const std::function<void(const Hud::InventoryView&, Render::SpriteBatch&)>& shown = {})
{
    InventoryScene scene(data);
    scene.sprites.Begin(screen);
    state.setUp(scene);
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = InventoryContextOf(scene);
    std::optional<Hud::InventoryView> seen;
    const Hud::InventoryPorts ports{
        .place = {},
        .show = [&seen, &scene, &shown, layer](Hud::InventoryLayer at, const Hud::InventoryView& view)
        {
            if (at != layer)
                return;
            seen = view;
            if (shown)
                shown(view, scene.sprites);
        }};
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    if (layer == Hud::InventoryLayer::Window)
    {
        const auto drawn = Hud::DrawTheInventory(context, panels, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }
    else
    {
        constexpr std::int32_t ChipsLeft = 0x1c2;
        constexpr std::int32_t BesideLeft = 0x104;
        const bool beside = scene.world.Panels().character != 0 || scene.world.Panels().party != 0;
        scene.world.Hud().inventoryX = beside && !state.chips ? BesideLeft : ChipsLeft;
        scene.world.Hud().inventoryY = 0;
        const auto drawn = Hud::DrawTheGridNumbers(context, panels, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }
    EXPECT_TRUE(seen.has_value()) << state.name;
    return InventoryStage{.view = seen.value_or(Hud::InventoryView{}), .leaves = HandOffOf(scene.sprites)};
}

// The view `layer` shows for `state` on `screen`.
inline Hud::InventoryView InventoryViewOf(const Tables::GameData& data, const InventoryState& state,
                                          Core::PixelSize screen, Hud::InventoryLayer layer)
{
    return InventoryStageOf(data, state, screen, layer).view;
}
} // namespace Client::Tests
