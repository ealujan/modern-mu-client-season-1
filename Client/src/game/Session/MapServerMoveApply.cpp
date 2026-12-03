#include "Session/MapServerMoveApply.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Session/RuntimeStates.h"
#include "Models/LogicalAccess.h"
#include "Tables/GameData.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Session/MapLoad.h"
#include "Session/ReturnToSelection.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Tables/MacroFile.h"
#include "Ui/ChatInput.h"
#include "Models/Cloth.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace Client::Session
{
namespace
{
// 0x412c10: 0x510f70 with −1, which only leaves alive one with key 0xffff (Q-C212).
constexpr std::int32_t NoKey = -1;
} // namespace

Core::Expected<void, std::string> ApplyMapServerLeave(const Kernel::WorldEntryResources& resources,
                                                      std::optional<std::uint8_t> chosenSlot)
{
    // 0x412b63: 0x61c210. The C1 1C F3 30 goes to the socket 0x4c1680 already closed: send fails and nothing goes out.
    auto body =
        Hud::Dialogs::OptionBodyOf(resources.world, resources.world.States().chat, resources.cloth.random, chosenSlot);
    if (!body.HasValue())
        return Core::Unexpected(std::move(body).Error());
    // 0x412b6d saves the macros and, on return, 0x412b77 waits before connecting.
    const auto saved =
        Tables::WriteMacroFile(resources.dataRoot, Tables::WrittenMacros(resources.world.ChatInput().macros));
    if (!saved.HasValue())
        resources.log.Warning("no se pudo guardar Macro.txt durante el cambio de servidor: {}", saved.Error());
    return {};
}

Core::Expected<void, std::string> ApplyMapServerJoin(const Kernel::WorldEntryResources& resources)
{
    KillOtherActors(resources.world, NoKey);
    return ResetForTheSelection(resources);
}

void PrepareMapServerAuthentication(const Kernel::WorldEntryResources& resources)
{
    static_cast<void>(resources.cloth.random.Next());
    std::uint8_t serialDepth = 0;
    {
        const Models::LogicalAccess serial(serialDepth, resources.cloth.random, Models::SerialCloseRandoms);
    }
}
} // namespace Client::Session
