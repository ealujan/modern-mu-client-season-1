#include "Events/EventChipWindow.h"

#include "Core/Expected.h"
#include "Math/X87.h"
#include "Protocol/Events/Events.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowPlaces.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Events/EventNpcWindows.h"
#include "Chat/GameChat.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/TradeState.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/OldControls.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/GameUiState.h"
#include "Tables/ItemCode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Events
{
namespace
{
using Result = Core::Expected<void, std::string>;
namespace Chip = EventChipPlaces;

// 0x4dd905: the length of the dialog field (0x6c8e78) with the entry open.
constexpr std::int32_t SerialFieldLimit = 0xc;
constexpr std::int32_t CloseMouseUpdateTimeMax = 6;

// 0x5f70c7: the +4 of the models of windows 2 and 4.
constexpr std::uint32_t StoneModelLevel = 0xf;
// 0x5e6d16: 0x558740(−1, −1), the free slots.
constexpr Tables::ItemCode FreeSlot = Tables::SignedNoItem;
constexpr std::int32_t AnyLevel = -1;

constexpr std::size_t InventoryFullText = 896;

using Math::F32;
using Math::Truncate;

bool InBox(std::int32_t mouseX, std::int32_t mouseY, const Ui::Rect& box)
{
    return mouseX >= box.x && mouseX < box.x + box.width && mouseY >= box.y && mouseY < box.y + box.height;
}

Core::Expected<std::string_view, std::string> TextOf(const Tables::TextTable* texts, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(texts, index, where);
}

// 0x5e6d34..0x5e6dab with 0x6c7b8c at 1: GetText of the EDIT (vtable + 0x50, up to 0xff bytes) onto the stack and the
// three dwords at [ebp-0x58], [ebp-0x54] and [ebp-0x50]. After the '\0' of a text under 11 letters lie the bytes the
// stack held, which MuRet zeroes (P-C247). More than 12 letters would overwrite the step's stack: only a SetText that
// nobody does in the game puts them there, and it stops.
Core::Expected<Protocol::Events::SerialPieces, std::string> SerialPiecesOf(const Ui::OldEdit& edit)
{
    const std::string_view text = edit.text.Value();
    if (text.size() > Chip::SerialLimit)
        return Core::Unexpected(
            std::format("0x5e6d68: el EDIT tiene {} bytes y GetText pisaría la pila del paso", text.size()));
    Protocol::Events::SerialPieces pieces{};
    for (std::size_t at = 0; at < text.size(); ++at)
        pieces[at / Protocol::Events::SerialPieceBytes][at % Protocol::Events::SerialPieceBytes] =
            static_cast<std::uint8_t>(text[at]);
    return pieces;
}

// 0x5e6cb8..0x5e7248: the serial number entry's confirm button, at (ftol(0x1c2 + 35), ftol(corner + 290)), 120 × 22.
Result StepTheSerialNumber(const Ui::GameUiContext& context, const Ui::OpenWindowZones& zones)
{
    if (!InBox(context.mouseX, context.mouseY, ConfirmBox(zones, context.world.Hud().inventoryY)) ||
        !context.world.Mouse().releasedClick)
        return {};
    if (CountInventoryItems(context.world.Inventory(), FreeSlot, AnyLevel) == 0)
    {
        auto text = TextOf(context.texts, InventoryFullText, "0x5e6d22");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        Ui::OpenMessageBox(context.world.DialogBox(), context.world.Dialogs(), text.Value());
    }
    else
    {
        auto pieces = SerialPiecesOf(context.world.ChatInput().dialogEdit);
        if (!pieces.HasValue())
            return Core::Unexpected(std::move(pieces).Error());
        if (auto sent = Chat::SendRaw(context.chat, Protocol::Events::WriteSerialNumber(pieces.Value()), "0x5e7184");
            !sent.HasValue())
            return sent;
    }
    // 0x5e7248.
    context.world.Mouse().leftHeld = false;
    return {};
}

// 0x4dd8f2..0x4dd8fe, 0x56b719..0x56b725 and 0x5e74a3..0x5e74b0: the zen mode (0x77f3b6a), the typed zen (0x77f3b6c)
// and 0x78abacc at 0.
void ForgetTheMoneyField(Kernel::WorldState& world)
{
    world.ChatInput().moneyField = 0;
    world.ChatInput().typedMoney = 0;
    world.Trade().field78abacc = 0;
}

// 0x5e7255..0x5e74c6: the close button.
Result StepTheCloseButton(const Ui::GameUiContext& context, const Ui::OpenWindowZones& zones, Ui::PanelRegistry& panels)
{
    Kernel::MouseState& mouse = context.world.Mouse();
    const Ui::Point inventory{context.world.Hud().inventoryX, context.world.Hud().inventoryY};
    if (!InBox(context.mouseX, context.mouseY, CloseBox(zones, inventory)) || !mouse.pendingClick)
        return {};
    mouse.pendingClick = false;
    mouse.updateTime = 0;
    mouse.updateTimeMax = CloseMouseUpdateTimeMax;
    if (auto sent = Chat::SendRaw(context.chat, Protocol::Events::WriteEventWindowLeave(), "0x5e739e");
        !sent.HasValue())
        return sent;
    context.world.Panels().field78abb00 = 0;
    if (auto closed = panels.Close(Ui::InventoryPanel); !closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    Ui::ResetTheTextBuffers(context.world.ChatInput(), false);
    // 0x5e749c..0x5e74b6.
    context.world.GameUi().chatOpen = false;
    ForgetTheMoneyField(context.world);
    context.world.SerialEntry() = false;
    // 0x5e74bf: SetFocus([0x5763544]), with 0x6c7b8c at 1. 0x553570 (0x5535bd) already emptied the EDIT's text.
    context.world.ChatInput().focus = Ui::ChatFocus::Game;
    return {};
}
} // namespace

void OpenTheSerialEntry(Kernel::WorldState& world, EventsState& events)
{
    events.serial = {};
    Ui::ResetTheTextBuffers(world.ChatInput(), false);
    world.GameUi().chatOpen = false;
    ForgetTheMoneyField(world);
    world.ChatInput().dialogFieldLimit = SerialFieldLimit;
    world.ChatInput().fieldCount = 1;
    world.SerialEntry() = true;
}

void CloseTheSerialEntry(Kernel::WorldState& world)
{
    Ui::ChatInputState& input = world.ChatInput();
    input.field = Ui::MessageField;
    input.messageBuffer.fill('\0');
    input.messageLength = 0;
    // 0x56b6f6..0x56b70d: vtable + 0x4c with 0 of the two EDITs, [0x5763504] and [0x5763508].
    input.dialogEdit.text.SetText({});
    input.numberField.text.SetText({});
    world.GameUi().chatOpen = false;
    ForgetTheMoneyField(world);
    world.SerialEntry() = false;
}

Core::Expected<void, std::string> StepTheEventChipWindow(const Ui::GameUiContext& context, const EventsState& events,
                                                         Ui::PanelRegistry& panels)
{
    const std::int32_t window = context.world.Panels().field78abb00;
    if (window == 0)
        return {};
    Kernel::MouseState& mouse = context.world.Mouse();
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::Chips)];
    if (InBox(context.mouseX, context.mouseY, ChipWindowBox(zones)))
        context.world.GameUi().mouseOnUi = 1;
    if (window == MutoNumberWindow)
    {
        // 0x5e6594..0x5e6864.
        if (InBox(context.mouseX, context.mouseY, ChipButtonBox(zones, window)) && mouse.releasedClick)
        {
            if (auto sent = Chat::SendRaw(context.chat, Protocol::Events::WriteMutoNumberRequest(), "0x5e67a0");
                !sent.HasValue())
                return sent;
            mouse.releasedClick = false;
        }
    }
    else if (window != SerialNumberWindow)
    {
        // 0x5e687b..0x5e6c94: with 2 the stone; with 1 or any other, the Rena.
        if (InBox(context.mouseX, context.mouseY, ChipButtonBox(zones, window)) && mouse.releasedClick)
        {
            mouse.releasedClick = false;
            const std::int32_t level = window == StoneChipWindow ? Chip::StoneLevel : 0;
            const std::int32_t place = FindInventoryItem(context.world.Inventory(), Chip::ChipItem, level);
            if (place != -1)
            {
                const auto type = static_cast<std::uint8_t>(static_cast<std::uint32_t>(window - 1) & 0xffu);
                if (auto sent = Chat::SendRaw(
                        context.chat, Protocol::Events::WriteEventChipRegister(type, static_cast<std::uint8_t>(place)),
                        "0x5e6bc9");
                    !sent.HasValue())
                    return sent;
            }
        }
    }
    else if (auto serial = StepTheSerialNumber(context, zones); !serial.HasValue())
        return serial;
    if (auto closed = StepTheCloseButton(context, zones, panels); !closed.HasValue())
        return closed;
    // 0x5e74cc..0x5e74d8.
    mouse.releasedClick = false;
    return {};
}

// The document shows the view at its point of the frame; from then on its zones answer. The batch is left as the ported
// window left it: white, in alpha.
Core::Expected<void, std::string> DrawTheEventChipWindow(Ui::GameHudContext& context, const EventsState& events)
{
    if (context.world.Panels().field78abb00 == 0)
        return {};
    EventChipView view;
    if (auto filled = FillTheChips(context, events, view); !filled.HasValue())
        return filled;
    if (ShowTheViews(events.windowPorts, EventWindowLayer::Chips, {.chips = &view}))
        events.windowZones[static_cast<std::size_t>(EventWindowLayer::Chips)].Drawn();
    context.sprites.SetColor(Render::Color{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f});
    // The ported EDIT left the alpha test off, and the close button's help, drawn after it, put it back.
    if (view.field && !view.closeHelp.shown)
        context.sprites.SetBlendWithoutAlphaTest();
    else
        context.sprites.SetBlend(Render::BlendMode::Alpha);
    return {};
}

Core::Expected<void, std::string> DrawTheEventChipItems(Ui::GameHudContext& context, const EventsState& events)
{
    const std::int32_t window = context.world.Panels().field78abb00;
    Tables::ItemCode type{Chip::ChipItem};
    std::uint32_t level = 0;
    if (window == StoneChipWindow || window == MutoNumberWindow)
        level = StoneModelLevel;
    else if (window == FifthWindow)
        type = Tables::ItemCode{0};
    auto box = Items::ItemSizeOf(context, type, "0x5f70e7");
    if (!box.HasValue())
        return Core::Unexpected(std::move(box).Error());
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::Chips)];
    const auto draw = [&context, &zones, &box, type, level](int item)
    {
        const Ui::Point place = ChipItemPlace(zones, item);
        box.Value().x = static_cast<float>(place.x);
        box.Value().y = static_cast<float>(place.y);
        return Items::DrawUiItem(context, box.Value(), type, level, 0, 0, false);
    };
    if (window != MutoNumberWindow)
    {
        if (auto drawn = draw(0); !drawn.HasValue())
            return drawn;
    }
    return draw(1);
}
} // namespace Client::Events
