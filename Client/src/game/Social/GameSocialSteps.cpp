#include "Social/GameSocialSteps.h"
#include "Social/DuelView.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/Social/Duel.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Social/Trade.h"
#include "Ui/GameUiContext.h"
#include "Kernel/StepTime.h"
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
#include <string_view>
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
    context.world.Mouse().pendingClick = false;
    Ui::PushDialog(context.world.Dialogs(), MoneyDialog);
    Ui::ResetTheTextBuffers(context.world.ChatInput(), false);
    context.world.ChatInput().dialogFieldLimit = MoneyFieldLimit;
    context.world.ChatInput().fieldCount = MoneyFieldCount;
    context.world.GameUi().chatOpen = false;
    context.world.ChatInput().moneyField = 1;
    context.world.ChatInput().typedMoney = 0;
    context.world.Trade().field78abacc = MoneyButtonMark;
    context.world.RequestSound(ButtonSound);
}

// 0x5ecf2d..0x5ed476.
Core::Expected<void, std::string> PressTheOkButton(const Ui::GameUiContext& context)
{
    Kernel::TradeState& trade = context.world.Trade();
    context.world.Mouse().pendingClick = false;
    context.world.RequestSound(ButtonSound);
    if (context.world.Cursor().count != 0)
        return {};
    if (trade.changed != 0 && trade.ownOk == 0)
    {
        trade.warningKind = ChangedWarningKind;
        trade.warningByte = ChangedWarningByte;
        return Ui::OpenTextDialog(context.world.DialogBox(), context.world.Dialogs(), context.texts,
                                  ChangedWarningLines, ChangedWarningText, ChangedWarningDialog);
    }
    trade.ownOk = trade.ownOk != 0 ? 0 : 1;
    trade.changed = 1;
    return SendInC3(context, Protocol::Social::WriteTradeOkButton(trade.ownOk), "0x5ed1a0");
}

// 0x5ed4cc..0x5ed936.
Core::Expected<void, std::string> PressTheCancelButton(const Ui::GameUiContext& context)
{
    context.world.Mouse().pendingClick = false;
    context.world.RequestSound(ButtonSound);
    if (context.world.Cursor().count != 0)
        return {};
    context.world.Trade().changed = 0;
    if (auto sent = SendInC3(context, Protocol::Social::WriteTradeCancel(), "0x5ed525"); !sent.HasValue())
        return sent;
    context.world.Mouse().updateTime = 0;
    context.world.Mouse().updateTimeMax = ButtonMouseUpdateTimeMax;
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
    Kernel::TradeState& trade = context.world.Trade();
    const std::int32_t x = context.world.Hud().tradeX;
    const std::int32_t y = context.world.Hud().tradeY;
    if (OnTheButton(context, x, y, MoneyButtonLeft) && context.world.Mouse().pendingClick)
        PressTheMoneyButton(context);
    if (trade.okWait > 0 && context.world.Time().ReferenceStep()) // 0x5ecde0
        --trade.okWait;
    if (trade.okWait == 0 && context.world.Cursor().count == 0 && OnTheButton(context, x, y, OkButtonLeft) &&
        context.world.Mouse().pendingClick)
    {
        if (auto pressed = PressTheOkButton(context); !pressed.HasValue())
            return pressed;
    }
    if (OnTheButton(context, x, y, CancelButtonLeft) && context.world.Mouse().pendingClick)
        return PressTheCancelButton(context);
    return {};
}

Core::Expected<void, std::string> StepTheDuelRequest(const Ui::GameUiContext& context, const DuelPorts* ports)
{
    if (context.world.GameUi().field78abad9 == 0)
        return {};
    // The documents' zones, or today's rectangles without them.
    const bool zones = ports != nullptr && ports->inZone;
    const auto over =
        [&](std::string_view zone, std::int32_t left, std::int32_t right, std::int32_t top, std::int32_t bottom)
    { return zones ? ports->inZone(zone) : InRange(context, left, right, top, bottom); };
    if (over("duelo", DuelBoxLeft, DuelBoxRight, DuelBoxTop, DuelBoxBottom))
        context.world.GameUi().mouseOnUi = 1;
    const Kernel::DuelState& duel = context.world.Duel();
    const auto answer = [&](std::uint8_t accepted, const char* where) -> Core::Expected<void, std::string>
    {
        const auto key = static_cast<std::uint16_t>(duel.rivalKey & 0xffff);
        if (auto sent = SendInC3(context, Protocol::Social::WriteDuelAnswer(accepted, key, RivalName(duel)), where);
            !sent.HasValue())
            return sent;
        context.world.GameUi().field78abad9 = 0;
        return {};
    };
    if (over("si", DuelYesLeft, DuelYesRight, DuelButtonTop, DuelButtonBottom) && context.world.Mouse().pendingClick)
    {
        if (auto yes = answer(1, "0x5ebd3f"); !yes.HasValue())
            return yes;
    }
    if (over("no", DuelNoLeft, DuelNoRight, DuelButtonTop, DuelButtonBottom) && context.world.Mouse().pendingClick)
        return answer(0, "0x5ec55d");
    return {};
}
} // namespace Client::Social
