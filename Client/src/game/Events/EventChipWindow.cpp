#include "Events/EventChipWindow.h"

#include "Core/Expected.h"
#include "Math/X87.h"
#include "Protocol/Events/Events.h"
#include "Events/EventWindowDrawing.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Events/EventNpcWindows.h"
#include "Chat/GameChat.h"
#include "Tables/TablesState.h"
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
// 0x5f7131 and 0x5f7150: the two models at (540, 298) and (540, 333).
constexpr float ItemModelLeft = 540.0f;
constexpr float ChipModelTop = 298.0f;
constexpr float StoneModelTop = 333.0f;
// 0x5e6d16: 0x558740(−1, −1), the free slots.
constexpr Tables::ItemCode FreeSlot = Tables::SignedNoItem;
constexpr std::int32_t AnyLevel = -1;

// The window 0x5f7047's table gives the lower count places to.
constexpr std::int32_t FifthWindow = 5;
constexpr std::size_t InventoryFullText = 896;

using Math::F32;
using Math::Truncate;

bool InBox(std::int32_t mouseX, std::int32_t mouseY, std::int32_t left, std::int32_t top, std::int32_t width,
           std::int32_t height)
{
    return mouseX >= left && mouseX < left + width && mouseY >= top && mouseY < top + height;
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
Result StepTheSerialNumber(const Ui::GameUiContext& context)
{
    const std::int32_t left =
        Truncate(F32(static_cast<double>(Chip::WindowLeft) + static_cast<double>(Chip::SerialShift)));
    const std::int32_t top =
        Truncate(F32(static_cast<double>(context.world.Hud().inventoryY) + static_cast<double>(Chip::ConfirmStepTop)));
    if (!InBox(context.mouseX, context.mouseY, left, top, Chip::ButtonWidth, Chip::ChipButtonHeight) ||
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
Result StepTheCloseButton(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    Kernel::MouseState& mouse = context.world.Mouse();
    if (!InBox(context.mouseX, context.mouseY, context.world.Hud().inventoryX + Chip::CloseLeft,
               context.world.Hud().inventoryY + Chip::CloseTop, Chip::CloseSize, Chip::CloseSize) ||
        !mouse.pendingClick)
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

Core::Expected<void, std::string> StepTheEventChipWindow(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    const std::int32_t window = context.world.Panels().field78abb00;
    if (window == 0)
        return {};
    Kernel::MouseState& mouse = context.world.Mouse();
    if (InBox(context.mouseX, context.mouseY, Chip::WindowLeft, Chip::WindowTop, Chip::WindowRight - Chip::WindowLeft,
              Chip::WindowBottom - Chip::WindowTop))
        context.world.GameUi().mouseOnUi = 1;
    if (window == MutoNumberWindow)
    {
        // 0x5e6594..0x5e6864.
        if (InBox(context.mouseX, context.mouseY, Chip::ButtonLeft, Chip::MutoButtonTop, Chip::ButtonWidth,
                  Chip::MutoButtonHeight) &&
            mouse.releasedClick)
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
        if (InBox(context.mouseX, context.mouseY, Chip::ButtonLeft, Chip::ChipButtonTop, Chip::ButtonWidth,
                  Chip::ChipButtonHeight) &&
            mouse.releasedClick)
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
    else if (auto serial = StepTheSerialNumber(context); !serial.HasValue())
        return serial;
    if (auto closed = StepTheCloseButton(context, panels); !closed.HasValue())
        return closed;
    // 0x5e74cc..0x5e74d8.
    mouse.releasedClick = false;
    return {};
}

Core::Expected<void, std::string> DrawTheEventChipWindow(Ui::GameHudContext& context, const EventsState& events,
                                                         const Tables::TablesState& tables)
{
    if (context.world.Panels().field78abb00 == 0)
        return {};
    EventChipView view;
    if (auto filled = FillTheChips(context, events, tables, view); !filled.HasValue())
        return filled;
    if (events.windowPorts != nullptr)
        events.windowPorts->show(EventWindowLayer::Chips, {.chips = &view});
    else
        DrawTheChips(context, view);
    return {};
}

Core::Expected<void, std::string> DrawTheEventChipItems(Ui::GameHudContext& context)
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
    box.Value().x = ItemModelLeft;
    if (window != MutoNumberWindow)
    {
        box.Value().y = ChipModelTop;
        if (auto drawn = Items::DrawUiItem(context, box.Value(), type, level, 0, 0, false); !drawn.HasValue())
            return drawn;
    }
    box.Value().y = StoneModelTop;
    return Items::DrawUiItem(context, box.Value(), type, level, 0, 0, false);
}
} // namespace Client::Events
