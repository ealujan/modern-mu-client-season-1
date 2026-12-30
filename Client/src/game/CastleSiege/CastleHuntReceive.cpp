#include "CastleSiege/In/CastleSiegeReceive.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Chat/GameMessages.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "CastleSiege/CastleSiegeState.h"

#include <array>
#include <bit>
#include <cstdint>
#include <string>
#include <utility>

namespace Client::CastleSiege
{
Core::Expected<void, std::string> CastleUi::FailurePopup(const CastleReceiveContext& context, std::uint32_t address)
{
    if (auto cancelled = CastleUi::CancelPopup(context.world, context.send, context.answerThePanelDialog);
        !cancelled.HasValue())
        return cancelled;
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x6600d0: la respuesta de HuntZone sin medidor"));
    const std::array<std::string, 1> lines{std::move(text).Value()};
    Chat::ChatMessages messages(context.world, context.chat, *context.measure,
                                [screen = context.screen] { return screen; });
    auto popup = Ui::PopUpThePanelDialog(context.world.Panels().delegated.panelDialog,
                                         {.lines = lines, .flags = Ui::PanelDialogOk, .texts = context.texts},
                                         *context.measure, context.world.Hud().dcFont, messages, context.tick);
    if (!popup.HasValue())
        return Core::Unexpected(std::move(popup).Error());
    return {};
}

Core::Expected<void, std::string> ApplyHuntInformation(std::uint8_t mode, std::uint8_t allowed, std::uint32_t fee,
                                                       std::uint32_t max, std::uint32_t step,
                                                       const CastleReceiveContext& context)
{
    if (mode == 0)
        return CastleUi::FailurePopup(context, 0x76fc1ac);
    auto& window = context.castle.huntZone;
    window.mode = mode;
    window.allowed = allowed != 0 ? 1 : 0;
    window.fee = fee;
    window.editedFee = std::bit_cast<std::int32_t>(fee);
    window.max = std::bit_cast<std::int32_t>(max);
    window.step = std::bit_cast<std::int32_t>(step);
    Ui::PanelRegistry panels(context.world, context.random);
    auto opened = panels.Open(Ui::SecondCastleSiegePanel);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return {};
}

Core::Expected<void, std::string> ApplyHuntEntryResult(std::uint8_t result, const CastleReceiveContext& context)
{
    return result == 0 ? CastleUi::FailurePopup(context, 0x76fc1ac) : Core::Expected<void, std::string>{};
}
} // namespace Client::CastleSiege
