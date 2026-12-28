#include "support/KeypadScenes.h"

#include "Core/PixelSize.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WindowLayouts.h"
#include "Tables/GameData.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowState.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Warehouse/WarehouseKeypad.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <format>
#include <optional>

namespace Client::Tests
{
namespace
{
// 0x5e7aa0 as Npc::OpenTheKeypad does it, which libGame does not export: the exported shuffle, nothing typed, the mode.
void Open(ShopScene& scene, std::int32_t mode)
{
    Items::ShuffleTheKeypad(scene.random, scene.world.WarehouseLock().keypad);
    scene.world.WarehouseLock().typedNumber.fill(0);
    scene.world.GameUi().field78abb20 = mode;
}

[[nodiscard]] std::function<void(ShopScene&)> InMode(std::int32_t mode)
{
    return [mode](ShopScene& scene) { Open(scene, mode); };
}

// With `length` digits typed. No opener types them, and the keys stop at the mode's 4 or 7.
[[nodiscard]] std::function<void(ShopScene&)> Typed(std::int32_t mode, std::size_t length)
{
    return [mode, length](ShopScene& scene)
    {
        Open(scene, mode);
        std::fill_n(scene.world.WarehouseLock().typedNumber.begin(), length, std::uint8_t{'1'});
    };
}

// The mouse at `spot` in mode 1, with the key held or not (0x78abb3a, which the step writes).
[[nodiscard]] std::function<void(ShopScene&)> Pointing(Ui::Point spot, bool pressed)
{
    return [spot, pressed](ShopScene& scene)
    {
        Open(scene, 1);
        scene.mouse = spot;
        scene.world.States().npcWindows.keypadPressed = pressed ? 1 : 0;
    };
}

} // namespace

std::string KeyName(std::size_t key)
{
    if (key == EraseKey)
        return "borrar";
    if (key == OkKey)
        return "aceptar";
    if (key == CancelKey)
        return "cancelar";
    return std::format("tecla-{}", key);
}

Ui::Point MiddleOfKey(std::size_t key)
{
    const Kernel::LayoutBox& box = KeyBoxes.at(key);
    return {box.left + box.width / 2, box.top + box.height / 2};
}

std::vector<KeypadState> KeypadStates()
{
    std::vector<KeypadState> states{{.name = "teclado-cerrado", .setUp = [](ShopScene&) {}}};
    for (std::int32_t mode = 1; mode <= 6; ++mode)
        states.push_back({.name = std::format("teclado-modo-{}", mode),
                          .setUp = InMode(mode),
                          // 6 has the title of 2 and asks for the personal number as 2 does.
                          .sameAs = mode == 6 ? "teclado-modo-2" : ""});
    for (const std::size_t length : {1U, 4U, 10U})
        states.push_back({.name = std::format("teclado-escrito-{}", length), .setUp = Typed(1, length)});
    states.push_back({.name = "teclado-personal-escrito-4", .setUp = Typed(2, 4)});
    for (const std::size_t key : {0U, 4U, 5U, 9U, 10U, 11U, 12U})
    {
        const std::string hovered = std::format("teclado-encima-{}", KeyName(key));
        states.push_back({.name = hovered, .setUp = Pointing(MiddleOfKey(key), false)});
        // The OK and the cancel have no pressed art.
        states.push_back({.name = std::format("teclado-apretada-{}", KeyName(key)),
                          .setUp = Pointing(MiddleOfKey(key), true),
                          .sameAs = key >= OkKey ? hovered : ""});
    }
    // 4 units above the art of the first row, which is at 154: the key is lit (Q-C923).
    states.push_back({.name = "teclado-encima-sobre-el-arte",
                      .setUp = Pointing({MiddleOfKey(0).x, 150}, false),
                      .sameAs = "teclado-encima-tecla-0"});
    states.push_back({.name = "teclado-un-renglon-mas-arriba",
                      .setUp = Pointing({MiddleOfKey(0).x, 149}, false),
                      .sameAs = "teclado-modo-1"});
    states.push_back({.name = "teclado-apretada-fuera", .setUp = Pointing({}, true), .sameAs = "teclado-modo-1"});
    return states;
}

KeypadDrawing DrawTheKeypadState(const Tables::GameData& data, const KeypadState& state, Core::PixelSize screen)
{
    ShopScene scene(data, screen);
    scene.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    state.setUp(scene);
    Ui::GameHudContext context = ShopContextOf(scene);
    KeypadDrawing drawing;
    drawing.in = HandOffOf(scene.sprites);
    const auto drawn = Warehouse::DrawTheKeypad(context, scene.world.States().npcWindows);
    EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                  { return InventoryTextureName(scene.store, slot); });
    const auto& typed = scene.world.WarehouseLock().typedNumber;
    drawing.after =
        std::format("{} keypad={} typed={} pressed={} styles={}", AfterOf(scene, "-"),
                    scene.world.GameUi().field78abb20, std::ranges::find(typed, std::uint8_t{0}) - typed.begin(),
                    scene.world.States().npcWindows.keypadPressed, scene.noted.Styles());
    return drawing;
}

} // namespace Client::Tests
