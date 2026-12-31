#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Platform/Resolution.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Core
{
class Log;
} // namespace Client::Core

// The options panel of the approved mockup, in place of the login's and the game's options windows: its view model as
// a skin's document reads it and the actions the document may send. What the player changes there only shows until
// Aceptar applies it: what the old windows changed through the same functions (OptionsTarget), the rest saved to the
// config too. The screen changes while the game runs, unless the window refuses it; only sounds or music turned on
// when the game started without them wait for a restart.
namespace Client::GameGui
{
class OptionsTarget;

inline constexpr std::string_view OptionsModelName = "options";

enum class OptionsTab : std::uint8_t
{
    Pantalla,
    Graficos,
    Sonido,
    Juego,
    Experimental,
};

// The model's fields, bound by these names in this order (contracts.md). dropdown names the field whose list of choices
// is open, empty for none; resolution indexes resolutions; an open list of them shows resolutionsShown at most, the
// rows its document gave when it opened it, from resolutionsFirst. screen names the screen the game is on, as
// resolutions name theirs, and interfaceSizeTop is its InterfaceSizeTop: a resolution chosen here waits for Aceptar.
// displayMode is 0 windowed, 1 borderless, 2 fullscreen; barDragons is 0 auto, 1 shown, 2 hidden (Ui::BarDragons).
// language indexes languages, the names of GameGui::Languages. modernGraphics turns the eight after it on or off
// (ModernGraphics.h), and modernGraphicsReady is false while the renderer cannot draw them: turned on, they wait for
// the next start, which opens one that can. restartNeeded is true while they, the sounds or the music the panel changed
// would wait for the next start (its target's TakesModernGraphicsNow, TakesSoundsNow and TakesMusicNow): the line shows
// before Aceptar, where the player decides, and the log records an accepted wait (OptionsPanelWindow, R30). The panel
// fills resolutions, resolutionsFirst, resolutionsShown, screen, interfaceSizeTop, languages, modernGraphicsReady and
// restartNeeded itself, so the caller leaves them out.
struct OptionsView
{
    int tab = 0;
    std::string dropdown;
    int resolution = 0;
    std::vector<std::string> resolutions;
    int resolutionsFirst = 0;
    int resolutionsShown = 0;
    int displayMode = 0;
    int interfaceSize = 100;
    std::string screen;
    int interfaceSizeTop = 0;
    bool vsync = true;
    int fpsLimit = 0;
    int renderScale = 100;
    int sharpness = 0;
    int itemGlow = 4;
    int volume = 5;
    bool sounds = true;
    bool music = true;
    bool noticeSound = false;
    bool autoAttack = true;
    bool helpBar = true;
    int barDragons = 0;
    int language = 0;
    std::vector<std::string> languages;
    bool modernGraphics = false;
    bool smoothEdges = true;
    bool sharpTextures = true;
    bool lightGlow = true;
    bool realShadows = true;
    bool detailedLight = true;
    bool contactShadows = true;
    bool softEffects = true;
    bool mapColors = true;
    bool modernGraphicsReady = false;
    bool restartNeeded = false;
};

// A key of the config file, written as the config reads it: app/ turns it into its ConfigChange.
struct SettingChange
{
    std::string section;
    std::string key;
    std::string value;

    friend bool operator==(const SettingChange&, const SettingChange&) = default;
};

// The window accept() changed while the game runs: its size and display mode (as OptionsView's) before and after, and
// the config keys of the screen after, its size and its mode together, held from OptionsOutcome::saved until the player
// keeps it.
struct ScreenChange
{
    Platform::Resolution before;
    Platform::Resolution after;
    int beforeMode = 0;
    int afterMode = 0;
    std::vector<SettingChange> saved;

    friend bool operator==(const ScreenChange&, const ScreenChange&) = default;
};

// What one step did: an accept() saves each changed key once. The game options the server keeps (auto attack, the
// notice sound, the help bar) are applied and not saved.
struct OptionsOutcome
{
    std::vector<SettingChange> saved;
    bool restartNeeded = false;
    bool closed = false;
    // When accept() changed the resolution or the display mode and the window's size or mode changed with them.
    std::optional<ScreenChange> screen;
};

// tab(n) shows tab n (OptionsTab); dropdown(field) opens the list of a field a document may set, and dropdown('')
// closes it; dropdown('resolution', rows) gives the list of resolutions room for that many rows, a whole number above
// 0 (without it, or with any other, it shows them all), and it opens showing the chosen one; scroll(rows) moves the
// resolutions a list shows, down for a positive number, and a fraction waits until it adds up to a row; set(field,
// value) changes what a setting shows; accept() applies every setting that changed and closes the panel; cancel()
// closes it, the changes dropped. Each but dropdown and scroll closes the open list.
inline constexpr std::array<ActionContract, 6> OptionsActions{{{"tab", "n"},
                                                               {"dropdown", "field[, rows]"},
                                                               {"scroll", "rows"},
                                                               {"set", "field, value"},
                                                               {"accept", ""},
                                                               {"cancel", ""}}};

// A size as the panel names it among the resolutions: "1920 x 1080".
[[nodiscard]] GAME_API std::string ResolutionName(Platform::Resolution size);

// The interface size past which the Hud no longer grows on a width × height screen: the first step from the smallest
// size whose ceiling reaches the screen's fit (115 at 1920 × 1080).
[[nodiscard]] GAME_API int InterfaceSizeTop(int width, int height);

class GAME_API OptionsPanel
{
public:
    // Binds the view's fields and the actions into `model`, which keeps pointers to them: the panel outlives every
    // window the model is open in. start.resolution indexes `sizes`; `screen` is the size the game is drawn at. It
    // shows `shown`: `start` on a first opening, or what the panel before it showed when built again on a new screen
    // size (its changes still wait for accept()).
    OptionsPanel(Gui::GuiModel& model, const OptionsView& start, const OptionsView& shown,
                 std::span<const Platform::Resolution> sizes, Core::PixelSize screen, OptionsTarget& target,
                 Core::Log& log);
    OptionsPanel(const OptionsPanel&) = delete;
    OptionsPanel& operator=(const OptionsPanel&) = delete;
    OptionsPanel(OptionsPanel&&) = delete;
    OptionsPanel& operator=(OptionsPanel&&) = delete;
    ~OptionsPanel() = default;

    // Takes the documents' actions in order, at the old dialog's step point. A value out of a slider's range is
    // clamped to it; any other action the panel cannot take is ignored and logged.
    [[nodiscard]] OptionsOutcome Step();
    // What it shows now, the tab and the open list too.
    [[nodiscard]] const OptionsView& View() const;
    // Closes the open list, as Esc does in the scenes. Returns whether one was open.
    [[nodiscard]] bool CloseList();

private:
    void Take(const Gui::GuiAction& action, OptionsOutcome& outcome);
    void ShowTab(const Gui::GuiValue& value);
    // `rows` is null when the document gave no count.
    void ShowDropdown(const Gui::GuiValue& value, const Gui::GuiValue* rows);
    void ShowResolutions(const Gui::GuiValue* rows);
    void CloseDropdown();
    void Scroll(const Gui::GuiValue& rows);
    void ShowResolutionsFrom(int first);
    void Set(const Gui::GuiValue& name, const Gui::GuiValue& value);
    void Accept(OptionsOutcome& outcome);
    void DropTheRefusedScreen();
    void Cancel(OptionsOutcome& outcome);
    void ShowRestart();

    Gui::GuiModel& m_model;
    // What the settings were when it opened, or when accept() last applied them.
    OptionsView m_start;
    OptionsView m_view;
    std::vector<Platform::Resolution> m_sizes;
    OptionsTarget& m_target;
    Core::Log& m_log;
    // What scroll() moved short of a whole row, never toward rows past an end of the list.
    float m_scrolled = 0.0f;
};
} // namespace Client::GameGui
