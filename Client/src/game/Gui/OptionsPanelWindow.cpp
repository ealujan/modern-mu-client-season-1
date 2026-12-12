#include "Gui/OptionsPanelWindow.h"

#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/ClientSettings.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view OptionsWindowName = "opciones";
constexpr std::string_view KeepWindowName = "mantener";

Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}
} // namespace

// The model first: the panel binds into it, and both outlive the window. `start` is what the panel opened with, for a
// panel built again on a new screen size.
struct OptionsPanelWindow::Shown
{
    Shown(const OptionsView& opened, const OptionsView& showing, std::span<const Platform::Resolution> sizes,
          Core::PixelSize size, OptionsTarget& target, Core::Log& log)
        : panel(model, opened, showing, sizes, size, target, log), start(opened), screen(size)
    {
    }

    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsPanel panel;
    OptionsView start;
    Core::PixelSize screen;
    Gui::WindowId window{};
};

// The question after an accept() that gave the window a new screen. The model first, as the panel's.
struct OptionsPanelWindow::Asked
{
    Asked(const ScreenChange& change, const OptionsView& accepted, Core::PixelSize size, OptionsTarget& target,
          Core::Log& log)
        : question(model, change, target, log), saved(change.saved), kept(accepted), screen(size)
    {
    }

    Gui::GuiModel model{std::string(KeepScreenModelName)};
    KeepScreen question;
    // What a kept screen saves: its keys, and the settings as accepted for the next Fill.
    std::vector<SettingChange> saved;
    OptionsView kept;
    Core::PixelSize screen;
    Gui::WindowId window{};
};

OptionsPanelWindow::OptionsPanelWindow(Gui::GuiHost* host, IClientSettings* settings, Core::Log& log)
    : m_host(host), m_settings(settings), m_log(log)
{
}

OptionsPanelWindow::~OptionsPanelWindow()
{
    Close();
}

void OptionsPanelWindow::Open(const OptionsView& game, OptionsTarget& target, Core::PixelSize screen)
{
    if (m_host == nullptr || m_shown != nullptr || m_asked != nullptr)
        return;
    m_target = &target;
    OptionsView start = game;
    if (m_settings != nullptr)
        m_settings->Fill(start);
    else
        start.resolution = 0;
    Show(start, start, screen);
}

void OptionsPanelWindow::Show(const OptionsView& start, const OptionsView& showing, Core::PixelSize screen)
{
    const std::vector<Platform::Resolution> sizes =
        m_settings != nullptr ? m_settings->Sizes() : std::vector{Platform::Resolution{screen.width, screen.height}};
    auto shown = std::make_unique<Shown>(start, showing, sizes, screen, *m_target, m_log);
    const auto window = m_host->Open(OptionsWindowName, shown->model);
    if (!window.HasValue())
    {
        m_log.Error("las opciones no abren: {}", window.Error());
        return;
    }
    shown->window = window.Value();
    m_host->Place(shown->window, HudOf(screen));
    m_shown = std::move(shown);
}

bool OptionsPanelWindow::IsOpen() const
{
    return m_shown != nullptr || m_asked != nullptr;
}

bool OptionsPanelWindow::IsAsking() const
{
    return m_asked != nullptr;
}

const OptionsView* OptionsPanelWindow::View() const
{
    return m_shown != nullptr ? &m_shown->panel.View() : nullptr;
}

bool OptionsPanelWindow::Step(Core::PixelSize screen, Core::Duration elapsed)
{
    if (m_asked != nullptr)
        return StepTheQuestion(screen, elapsed);
    return m_shown != nullptr && StepThePanel(screen);
}

bool OptionsPanelWindow::StepThePanel(Core::PixelSize screen)
{
    if (screen != m_shown->screen)
    {
        const OptionsView start = m_shown->start;
        const OptionsView now = m_shown->panel.View();
        ClosePanel();
        Show(start, now, screen);
        if (m_shown == nullptr)
            return false;
    }
    const OptionsOutcome outcome = m_shown->panel.Step();
    if (!outcome.closed)
        return false;
    Save(outcome);
    const OptionsView accepted = m_shown->panel.View();
    ClosePanel();
    if (outcome.screen.has_value())
        Ask(*outcome.screen, accepted, screen);
    return true;
}

void OptionsPanelWindow::Close()
{
    if (m_asked != nullptr)
        AnswerForThePlayer(KeepAnswer::Reverted);
    ClosePanel();
}

void OptionsPanelWindow::ClosePanel()
{
    if (m_shown == nullptr)
        return;
    m_host->Close(m_shown->window);
    m_shown.reset();
}

bool OptionsPanelWindow::Escape()
{
    if (m_asked != nullptr)
    {
        AnswerForThePlayer(KeepAnswer::Reverted);
        return true;
    }
    if (m_shown == nullptr || m_shown->panel.CloseList())
        return false;
    ClosePanel();
    return true;
}

bool OptionsPanelWindow::Enter()
{
    if (m_asked == nullptr)
        return false;
    AnswerForThePlayer(KeepAnswer::Kept);
    return true;
}

// Until the player keeps a new screen, the settings keep the one the panel opened on, for the next Fill.
void OptionsPanelWindow::Save(const OptionsOutcome& outcome)
{
    if (!outcome.saved.empty() && m_settings != nullptr)
    {
        OptionsView view = m_shown->panel.View();
        if (outcome.screen.has_value())
        {
            view.resolution = m_shown->start.resolution;
            view.displayMode = m_shown->start.displayMode;
        }
        m_settings->Save(view, outcome.saved);
    }
    if (outcome.restartNeeded)
        m_log.Info("opciones: lo guardado se aplica al reiniciar el juego");
}

// The window already has the new screen: a question that cannot be asked gives it back, as one nobody answers.
void OptionsPanelWindow::Ask(const ScreenChange& change, const OptionsView& accepted, Core::PixelSize screen)
{
    auto asked = std::make_unique<Asked>(change, accepted, screen, *m_target, m_log);
    const auto window = m_host->Open(KeepWindowName, asked->model);
    if (!window.HasValue())
    {
        m_log.Error("la pregunta por la pantalla nueva no abre: {}", window.Error());
        asked->question.Revert();
        return;
    }
    asked->window = window.Value();
    m_host->Place(asked->window, HudOf(screen));
    m_asked = std::move(asked);
}

bool OptionsPanelWindow::StepTheQuestion(Core::PixelSize screen, Core::Duration elapsed)
{
    if (screen != m_asked->screen)
    {
        m_asked->screen = screen;
        m_host->Place(m_asked->window, HudOf(screen));
    }
    const KeepAnswer answer = m_asked->question.Step(elapsed);
    if (answer == KeepAnswer::Waiting)
        return false;
    CloseTheQuestion(answer);
    return answer != KeepAnswer::RanOut;
}

void OptionsPanelWindow::AnswerForThePlayer(KeepAnswer answer)
{
    if (answer == KeepAnswer::Kept)
        m_asked->question.Keep();
    else
        m_asked->question.Revert();
    CloseTheQuestion(answer);
}

void OptionsPanelWindow::CloseTheQuestion(KeepAnswer answer)
{
    if (answer == KeepAnswer::Kept && m_settings != nullptr)
        m_settings->Save(m_asked->kept, m_asked->saved);
    m_host->Close(m_asked->window);
    m_asked.reset();
}

void OptionsPanelWindow::Render(Render::GuiDrawList& list, Core::PixelSize screen)
{
    if (m_shown != nullptr)
        m_host->Render(m_shown->window, HudOf(screen), list);
    if (m_asked != nullptr)
        m_host->Render(m_asked->window, HudOf(screen), list);
}
} // namespace Client::GameGui
