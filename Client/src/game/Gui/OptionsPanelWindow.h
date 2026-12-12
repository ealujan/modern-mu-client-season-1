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
// old windows. What it saves goes to the client's settings when it closes, its scene going away with it open too; a
// change that waits for a restart is logged then, as the panel's own line said while it was open (R30).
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
    // At the old dialog's step point: the panel's actions, what they save and its close. On a new screen size it is
    // closed and built again on it, on the same tab. Returns whether its close (close()) closed it in this step.
    bool Step(Core::PixelSize screen);
    // Saves what its steps changed, each key with its last value, then the window goes before the model and the panel
    // it reads.
    void Close();
    // Esc in the scenes: closes the open list, or with none the panel, as Close. Returns whether the panel closed.
    bool Escape();
    // Its commands into `list`, on the Hud canvas of `screen`.
    void Render(Render::GuiDrawList& list, Core::PixelSize screen);

private:
    struct Shown;

    void Show(const OptionsView& start, Core::PixelSize screen);
    void Save(const Shown& shown);

    Gui::GuiHost* m_host;
    IClientSettings* m_settings;
    Core::Log& m_log;
    OptionsTarget* m_target = nullptr;
    std::unique_ptr<Shown> m_shown;
};
} // namespace Client::GameGui
