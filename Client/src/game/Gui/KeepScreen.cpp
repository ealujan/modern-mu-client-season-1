#include "Gui/KeepScreen.h"

#include "Core/IClock.h"
#include "Core/Log.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/DisplayMode.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view KeepAction = "keep";
constexpr std::string_view RevertAction = "revert";
constexpr std::string_view BeforeField = "keepBefore";
constexpr std::string_view SecondsLeftField = "keepSecondsLeft";

constexpr int LastDisplayMode = static_cast<int>(Platform::DisplayMode::Fullscreen);
// The display modes as the options panel shows them (season1's opciones.rml), in Platform::DisplayMode's order.
constexpr std::array<std::string_view, LastDisplayMode + 1> DisplayModeNames{"Ventana", "Sin bordes",
                                                                             "Pantalla completa"};

std::string BeforeName(const ScreenChange& screen)
{
    if (screen.before != screen.after)
        return ResolutionName(screen.before);
    return std::string(DisplayModeName(screen.beforeMode));
}

int WholeSecondsIn(Core::Duration left)
{
    return static_cast<int>(std::chrono::ceil<std::chrono::seconds>(left).count());
}
} // namespace

std::string_view DisplayModeName(int mode)
{
    return DisplayModeNames[static_cast<std::size_t>(std::clamp(mode, 0, LastDisplayMode))];
}

KeepScreen::KeepScreen(Gui::GuiModel& model, const ScreenChange& screen, OptionsTarget& target, Core::Log& log)
    : m_model(model), m_before(screen.before), m_beforeMode(screen.beforeMode), m_target(target), m_log(log),
      m_view{.keepBefore = BeforeName(screen), .keepSecondsLeft = WholeSecondsIn(KeepScreenWait)}
{
    m_model.Bind(std::string(BeforeField), &m_view.keepBefore);
    m_model.Bind(std::string(SecondsLeftField), &m_view.keepSecondsLeft);
    for (const ActionContract& action : KeepScreenActions)
    {
        m_model.Action(std::string(action.name));
    }
}

KeepAnswer KeepScreen::Step(Core::Duration elapsed)
{
    for (const Gui::GuiAction& action : m_model.TakeActions())
    {
        if (m_answer != KeepAnswer::Waiting)
            break;
        Take(action);
    }
    if (m_answer != KeepAnswer::Waiting)
        return m_answer;
    m_left = std::max(m_left - elapsed, Core::Duration::zero());
    ShowSecondsLeft();
    if (m_left == Core::Duration::zero())
        Answer(KeepAnswer::RanOut);
    return m_answer;
}

KeepAnswer KeepScreen::Keep()
{
    return Answer(KeepAnswer::Kept);
}

KeepAnswer KeepScreen::Revert()
{
    return Answer(KeepAnswer::Reverted);
}

void KeepScreen::Take(const Gui::GuiAction& action)
{
    const std::size_t count = action.arguments.size();
    if (action.name == KeepAction && count == 0)
        Keep();
    else if (action.name == RevertAction && count == 0)
        Revert();
    else
        m_log.Warning("{}: {} with {} arguments is none of its actions", m_model.Name(), action.name, count);
}

KeepAnswer KeepScreen::Answer(KeepAnswer answer)
{
    if (m_answer != KeepAnswer::Waiting)
        return m_answer;
    m_answer = answer;
    if (answer == KeepAnswer::Kept)
        return m_answer;
    if (m_target.SetScreen(m_before, m_beforeMode) == ScreenAnswer::Refused)
        m_log.Warning("la pantalla no pudo volver a {}", m_view.keepBefore);
    return m_answer;
}

void KeepScreen::ShowSecondsLeft()
{
    const int seconds = WholeSecondsIn(m_left);
    if (std::exchange(m_view.keepSecondsLeft, seconds) != seconds)
        m_model.Changed(SecondsLeftField);
}
} // namespace Client::GameGui
