#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Maps/MapId.h"

#include <array>
#include <cstdint>
#include <string>

namespace Client::Core
{
class Log;
} // namespace Client::Core

namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Kernel
{
class WorldState;
struct GuildDirectory;
} // namespace Client::Kernel

namespace Client::Ui
{
struct GameHudContext;
struct GameUiContext;
} // namespace Client::Ui

// Map 30's battle interface: the same state receives B6/BB/B2 1D and feeds the step and the draw.
namespace Client::CastleSiege
{
struct CastleReceiveContext;
struct CastleSiegeState;

// 0x412140: keeps the object if the post still asks for the same class.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
RefreshTheSiegePanel(CastleSiegeState& castle, const Kernel::GuildDirectory& guild, Maps::MapId map);
// 0x412580: the B2 1D, with the panel at [0x5763530], goes to its vtable + 4. 0x4102b0/0x410580: a fixed table of
// seven marks; outside it the original overwrites the heap. MuRet ignores such a number, which the commander's seventh
// row sends, and logs the first one.
GAME_API void ReceiveSiegePanelStatus(CastleSiegeState& castle, const std::array<std::uint8_t, 4>& status,
                                      Core::Log& log);
// 0x411ed0: appends, does not replace; the index comes already adjusted by the BB caller.
GAME_API void AppendSiegePanelMember(CastleSiegeState& castle, std::uint8_t index, std::uint8_t x, std::uint8_t y);
// 0x4e7390 and 0x413c60: partial reset and hour/minute without normalizing.
GAME_API void ResetSiegeClock(CastleSiegeState& castle);
GAME_API void SetSiegeClock(CastleSiegeState& castle, std::uint8_t hours, std::uint8_t minutes, std::uint32_t tick);
// 0x44f120: opening without a send; the close does use the windows' wire.
GAME_API void OpenTheSiegeGate(Kernel::WorldState& world, CastleSiegeState& castle, std::uint16_t key);
// 0x44dd10: first releases the current weapon; then the other panels and finally opens the received mode.
[[nodiscard]] Core::Expected<void, std::string> ApplySiegeWeaponOpen(const CastleReceiveContext& context,
                                                                     std::uint16_t key, std::uint8_t mode);

[[nodiscard]] GAME_API Core::Expected<void, std::string> StepTheSiegeControls(const Ui::GameUiContext& context,
                                                                              CastleSiegeState& castle);
[[nodiscard]] GAME_API Core::Expected<void, std::string> StepTheBattleSkill(const Ui::GameUiContext& context);
[[nodiscard]] GAME_API Core::Expected<void, std::string> StepTheBattleSkillChoice(const Ui::GameUiContext& context,
                                                                                  CastleSiegeState& castle);
GAME_API void InitializeTheBattleSkill(Kernel::WorldState& world, Crt::CrtRandom& random);
[[nodiscard]] GAME_API Core::Expected<void, std::string> StepTheBattlePanel(const Ui::GameUiContext& context,
                                                                            CastleSiegeState& castle);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheSiegeControls(Ui::GameHudContext& context,
                                                                              const CastleSiegeState& castle);
// The skill tooltip at x, y with the slot and the skill: Tooltips::DrawTheSkillTooltip, which the HUD lends.
using SkillTooltipDrawer = Core::Expected<void, std::string>(Ui::GameHudContext& context, std::int32_t x,
                                                             std::int32_t y, std::int32_t slot, std::int32_t skill);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawTheBattleSkill(Ui::GameHudContext& context, CastleSiegeState& castle, SkillTooltipDrawer& drawTooltip);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheBattlePanel(Ui::GameHudContext& context,
                                                                            CastleSiegeState& castle);
GAME_API void DrawTheBattleClock(Ui::GameHudContext& context, CastleSiegeState& castle);
} // namespace Client::CastleSiege
