#pragma once

#include "Gui/ClientSettings.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"

#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
// The window takes a new screen at once, as app/'s will: each screen and each save written down. 640 x 480 first.
class LiveScreenSettings final : public GameGui::IClientSettings
{
public:
    [[nodiscard]] std::vector<Platform::Resolution> Sizes() const override
    {
        return {{640, 480}, {800, 600}, {1024, 768}};
    }
    void Fill(GameGui::OptionsView& view) const override
    {
        view.resolution = 0;
    }
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override {}
    bool SetModernGraphics(const GameGui::ModernGraphics& /*graphics*/) override
    {
        return true;
    }
    bool SetSounds(bool /*on*/) override
    {
        return true;
    }
    bool SetMusic(bool /*on*/) override
    {
        return true;
    }
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return true;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return true;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return true;
    }
    GameGui::ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override
    {
        screens.push_back(std::format("{} x {}, {}", size.width, size.height, displayMode));
        return GameGui::ScreenAnswer::Changed;
    }
    void SetInterfaceSize(int /*percent*/) override {}
    void SetLanguage(int language) override
    {
        languages.push_back(language);
    }
    void Save(const GameGui::OptionsView& /*view*/, std::span<const GameGui::SettingChange> changes) override
    {
        saves.emplace_back(changes.begin(), changes.end());
    }

    // Each SetScreen, as "width x height, mode".
    std::vector<std::string> screens;
    std::vector<std::vector<GameGui::SettingChange>> saves;
    // Each SetLanguage.
    std::vector<int> languages;
};

constexpr std::string_view NewScreen = "800 x 600, 0";
constexpr std::string_view ScreenBefore = "640 x 480, 0";
} // namespace Client::Tests
