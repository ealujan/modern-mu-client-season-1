#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Platform/Resolution.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Core
{
class Log;
} // namespace Client::Core

// The options panel of the approved mockup, in place of the login's and the game's options windows: its view model as
// a skin's document reads it and the actions the document may send. What the old windows changed goes through the
// same functions (OptionsTarget); the rest of the settings are saved to the config, and those the game cannot change
// while it runs wait for a restart.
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
};

// The model's fields, bound by these names in this order (contracts.md). dropdown names the field whose list of choices
// is open, empty for none; resolution indexes resolutions; screen names the screen the game is on, as resolutions name
// theirs, and interfaceSizeTop is its InterfaceSizeTop: a resolution chosen here waits for a restart. displayMode is 0
// windowed, 1 borderless, 2 fullscreen; barDragons is 0 auto, 1 shown, 2 hidden (Ui::BarDragons). The panel fills
// resolutions, screen and interfaceSizeTop itself, so the caller leaves them empty.
struct OptionsView
{
    int tab = 0;
    std::string dropdown;
    int resolution = 0;
    std::vector<std::string> resolutions;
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
};

// A key of the config file, written as the config reads it: app/ turns it into its ConfigChange.
struct SettingChange
{
    std::string section;
    std::string key;
    std::string value;

    friend bool operator==(const SettingChange&, const SettingChange&) = default;
};

// What one step did. The game options the server keeps (auto attack, the notice sound, the help bar) apply at once
// and are not saved.
struct OptionsOutcome
{
    std::vector<SettingChange> saved;
    bool restartNeeded = false;
    bool closed = false;
};

// tab(n) shows tab n (OptionsTab); dropdown(field) opens the list of a field a document may set, and dropdown('')
// closes it; set(field, value) changes a setting; close() closes the panel. Each but dropdown closes the open list.
inline constexpr std::array<ActionContract, 4> OptionsActions{
    {{"tab", "n"}, {"dropdown", "field"}, {"set", "field, value"}, {"close", ""}}};

// The interface size past which the Hud no longer grows on a width × height screen: the first step from the smallest
// size whose ceiling reaches the screen's fit (115 at 1920 × 1080).
[[nodiscard]] GAME_API int InterfaceSizeTop(int width, int height);

class GAME_API OptionsPanel
{
public:
    // Binds the view's fields and the actions into `model`, which keeps pointers to them: the panel outlives every
    // window the model is open in. start.resolution indexes `sizes`; `screen` is the size the game is drawn at.
    OptionsPanel(Gui::GuiModel& model, const OptionsView& start, std::span<const Platform::Resolution> sizes,
                 Core::PixelSize screen, OptionsTarget& target, Core::Log& log);
    OptionsPanel(const OptionsPanel&) = delete;
    OptionsPanel& operator=(const OptionsPanel&) = delete;
    OptionsPanel(OptionsPanel&&) = delete;
    OptionsPanel& operator=(OptionsPanel&&) = delete;
    ~OptionsPanel() = default;

    // Takes the documents' actions in order, at the old dialog's step point. A value out of a slider's range is
    // clamped to it; any other action the panel cannot take is ignored and logged.
    [[nodiscard]] OptionsOutcome Step();

private:
    void Take(const Gui::GuiAction& action, OptionsOutcome& outcome);
    void ShowTab(const Gui::GuiValue& value);
    void ShowDropdown(const Gui::GuiValue& value);
    void CloseDropdown();
    void Set(const Gui::GuiValue& name, const Gui::GuiValue& value, OptionsOutcome& outcome);

    Gui::GuiModel& m_model;
    OptionsView m_view;
    std::vector<Platform::Resolution> m_sizes;
    OptionsTarget& m_target;
    Core::Log& m_log;
};
} // namespace Client::GameGui
