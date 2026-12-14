#include "Gui/OptionsPanelWindow.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/ClientSettings.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"

#include <algorithm>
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

Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

// `changes` into `unsaved`, a key changed again taking its new value where it was.
void Keep(std::vector<SettingChange>& unsaved, std::span<const SettingChange> changes)
{
    for (const SettingChange& change : changes)
    {
        const auto same = std::ranges::find_if(unsaved, [&change](const SettingChange& kept)
                                               { return kept.section == change.section && kept.key == change.key; });
        if (same != unsaved.end())
            same->value = change.value;
        else
            unsaved.push_back(change);
    }
}
} // namespace

// The model first: the panel binds into it, and both outlive the window. A slider sets its field on every step it is
// dragged: what the steps saved waits here until the panel closes, so the config is written once.
struct OptionsPanelWindow::Shown
{
    Shown(const OptionsView& start, std::span<const Platform::Resolution> sizes, Core::PixelSize size,
          OptionsTarget& target, Core::Log& log)
        : panel(model, start, sizes, size, target, log), screen(size)
    {
    }

    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsPanel panel;
    Core::PixelSize screen;
    Gui::WindowId window{};
    std::vector<SettingChange> unsaved;
    bool restartNeeded = false;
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
    if (m_host == nullptr || m_shown != nullptr)
        return;
    m_target = &target;
    OptionsView start = game;
    if (m_settings != nullptr)
        m_settings->Fill(start);
    else
        start.resolution = 0;
    Show(start, screen);
}

void OptionsPanelWindow::Show(const OptionsView& start, Core::PixelSize screen)
{
    const std::vector<Platform::Resolution> sizes =
        m_settings != nullptr ? m_settings->Sizes() : std::vector{Platform::Resolution{screen.width, screen.height}};
    auto shown = std::make_unique<Shown>(start, sizes, screen, *m_target, m_log);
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
    return m_shown != nullptr;
}

const OptionsView* OptionsPanelWindow::View() const
{
    return m_shown != nullptr ? &m_shown->panel.View() : nullptr;
}

bool OptionsPanelWindow::Step(Core::PixelSize screen)
{
    if (m_shown == nullptr)
        return false;
    if (screen != m_shown->screen)
    {
        const OptionsView now = m_shown->panel.View();
        Close();
        Show(now, screen);
        if (m_shown == nullptr)
            return false;
    }
    const OptionsOutcome outcome = m_shown->panel.Step();
    Keep(m_shown->unsaved, outcome.saved);
    m_shown->restartNeeded = m_shown->restartNeeded || outcome.restartNeeded;
    if (outcome.closed)
        Close();
    return outcome.closed;
}

void OptionsPanelWindow::Close()
{
    if (m_shown == nullptr)
        return;
    Save(*m_shown);
    m_host->Close(m_shown->window);
    m_shown.reset();
}

bool OptionsPanelWindow::Escape()
{
    if (m_shown == nullptr || m_shown->panel.CloseList())
        return false;
    Close();
    return true;
}

void OptionsPanelWindow::Save(const Shown& shown)
{
    if (!shown.unsaved.empty() && m_settings != nullptr)
        m_settings->Save(shown.panel.View(), shown.unsaved);
    if (shown.restartNeeded)
        m_log.Info("opciones: lo guardado se aplica al reiniciar el juego");
}

void OptionsPanelWindow::Render(Render::GuiDrawList& list, Core::PixelSize screen)
{
    if (m_shown != nullptr)
        m_host->Render(m_shown->window, HudOf(screen), list);
}
} // namespace Client::GameGui
