#include "support/DialogScenes.h"

#include "Actors/Drawing/GameItemRenderState.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Events/EventDrawing.h"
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
#include "Render/Frame/ITextDrawer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Render/SpriteVertex.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/ItemSetTables.h"
#include "Tooltips/GameTooltips.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GameHudContexts.h"
#include "support/FakeTextureStore.h"
#include "support/InventoryScenes.h"
#include "support/ItemSetFiles.h"

#include <bit>
#include <utility>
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

// 0x40ebd0's table with one used set (record 0 named "Delta"), for the set label that follows the /move window.
const Tables::ItemSetTables& SetLabelTables()
{
    static const Tables::ItemSetTables Tables = []
    {
        std::vector<std::byte> options(Tables::ItemSetOptionTableSize, std::byte{0xff});
        constexpr std::string_view Name = "Delta";
        for (std::size_t letter = 0; letter < Name.size(); ++letter)
            options[letter] = static_cast<std::byte>(Name[letter]);
        options[Name.size()] = std::byte{0};
        options[0x3c] = std::byte{4};
        return ItemSetTablesFrom(std::vector<std::byte>(Tables::ItemSetTypeTableSize, std::byte{0}), options);
    }();
    return Tables;
}

std::string VertexText(const Render::SpriteVertex& vertex)
{
    return std::format("{:08x}/{:08x}/{:08x}/{:08x}/{:08x},{:08x},{:08x},{:08x}",
                       std::bit_cast<std::uint32_t>(vertex.x), std::bit_cast<std::uint32_t>(vertex.y),
                       std::bit_cast<std::uint32_t>(vertex.u), std::bit_cast<std::uint32_t>(vertex.v),
                       std::bit_cast<std::uint32_t>(vertex.color.red), std::bit_cast<std::uint32_t>(vertex.color.green),
                       std::bit_cast<std::uint32_t>(vertex.color.blue),
                       std::bit_cast<std::uint32_t>(vertex.color.alpha));
}
} // namespace

void DialogTextTap::Keep(std::string_view text)
{
    std::string hex;
    for (const char letter : text)
        hex += std::format("{:02x}", static_cast<std::uint8_t>(letter));
    drawn.push_back(hex.empty() ? std::string("-") : std::move(hex));
}

void DialogTextTap::Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    Keep(text);
    m_inner.Draw(x, y, text, style);
}

void DialogTextTap::DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style)
{
    Keep(text);
    m_inner.DrawClippedAtLeft(x, y, text, style);
}

void DialogTextTap::DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                                int firstColumn, int columns)
{
    Keep(text);
    m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
}

void DialogTextTap::DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text,
                                        const Render::Text::TextStyle& style, int firstColumn, int columns)
{
    Keep(text);
    m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
}

void DialogTextTap::DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                              const Render::Text::BoxShape& box, bool clampY)
{
    Keep(text);
    m_inner.DrawBoxed(x, y, text, style, box, clampY);
}

void DialogScene::Open(const DialogState& state)
{
    DialogSetup setup{.world = world, .data = data, .measure = text, .screen = sprites.PixelScreen()};
    state.open(setup);
    mouse = setup.mouse;
    arrowHeld = setup.arrowHeld;
    tick = setup.tick;
    if (setup.click)
        world.Mouse().pendingClick = true;
}

Ui::GameHudContext DialogContextOf(DialogScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.tap);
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
    const ChaosMix::JewelBundleList& list = world.States().chaosMix.jewels.bundles;
    return std::format(
        "dialog={:#x} pending={:#x} buttons={},{},{} page={}/{} answer={:#x} panel={:#x}/{}s edits={},{} focus={} "
        "draws={},{} click={} list={} overlay={} measure={}x{} dc={} text={:08x} background={:08x} "
        "bundles={},{},{}x{} bar={:08x},{:08x},{:08x},{:08x},{:08x}",
        world.Dialogs().current, world.Dialogs().pending, box.buttons[0].state, box.buttons[1].state,
        box.thirdButton.state, box.page, box.lastPage, world.Trade().warningByte, Ui::PanelDialogHandle(panel),
        panel.elapsedSeconds, input.dialogEdit.text.Value().size(), input.numberField.text.Value().size(),
        static_cast<int>(input.focus), input.dialogEdit.draws, input.numberField.draws,
        world.Mouse().pendingClick ? 1 : 0, world.GameUi().focusedList, world.Panels().overlayMode, hud.arrowsTextWidth,
        hud.arrowsTextHeight, static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
        Render::BitsOf(hud.textColors.background), list.x, list.y, list.width, list.height,
        std::bit_cast<std::uint32_t>(list.barTop), std::bit_cast<std::uint32_t>(list.barBottom),
        std::bit_cast<std::uint32_t>(list.thumbY), std::bit_cast<std::uint32_t>(list.thumbWidth),
        std::bit_cast<std::uint32_t>(list.thumbHeight));
}

namespace
{
// The piece the frame draws after `state`'s (GameInterfacePass.cpp's stage list): the tooltips after the dialogs (a
// skill's), the event time after the panels' dialog, the set label after /move and the cursor after the dialog's item.
// Drawn by its own function on its own canvas after the world is given what makes it draw something.
Core::Expected<void, std::string> DrawTheNextPiece(DialogScene& scene, const DialogState& state)
{
    Ui::GameHudContext context = DialogContextOf(scene);
    const Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
    switch (state.piece)
    {
    case DialogPiece::Dialogs:
    {
        scene.world.GameUi().skillTooltip = 1;
        scene.world.GameUi().skillTooltipX = 100;
        scene.world.GameUi().skillTooltipY = 100;
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Right);
        return Tooltips::DrawTheTooltips(context);
    }
    case DialogPiece::PanelDialog:
    {
        constexpr std::uint16_t TwoMinutesFiveSeconds = 125;
        scene.world.GuildBattle().timeValue = TwoMinutesFiveSeconds;
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        return Events::DrawTheEventTime(context);
    }
    case DialogPiece::Move:
    {
        scene.world.ItemSets().byte9305 = 1;
        context.setOptions = &SetLabelTables().options;
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        return Tooltips::DrawTheSetLabel(context);
    }
    case DialogPiece::Item:
        break;
    }
    const Ui::HudCanvasScope canvas(context, Render::Canvas::Projected);
    return Hud::DrawTheGameCursor(context, states);
}
} // namespace

std::string DialogNextQuadOf(DialogScene& scene, const DialogState& state)
{
    const std::size_t before = scene.sprites.Vertices().size();
    const auto drawn = DrawTheNextPiece(scene, state);
    const auto vertices = scene.sprites.Vertices();
    if (vertices.size() < before + 6)
        return std::format("nextquad=none({})", drawn.HasValue() ? std::string("drew nothing") : drawn.Error());
    std::string line = std::format("nextquad={} first=", drawn.HasValue() ? "drawn" : "stopped");
    for (std::size_t vertex = before; vertex < before + 6; ++vertex)
        line += VertexText(vertices[vertex]) + ";";
    for (const Render::DrawCommand& command : scene.sprites.Commands())
    {
        if (command.firstVertex <= before && before < command.firstVertex + command.vertexCount)
        {
            line += std::format(" blend={} alphaTest={} texture={}", static_cast<int>(command.blend),
                                command.alphaTest ? 1 : 0, DialogTextureName(scene.store, command.texture));
            break;
        }
    }
    return line;
}

std::string DialogAfterLine(const DialogScene& scene, const DialogState& state, Core::PixelSize screen,
                            const Core::Expected<void, std::string>& drawn)
{
    std::string texts;
    for (const std::string& text : scene.tap.drawn)
        texts += (texts.empty() ? "" : ",") + text;
    return std::format("{} {} {}x{} rand={:08x} | {} | texts={} | {}", state.name, PieceNameOf(state.piece),
                       screen.width, screen.height, scene.random.State(), DialogProbeOf(scene.world),
                       texts.empty() ? std::string("-") : texts,
                       drawn.HasValue() ? std::string("drawn") : std::format("stopped: {}", drawn.Error()));
}
} // namespace Client::Tests
