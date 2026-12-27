#pragma once

#include "App/CommandLine.h"
#include "App/CommandLineSystem.h"

#include <optional>
#include <string>
#include <string_view>

// MuRet's rules for the values that CommandLine.cpp collects with CLI11.
namespace Client::App
{
namespace OptionNames
{
inline constexpr std::string_view Host = "--host";
inline constexpr std::string_view Port = "--port";
inline constexpr std::string_view AutoLogin = "--auto-login";
inline constexpr std::string_view AutoEnter = "--auto-enter";
inline constexpr std::string_view Config = "--config";
inline constexpr std::string_view Data = "--data";
inline constexpr std::string_view Frames = "--frames";
inline constexpr std::string_view Resolution = "--resolution";
inline constexpr std::string_view DisplayMode = "--display-mode";
inline constexpr std::string_view VSync = "--vsync";
inline constexpr std::string_view Renderer = "--renderer";
inline constexpr std::string_view MaxFps = "--max-fps";
inline constexpr std::string_view RenderScale = "--render-scale";
inline constexpr std::string_view Sharpness = "--sharpness";
inline constexpr std::string_view InterfaceScale = "--interface-scale";
inline constexpr std::string_view Stats = "--stats";
inline constexpr std::string_view Trigonometry = "--trigonometry";
inline constexpr std::string_view Skin = "--skin";
inline constexpr std::string_view AuditGui = "--audit-gui";
} // namespace OptionNames

// What CLI11 collected, as typed.
struct OptionTexts
{
    std::optional<std::string> host;
    std::optional<std::string> port;
    std::optional<std::string> configPath;
    std::optional<std::string> dataPath;
    std::optional<std::string> frames;
    std::optional<std::string> resolution;
    std::optional<std::string> displayMode;
    std::optional<std::string> vsync;
    std::optional<std::string> renderer;
    std::optional<std::string> maxFps;
    std::optional<std::string> renderScale;
    std::optional<std::string> sharpness;
    std::optional<std::string> interfaceScale;
    std::optional<std::string> trigonometry;
    std::optional<std::string> skin;
    bool autoLogin = false;
    bool autoEnter = false;
    bool stats = false;
    bool auditGui = false;
};

// Both fill commandLine with what they read and return the usage error's line, if any.
std::optional<std::string> ReadOptions(const OptionTexts& texts, CommandLine& commandLine);

// The server of --host and --port, or of the launcher's arguments (ReadSystemArguments), which do not go together.
std::optional<std::string> ReadConnect(const OptionTexts& texts, const std::optional<ServerTexts>& launcher,
                                       CommandLine& commandLine);
} // namespace Client::App
