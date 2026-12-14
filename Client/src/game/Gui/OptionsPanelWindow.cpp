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
        const OptionsView start = m_shown->start;
        const OptionsView now = m_shown->panel.View();
        Close();
        Show(start, now, screen);
        if (m_shown == nullptr)
            return false;
    }
    const OptionsOutcome outcome = m_shown->panel.Step();
    if (!outcome.closed)
        return false;
    Save(outcome);
    Close();
    return true;
}

void OptionsPanelWindow::Close()
{
    if (m_shown == nullptr)
        return;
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

void OptionsPanelWindow::Save(const OptionsOutcome& outcome)
{
    if (!outcome.saved.empty() && m_settings != nullptr)
        m_settings->Save(m_shown->panel.View(), outcome.saved);
    if (outcome.restartNeeded)
        m_log.Info("opciones: lo guardado se aplica al reiniciar el juego");
}

void OptionsPanelWindow::Render(Render::GuiDrawList& list, Core::PixelSize screen)
{
    if (m_shown != nullptr)
        m_host->Render(m_shown->window, HudOf(screen), list);
}
} // namespace Client::GameGui
