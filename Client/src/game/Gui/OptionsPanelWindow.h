#pragma once

#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/KeepScreen.h"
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
// An Aceptar the window took a new screen from asks in its place whether to keep it (KeepScreen): kept, the screen's
// keys are saved in a second write; otherwise the screen before comes back and its keys stay as they were.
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
    // (GameOptionsView) and the client's from the settings. One already open, or the question, stays as it is.
    // `target` outlives it.
    void Open(const OptionsView& game, OptionsTarget& target, Core::PixelSize screen);
    // The panel or the question after it.
    [[nodiscard]] bool IsOpen() const;
    // Whether the question after a new screen is open: Enter answers it.
    [[nodiscard]] bool IsAsking() const;
    // What the open panel shows; nullptr while it is closed.
    [[nodiscard]] const OptionsView* View() const;
    // At the old dialog's step point, `elapsed` the game's time of a step (Kernel::StepTime::Length): the panel's
    // actions, what its accept() saves, and its close; or the question's answer and its countdown. On a new screen
    // size the panel is closed and built again on it, on the same tab, its changes still waiting. Returns whether a
    // button closed one of them in this step: accept() or cancel(), keep() or revert().
    bool Step(Core::PixelSize screen, Core::Duration elapsed);
    // As Cancelar, when its scene goes: nothing is applied or saved, and the question goes back to the screen before.
    // The window goes before the model and the panel it reads.
    void Close();
    // Esc in the scenes: goes back from the question, or closes the panel's open list, or with none the panel, as
    // Close. Returns whether one of them closed.
    bool Escape();
    // Enter in the scenes: keeps the new screen the question asks about. Returns whether it was open.
    bool Enter();
    // Its commands into `list`, on the Hud canvas of `screen`.
    void Render(Render::GuiDrawList& list, Core::PixelSize screen);

private:
    struct Shown;
    struct Asked;

    void Show(const OptionsView& start, const OptionsView& showing, Core::PixelSize screen);
    [[nodiscard]] bool StepThePanel(Core::PixelSize screen);
    void Save(const OptionsOutcome& outcome);
    void ClosePanel();
    void Ask(const ScreenChange& change, const OptionsView& accepted, Core::PixelSize screen);
    [[nodiscard]] bool StepTheQuestion(Core::PixelSize screen, Core::Duration elapsed);
    // What the scenes answer for the player: Enter, Esc, or their going away.
    void AnswerForThePlayer(KeepAnswer answer);
    void CloseTheQuestion(KeepAnswer answer);

    Gui::GuiHost* m_host;
    IClientSettings* m_settings;
    Core::Log& m_log;
    OptionsTarget* m_target = nullptr;
    std::unique_ptr<Shown> m_shown;
    std::unique_ptr<Asked> m_asked;
};
} // namespace Client::GameGui
