#include "CastleSiege/In/CastleSiegeReceive.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/StderrSink.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "CastleSiege/CastleSeniorAnswers.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelDialog.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/ChatInput.h"

#include <cstdint>
#include <string>

namespace Client::CastleSiege
{
namespace
{
using Answer = void (*)(std::int32_t, const CastleAnswerContext&);

Core::Expected<bool, std::string> AnswerTheGiveUp(const CastleSender& send, std::uint32_t reason)
{
    if (reason == Ui::PanelAnswerConfirm)
    {
        if (!send)
            return Core::Unexpected(std::string("0x64ccd0: renunciar al asedio sin el cable"));
        send(Protocol::CastleSiege::WriteGiveUp());
    }
    return true;
}

Core::Expected<Answer, std::string> AnswerOf(Ui::PanelDialogOwner owner)
{
    switch (owner)
    {
    case Ui::PanelDialogOwner::CastleGate:
        return AnswerTheGateDialog;
    case Ui::PanelDialogOwner::CastleGateLife:
        return AnswerTheGateLifeDialog;
    case Ui::PanelDialogOwner::CastleGateDefense:
        return AnswerTheGateDefenseDialog;
    case Ui::PanelDialogOwner::CastleStatue:
        return AnswerTheStatueDialog;
    case Ui::PanelDialogOwner::CastleStatueLife:
        return AnswerTheStatueLifeDialog;
    case Ui::PanelDialogOwner::CastleStatueDefense:
        return AnswerTheStatueDefenseDialog;
    case Ui::PanelDialogOwner::CastleStatueRecovery:
        return AnswerTheStatueRecoveryDialog;
    case Ui::PanelDialogOwner::CastleTaxes:
        return AnswerTheTaxDialog;
    case Ui::PanelDialogOwner::CastleMoney:
        return Answer{nullptr};
    default:
        return Core::Unexpected(std::string("0x6600d0: el diálogo no tiene dueño del castillo"));
    }
}
} // namespace

Core::Expected<bool, std::string> AnswerTheCastleWindowDialog(Kernel::WorldState& world, CastleData& data,
                                                              const CastleSender& send, Ui::PanelDialogOwner owner,
                                                              std::uint32_t reason)
{
    if (owner == Ui::PanelDialogOwner::CastleGiveUp)
        return AnswerTheGiveUp(send, reason);
    const auto answer = AnswerOf(owner);
    if (!answer.HasValue())
        return Core::Unexpected(answer.Error());
    const auto wanted = owner == Ui::PanelDialogOwner::CastleMoney ? Ui::PanelAnswerOk : Ui::PanelAnswerConfirm;
    if (reason != wanted)
        return true;
    if (!send)
        return Core::Unexpected(std::string("la respuesta del castillo sin el cable"));
    Core::StderrSink sink;
    Core::Log log(sink, Core::LogLevel::Warning);
    const CastleAnswerContext context{.data = data, .log = log, .send = send};
    if (owner == Ui::PanelDialogOwner::CastleMoney)
        AnswerTheMoneyDialog(static_cast<std::int32_t>(reason), world.ChatInput().dialogEdit.text.Value(), context);
    else
        answer.Value()(static_cast<std::int32_t>(reason), context);
    return true;
}
} // namespace Client::CastleSiege
