#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/OptionsPanel.h"
#include "Render/GuiDrawList.h"

#include <memory>

namespace Client::Core
{
class Log;
} // namespace Client::Core

namespace Client::Gui
{
class GuiHost;
} // namespace Client::Gui

// The options panel as the scenes show it: its model, the panel and its window in the GUI host, on the Hud canvas, in
// place of the old options windows. It does not hold the game: what its window does not take reaches the world and the
// old windows. What its Aceptar saves goes to the client's settings in one write, and a change that waits for a
// restart is logged then (R30); closed any other way (Cancelar, the X, Esc, its scene going away) it saves nothing.
namespace Client::GameGui
{
class IClientSettings;
class OptionsTarget;

class GAME_API OptionsPanelWindow
{
public:
    // Without a host it never opens. Without settings it offers only the screen's size and saves nothing. Both, and
    // `log`, outlive it.
    OptionsPanelWindow(Gui::GuiHost* host, IClientSettings* settings, Core::Log& log);
    ~OptionsPanelWindow();
    OptionsPanelWindow(const OptionsPanelWindow&) = delete;
    OptionsPanelWindow& operator=(const OptionsPanelWindow&) = delete;
    OptionsPanelWindow(OptionsPanelWindow&&) = delete;
    OptionsPanelWindow& operator=(OptionsPanelWindow&&) = delete;

    // On the Hud canvas of `screen`, laid out at once so the next input finds it, with the game's options of `game`
    // (GameOptionsView) and the client's from the settings. One already open stays as it is. `target` outlives it.
    void Open(const OptionsView& game, OptionsTarget& target, Core::PixelSize screen);
    [[nodiscard]] bool IsOpen() const;
    // What the open panel shows; nullptr while it is closed.
    [[nodiscard]] const OptionsView* View() const;
    // At the old dialog's step point: the panel's actions, what its accept() saves, and its close. On a new screen size
    // it is closed and built again on it, on the same tab, its changes still waiting. Returns whether accept() or
    // cancel() closed it in this step.
    bool Step(Core::PixelSize screen);
    // As Cancelar, when its scene goes: nothing is applied or saved. The window goes before the model and the panel it
    // reads.
    void Close();
    // Esc in the scenes: closes the open list, or with none the panel, as Close. Returns whether the panel closed.
    bool Escape();
    // Its commands into `list`, on the Hud canvas of `screen`.
    void Render(Render::GuiDrawList& list, Core::PixelSize screen);

private:
    struct Shown;

    void Show(const OptionsView& start, const OptionsView& showing, Core::PixelSize screen);
    void Save(const OptionsOutcome& outcome);

    Gui::GuiHost* m_host;
    IClientSettings* m_settings;
    Core::Log& m_log;
    OptionsTarget* m_target = nullptr;
    std::unique_ptr<Shown> m_shown;
};
} // namespace Client::GameGui
