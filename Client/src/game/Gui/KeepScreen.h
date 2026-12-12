#pragma once

#include "Core/IClock.h"
#include "GameApi.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Platform/Resolution.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Core
{
class Log;
} // namespace Client::Core

// The question the options panel asks after an Aceptar changed the resolution or the display mode while the game runs:
// keep the new screen, or go back to the one before, which it does on its own when nobody answers in time. Its view
// model as a skin's document reads it and the actions the document may send.
namespace Client::GameGui
{
class OptionsTarget;

inline constexpr std::string_view KeepScreenModelName = "keepScreen";

// How long it waits for an answer, in the game's time.
inline constexpr Core::Duration KeepScreenWait = std::chrono::seconds{15};

// A display mode as the options panel shows it; a mode out of range is the nearest one.
[[nodiscard]] GAME_API std::string_view DisplayModeName(int mode);

// The model's fields, bound by these names in this order (contracts.md). keepBefore names the screen it goes back to:
// its size as the panel's resolutions name theirs ("1920 x 1080"), or its display mode as the panel shows it when only
// the mode changed. keepSecondsLeft is the whole seconds left, rounded up: 15 when it opens, 14 once a second passed.
struct KeepScreenView
{
    std::string keepBefore;
    int keepSecondsLeft = 0;
};

// keep() keeps the new screen; revert() goes back to the one before.
inline constexpr std::array<ActionContract, 2> KeepScreenActions{{{"keep", ""}, {"revert", ""}}};

enum class KeepAnswer : std::uint8_t
{
    Waiting,
    Kept,
    // revert(), Esc or the scene going away.
    Reverted,
    // Nobody answered within KeepScreenWait: it went back too.
    RanOut,
};

class GAME_API KeepScreen
{
public:
    // Binds the view's fields and the actions into `model`, which keeps pointers to them: it outlives every window the
    // model is open in. `screen` is what an accept() changed; `target` and `log` outlive it.
    KeepScreen(Gui::GuiModel& model, const ScreenChange& screen, OptionsTarget& target, Core::Log& log);
    KeepScreen(const KeepScreen&) = delete;
    KeepScreen& operator=(const KeepScreen&) = delete;
    KeepScreen(KeepScreen&&) = delete;
    KeepScreen& operator=(KeepScreen&&) = delete;
    ~KeepScreen() = default;

    // The documents' actions in order, then `elapsed` of the game's time. Going back sets the screen before through
    // the target. The first answer stays: after it, steps and answers change nothing.
    [[nodiscard]] KeepAnswer Step(Core::Duration elapsed);
    // Enter in the scenes. They return the answer that stands: the first one given.
    KeepAnswer Keep();
    // Esc in the scenes, or its scene going away.
    KeepAnswer Revert();

private:
    void Take(const Gui::GuiAction& action);
    KeepAnswer Answer(KeepAnswer answer);
    void ShowSecondsLeft();

    Gui::GuiModel& m_model;
    Platform::Resolution m_before;
    int m_beforeMode;
    OptionsTarget& m_target;
    Core::Log& m_log;
    KeepScreenView m_view;
    Core::Duration m_left = KeepScreenWait;
    KeepAnswer m_answer = KeepAnswer::Waiting;
};
} // namespace Client::GameGui
