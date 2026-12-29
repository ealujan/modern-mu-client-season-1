#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "GameApi.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>
#include <functional>
#include <string>

namespace Client::Tables
{
class TextTable;
}
namespace Client::Render::Text
{
class ITextMeasure;
}
namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Ui
{
struct GameHudContext;
struct GameUiContext;
} // namespace Client::Ui

// The three castle windows: 0x64d350, 0x6691c0 and 0x648a30, called by 0x657930, and their draws from 0x6579e0.
// The open flags and Senior's tab stay in DelegatedPanels, without parallel copies.
namespace Client::CastleSiege
{
struct CastleData;

// The castle's panels in the session's registry: the registration (0x80000: 0x64ae10 and 0x64b200), Senior and the
// hunting zone (0x100000 and 0x200000: 0x661310/0x6487c0 and 0x661bc0/0x6487d0, their steps and Senior's lock) and
// the siege's controls (0x400000, 0x800000 and 0x1000000: 0x44dcf0 and 0x44f770). What they send goes through `send`;
// without it, whatever sends stops. `answer` answers the dialogs their closes cancel (the guild lends it). Senior's
// notice measures with `measure` in `screen()` and reads `texts`.
class GAME_API CastlePanels final : public Ui::IPanel
{
public:
    static constexpr Ui::PanelId Ids = Ui::CastleSiegePanel | Ui::CastleSiegeListPanel | Ui::SecondCastleSiegePanel |
                                       Ui::SiegeWeaponPanel | Ui::SecondSiegeWeaponPanel | Ui::SiegeGatePanel;
    // The siege's controls draw in the weapon's turn and the castle's three windows in the registration's.
    static constexpr Ui::PanelId Windows = Ui::SiegeWeaponPanel | Ui::CastleSiegePanel;

    CastlePanels(Kernel::WorldState& world, CastleStates states, Crt::CrtRandom& random, CastleSender send,
                 PanelDialogAnswerer answer, const Render::Text::ITextMeasure* measure, const Tables::TextTable* texts,
                 std::function<Core::PixelSize()> screen);

    [[nodiscard]] Core::Expected<void, std::string> Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                           const Ui::GameUiContext* frame) override;
    [[nodiscard]] Core::Expected<bool, std::string> Closing(Ui::PanelId id, bool aux) override;
    [[nodiscard]] Core::Expected<void, std::string> Refused(Ui::PanelId id) override;
    [[nodiscard]] Core::Expected<void, std::string> Step(Ui::PanelId id, const Ui::GameUiContext& frame) override;
    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override;

private:
    Kernel::WorldState& m_world;
    CastleStates m_states;
    Crt::CrtRandom& m_random;
    CastleSender m_send;
    PanelDialogAnswerer m_answer;
    const Render::Text::ITextMeasure* m_measure;
    const Tables::TextTable* m_texts;
    std::function<Core::PixelSize()> m_screen;
};

[[nodiscard]] GAME_API Core::Expected<void, std::string> StepTheCastleWindow(const Ui::GameUiContext& context,
                                                                             const CastleStates& states, Ui::PanelId id,
                                                                             PanelDialogAnswerer answer);
// Whether the registration window, open, shows one of its two lists, which PgUp and PgDn move (0x64d090).
[[nodiscard]] bool TheRegistrationShowsAList(const CastleSiegeState& castle);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheCastleWindows(Ui::GameHudContext& context,
                                                                              CastleSiegeState& castle);
[[nodiscard]] Core::Expected<bool, std::string> AnswerTheCastleWindowDialog(Kernel::WorldState& world, CastleData& data,
                                                                            const CastleSender& send,
                                                                            Ui::PanelDialogOwner owner,
                                                                            std::uint32_t reason);

// 0x4e07f0 and 0x4e0860: B9 03/05 are also the hunting zone guard. The H13 reader lends the fields it read.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyHuntInformation(std::uint8_t mode, std::uint8_t allowed,
                                                                              std::uint32_t fee, std::uint32_t max,
                                                                              std::uint32_t step,
                                                                              const CastleReceiveContext& context);
[[nodiscard]] Core::Expected<void, std::string> ApplyHuntEntryResult(std::uint8_t result,
                                                                     const CastleReceiveContext& context);
} // namespace Client::CastleSiege
