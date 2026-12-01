#include "Social/GameSocialSteps.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/Social/Duel.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Social/Trade.h"
#include "Ui/GameUiContext.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Kernel/TradeState.h"
#include "Kernel/DuelState.h"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace Client::Social
{
namespace
{
// 0x5ece12..0x5ed4c6: the foot buttons, 0x18 × 0x18 at y + 0x186.
constexpr std::int32_t ButtonTop = 0x186;
constexpr std::int32_t ButtonSize = 0x18;
constexpr std::int32_t MoneyButtonLeft = 0x1a;
constexpr std::int32_t OkButtonLeft = 0x61;
constexpr std::int32_t CancelButtonLeft = 0x89;
constexpr Audio::SoundId ButtonSound = Sound::ButtonClickSound;
// 0x5ece66..0x5ece9a: the zen dialog and what it leaves.
constexpr std::int32_t MoneyDialog = 0x73;
constexpr std::int32_t MoneyFieldLimit = 8;
constexpr std::int32_t MoneyFieldCount = 1;
constexpr std::int32_t MoneyButtonMark = 2;
// 0x5ecf5b..0x5ecf71: the OK's warning with the other's grid changed.
constexpr std::int32_t ChangedWarningKind = 3;
constexpr std::uint8_t ChangedWarningByte = 0xff;
constexpr std::int32_t ChangedWarningLines = 4;
constexpr std::int32_t ChangedWarningText = 0x173;
constexpr std::int32_t ChangedWarningDialog = 0x94;
// 0x5ed92c..0x5ed936.
constexpr std::int32_t ButtonMouseUpdateTimeMax = 6;
// 0x5ebcdf..0x5ebcf8: the duel request box.
constexpr std::int32_t DuelBoxLeft = 0xd5;
constexpr std::int32_t DuelBoxRight = 0x1aa;
constexpr std::int32_t DuelBoxTop = 0x6e;
constexpr std::int32_t DuelBoxBottom = 0x118;
// 0x5ebd01..0x5ebd2b and 0x5ec522..: yes and no.
constexpr std::int32_t DuelYesLeft = 0xed;
constexpr std::int32_t DuelYesRight = 0x133;
constexpr std::int32_t DuelNoLeft = 0x14c;
constexpr std::int32_t DuelNoRight = 0x192;
constexpr std::int32_t DuelButtonTop = 0xfa;
constexpr std::int32_t DuelButtonBottom = 0x10f;
// A C3's padding and serial (rand() at 0x5ed19a or 0x5ec1e4, and 0x40b3f0 when closing the serial's entry).
constexpr std::uint32_t C3Randoms = 2;

bool InRange(const Ui::GameUiContext& context, std::int32_t left, std::int32_t right, std::int32_t top,
             std::int32_t bottom)
{
    return context.mouseX >= left && context.mouseX < right && context.mouseY >= top && context.mouseY < bottom;
}

bool OnTheButton(const Ui::GameUiContext& context, std::int32_t x, std::int32_t y, std::int32_t left)
{
    return InRange(context, x + left, x + left + ButtonSize, y + ButtonTop, y + ButtonTop + ButtonSize);
}

Core::Expected<void, std::string> SendInC3(const Ui::GameUiContext& context, Protocol::Outgoing outgoing,
                                           const char* where)
{
    if (context.requests == nullptr)
        return Core::Unexpected(std::string(where) + ": el paquete sin el cable");
    context.random.Discard(C3Randoms);
    context.requests->SendGamePacket(std::move(outgoing));
    return {};
}

// 0x5ece4c..0x5eceae.
void PressTheMoneyButton(const Ui::GameUiContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    runtime.mouse.pendingClick = false;
    Ui::PushDialog(runtime.dialogs, MoneyDialog);
    Ui::ResetTheTextBuffers(runtime.chatInput, false);
    runtime.chatInput.dialogFieldLimit = MoneyFieldLimit;
    runtime.chatInput.fieldCount = MoneyFieldCount;
    runtime.ui.chatOpen = false;
    runtime.chatInput.moneyField = 1;
    runtime.chatInput.typedMoney = 0;
    runtime.trade.field78abacc = MoneyButtonMark;
    runtime.RequestSound(ButtonSound);
}

// 0x5ecf2d..0x5ed476.
Core::Expected<void, std::string> PressTheOkButton(const Ui::GameUiContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    Kernel::TradeState& trade = runtime.trade;
    runtime.mouse.pendingClick = false;
    runtime.RequestSound(ButtonSound);
    if (runtime.cursorItemCount != 0)
        return {};
    if (trade.changed != 0 && trade.ownOk == 0)
    {
        trade.warningKind = ChangedWarningKind;
        trade.warningByte = ChangedWarningByte;
        return Ui::OpenTextDialog(runtime.dialogBox, runtime.dialogs, context.texts, ChangedWarningLines,
                                  ChangedWarningText, ChangedWarningDialog);
    }
    trade.ownOk = trade.ownOk != 0 ? 0 : 1;
    trade.changed = 1;
    return SendInC3(context, Protocol::Social::WriteTradeOkButton(trade.ownOk), "0x5ed1a0");
}

// 0x5ed4cc..0x5ed936.
Core::Expected<void, std::string> PressTheCancelButton(const Ui::GameUiContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    runtime.mouse.pendingClick = false;
    runtime.RequestSound(ButtonSound);
    if (runtime.cursorItemCount != 0)
        return {};
    runtime.trade.changed = 0;
    if (auto sent = SendInC3(context, Protocol::Social::WriteTradeCancel(), "0x5ed525"); !sent.HasValue())
        return sent;
    runtime.mouse.updateTime = 0;
    runtime.mouse.updateTimeMax = ButtonMouseUpdateTimeMax;
    return {};
}

Protocol::FrontEnd::NameBytes RivalName(const Kernel::DuelState& duel)
{
    Protocol::FrontEnd::NameBytes name{};
    std::ranges::copy(std::span(duel.rivalName).first(name.size()), name.begin());
    return name;
}
} // namespace

Core::Expected<void, std::string> StepTheTradeWindow(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    if (!panels.IsOpen(Ui::TradePanel))
        return {};
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    Kernel::TradeState& trade = runtime.trade;
    const std::int32_t x = runtime.hud.tradeX;
    const std::int32_t y = runtime.hud.tradeY;
    if (OnTheButton(context, x, y, MoneyButtonLeft) && runtime.mouse.pendingClick)
        PressTheMoneyButton(context);
    if (trade.okWait > 0)
        --trade.okWait;
    if (trade.okWait == 0 && runtime.cursorItemCount == 0 && OnTheButton(context, x, y, OkButtonLeft) &&
        runtime.mouse.pendingClick)
    {
        if (auto pressed = PressTheOkButton(context); !pressed.HasValue())
            return pressed;
    }
    if (OnTheButton(context, x, y, CancelButtonLeft) && runtime.mouse.pendingClick)
        return PressTheCancelButton(context);
    return {};
}

Core::Expected<void, std::string> StepTheDuelRequest(const Ui::GameUiContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    if (runtime.ui.field78abad9 == 0)
        return {};
    if (InRange(context, DuelBoxLeft, DuelBoxRight, DuelBoxTop, DuelBoxBottom))
        runtime.ui.mouseOnUi = 1;
    const Kernel::DuelState& duel = runtime.duel;
    const auto answer = [&](std::uint8_t accepted, const char* where) -> Core::Expected<void, std::string>
    {
        const auto key = static_cast<std::uint16_t>(duel.rivalKey & 0xffff);
        if (auto sent = SendInC3(context, Protocol::Social::WriteDuelAnswer(accepted, key, RivalName(duel)), where);
            !sent.HasValue())
            return sent;
        runtime.ui.field78abad9 = 0;
        return {};
    };
    if (InRange(context, DuelYesLeft, DuelYesRight, DuelButtonTop, DuelButtonBottom) && runtime.mouse.pendingClick)
    {
        if (auto yes = answer(1, "0x5ebd3f"); !yes.HasValue())
            return yes;
    }
    if (InRange(context, DuelNoLeft, DuelNoRight, DuelButtonTop, DuelButtonBottom) && runtime.mouse.pendingClick)
        return answer(0, "0x5ec55d");
    return {};
}
} // namespace Client::Social
