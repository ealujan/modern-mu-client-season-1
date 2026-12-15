#include "support/DialogScenes.h"

#include "Actors/Drawing/GameItemRenderState.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Guild/GuildDrawing.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/GameHud.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/ModuleStates.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/HudState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GameHudContexts.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"

#include <bit>
#include <cstdint>
#include <cstddef>
#include <format>
#include <string_view>
#include <string>
#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <vector>

namespace Client::Tests
{
namespace
{
// The far plane of a world frame (0x6d5d44): the dialog's item pass only reads it for its projection.
constexpr float DialogItemFarPlane = 1100.0f;

std::string_view PieceNameOf(DialogPiece piece)
{
    switch (piece)
    {
    case DialogPiece::Dialogs:
        return "dialogs";
    case DialogPiece::PanelDialog:
        return "panel";
    case DialogPiece::Move:
        return "move";
    case DialogPiece::Item:
        return "item";
    }
    return "?";
}

std::string HandOffText(const BatchHandOff& handOff)
{
    return std::format(
        "{:08x},{:08x},{:08x},{:08x} blend={} alphaTest={} texture={}", std::bit_cast<std::uint32_t>(handOff.color.red),
        std::bit_cast<std::uint32_t>(handOff.color.green), std::bit_cast<std::uint32_t>(handOff.color.blue),
        std::bit_cast<std::uint32_t>(handOff.color.alpha), static_cast<int>(handOff.blend), handOff.alphaTest ? 1 : 0,
        handOff.texture ? 1 : 0);
}
} // namespace

void DialogScene::Open(const DialogState& state)
{
    DialogSetup setup{.world = world, .data = data, .measure = text};
    state.open(setup);
    mouse = setup.mouse;
    arrowHeld = setup.arrowHeld;
    tick = setup.tick;
    if (setup.click)
        world.Mouse().pendingClick = true;
}

Ui::GameHudContext DialogContextOf(DialogScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = &*scene.data.text;
    context.items = &scene.data.items->table;
    context.skills = &*scene.data.skills;
    context.mouse = scene.mouse;
    context.arrowHeld = scene.arrowHeld;
    context.tickCount = scene.tick;
    return context;
}

Items::UiItemResources DialogItemsRig::Resources(DialogScene& scene, Core::PixelSize screen)
{
    special.random = &scene.random;
    special.worldClock = 0.0f;
    itemContext.special = &special;
    itemContext.selections = &scene.world.States().itemRender.selections;
    auto pass = Items::MakeUiItemPass(screen);
    return Items::UiItemResources{.batch = models,
                                  .models = uiModels,
                                  .poseCarry = poseCarry,
                                  .itemContext = itemContext,
                                  .flushSprites = [&scene] { scene.sprites.Restart(); },
                                  .flushModels = [] {},
                                  .pass = pass.HasValue() ? pass.Value() : Items::UiItemPass{}};
}

std::vector<glm::vec3> DialogItemsRig::TriangleOrigins() const
{
    std::vector<glm::vec3> origins;
    const auto vertices = models.Vertices();
    for (std::size_t index = 0; index + 2 < vertices.size(); index += 3)
        origins.push_back(vertices[index].position);
    return origins;
}

Core::Expected<void, std::string> DrawTheDialogPiece(DialogScene& scene, const DialogState& state, DialogItemsRig* rig)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = DialogContextOf(scene);
    const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
    const Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
    switch (state.piece)
    {
    case DialogPiece::Dialogs:
        return Hud::Dialogs::DrawTheGameDialogs(context, states);
    case DialogPiece::PanelDialog:
        return Guild::DrawThePanelDialog(context, scene.world.Panels().delegated.panelDialog,
                                         scene.world.States().guild);
    case DialogPiece::Move:
        return Hud::DrawTheOverlays(context, states);
    case DialogPiece::Item:
        break;
    }
    if (rig == nullptr)
        return Core::Unexpected(std::string("the dialog's item needs its rig"));
    rig->models.Begin(Render::Pass3D{});
    Items::UiItemResources resources = rig->Resources(scene, scene.sprites.Screen());
    context.uiItems = &resources;
    auto drawn = Hud::DrawTheDialogItem(context, scene.world.States().items, DialogItemFarPlane);
    Items::CloseUiItemPass(resources);
    return drawn;
}

std::string DialogTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    return InventoryTextureName(store, slot);
}

std::string DialogProbeOf(const Kernel::WorldState& world)
{
    const Ui::DialogBoxState& box = world.DialogBox();
    const Ui::PanelDialogState& panel = world.Panels().delegated.panelDialog;
    const Ui::ChatInputState& input = world.ChatInput();
    const Kernel::HudState& hud = world.Hud();
    return std::format(
        "dialog={:#x} pending={:#x} buttons={},{},{} page={}/{} answer={:#x} panel={:#x}/{}s edits={},{} focus={} "
        "list={} overlay={} measure={}x{} dc={} text={:08x} background={:08x}",
        world.Dialogs().current, world.Dialogs().pending, box.buttons[0].state, box.buttons[1].state,
        box.thirdButton.state, box.page, box.lastPage, world.Trade().warningByte, Ui::PanelDialogHandle(panel),
        panel.elapsedSeconds, input.dialogEdit.text.Value().size(), input.numberField.text.Value().size(),
        static_cast<int>(input.focus), world.GameUi().focusedList, world.Panels().overlayMode, hud.arrowsTextWidth,
        hud.arrowsTextHeight, static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
        Render::BitsOf(hud.textColors.background));
}

std::string DialogAfterLine(const DialogScene& scene, const DialogState& state, Core::PixelSize screen,
                            const Core::Expected<void, std::string>& drawn)
{
    return std::format("{} {} {}x{} rand={:08x} | {} | next={} | {}", state.name, PieceNameOf(state.piece),
                       screen.width, screen.height, scene.random.State(), DialogProbeOf(scene.world),
                       HandOffText(HandOffOf(scene.sprites)),
                       drawn.HasValue() ? std::string("drawn") : std::format("stopped: {}", drawn.Error()));
}
} // namespace Client::Tests
