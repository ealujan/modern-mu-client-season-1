#include "App/CommandLineValues.h"

#include "App/CommandLine.h"
#include "App/CommandLineSystem.h"
#include "App/Config.h"
#include "App/SkinBuild.h"
#include "Kernel/LoopTiming.h"
#include "Math/X87Trigonometry.h"
#include "FrontEnd/ServerAddress.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Render/InterfaceScale.h"
#include "Render/RenderScale.h"
#include "Render/RendererChoice.h"
#include "Core/Expected.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
using Client::App::CommandLine;
using Client::App::OptionTexts;
using Client::App::ServerTexts;
using Client::Core::Unexpected;
using Client::FrontEnd::ServerAddress;
using Client::Platform::Resolution;
using Client::Platform::VSyncMode;
namespace OptionNames = Client::App::OptionNames;

// A positive integer, with no sign and nothing after it: from_chars already rejects "-1", "+5" and the overflow.
std::optional<std::uint64_t> ParsePositive(std::string_view text)
{
    std::uint64_t value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    if (error != std::errc() || end != last || value == 0)
    {
        return std::nullopt;
    }
    return value;
}

// 0, or MinFpsLimit to MaxFpsLimit (IsValidMaxFps), with no sign and nothing after it.
std::optional<int> ParseMaxFps(std::string_view text)
{
    unsigned value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    // More than MaxFpsLimit stops before the cast: it need not fit in an int.
    if (error != std::errc() || end != last || value > static_cast<unsigned>(Client::Kernel::MaxFpsLimit) ||
        !Client::Kernel::IsValidMaxFps(static_cast<int>(value)))
    {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

// MinRenderScalePercent to MaxRenderScalePercent, with no sign and nothing after it.
std::optional<int> ParseRenderScale(std::string_view text)
{
    unsigned value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    if (error != std::errc() || end != last || value > static_cast<unsigned>(Client::Render::MaxRenderScalePercent) ||
        !Client::Render::IsValidRenderScale(static_cast<int>(value)))
    {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

// MinSharpnessPercent to MaxSharpnessPercent, with no sign and nothing after it.
std::optional<int> ParseSharpness(std::string_view text)
{
    unsigned value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    if (error != std::errc() || end != last || value > static_cast<unsigned>(Client::Render::MaxSharpnessPercent))
    {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

// MinInterfaceScalePercent to MaxInterfaceScalePercent, with no sign and nothing after it.
std::optional<int> ParseInterfaceScale(std::string_view text)
{
    unsigned value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    if (error != std::errc() || end != last ||
        value > static_cast<unsigned>(Client::Render::MaxInterfaceScalePercent) ||
        !Client::Render::IsValidInterfaceScale(static_cast<int>(value)))
    {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

// 1 to MaxWindowSize, with no sign and nothing after it.
std::optional<int> ParseWindowSide(std::string_view text)
{
    int value = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, value);
    if (error != std::errc() || end != last || value <= 0 || value > Client::App::MaxWindowSize)
    {
        return std::nullopt;
    }
    return value;
}

// The × sign in UTF-8, as the arguments come.
constexpr std::string_view TimesSign = "\xC3\x97";
constexpr std::string_view LetterX = "x";

// WxH, with an x or the × sign between the two sides.
std::optional<Resolution> ParseResolution(std::string_view text)
{
    for (const std::string_view separator : {LetterX, TimesSign})
    {
        const std::size_t at = text.find(separator);
        if (at == std::string_view::npos)
        {
            continue;
        }
        const auto width = ParseWindowSide(text.substr(0, at));
        const auto height = ParseWindowSide(text.substr(at + separator.size()));
        if (width && height)
        {
            return Resolution{*width, *height};
        }
    }
    return std::nullopt;
}

std::optional<Client::Math::TrigonometrySource> ParseTrigonometry(std::string_view text)
{
    if (text == "model")
    {
        return Client::Math::TrigonometrySource::Model;
    }
    if (text == "x87")
    {
        return Client::Math::TrigonometrySource::X87;
    }
    return std::nullopt;
}

std::optional<VSyncMode> ParseVSync(std::string_view text)
{
    if (text == "on")
    {
        return VSyncMode::On;
    }
    if (text == "adaptive")
    {
        return VSyncMode::Adaptive;
    }
    if (text == "off")
    {
        return VSyncMode::Off;
    }
    return std::nullopt;
}

// Each Read* below fills what it reads and returns the usage error's line, if any.
template <typename Value>
std::optional<std::string> ReadValue(std::string_view option, const std::optional<std::string>& text,
                                     std::optional<Value> (*parse)(std::string_view), std::string_view expected,
                                     std::optional<Value>& value)
{
    if (!text)
    {
        return std::nullopt;
    }
    value = parse(*text);
    if (!value)
    {
        return std::format("{} needs {}, not \"{}\"", option, expected, *text);
    }
    return std::nullopt;
}

std::optional<std::string> ReadTiming(const OptionTexts& texts, CommandLine& commandLine)
{
    if (auto error = ReadValue(OptionNames::Frames, texts.frames, ParsePositive, "a number greater than 0",
                               commandLine.maxFrames))
    {
        return error;
    }
    const std::string resolution = std::format("a size like 1920x1080, each side 1 to {}", Client::App::MaxWindowSize);
    if (auto error =
            ReadValue(OptionNames::Resolution, texts.resolution, ParseResolution, resolution, commandLine.resolution))
    {
        return error;
    }
    if (auto error = ReadValue(OptionNames::DisplayMode, texts.displayMode, Client::Platform::ParseDisplayMode,
                               "windowed, borderless or fullscreen", commandLine.displayMode))
    {
        return error;
    }
    if (auto error = ReadValue(OptionNames::VSync, texts.vsync, ParseVSync, "on, adaptive or off", commandLine.vsync))
    {
        return error;
    }
    if (auto error = ReadValue(OptionNames::Renderer, texts.renderer, Client::Render::ParseRendererKind,
                               "opengl, gpu or auto", commandLine.renderer))
    {
        return error;
    }
    const std::string maxFps =
        std::format("0 or a number from {} to {}", Client::Kernel::MinFpsLimit, Client::Kernel::MaxFpsLimit);
    return ReadValue(OptionNames::MaxFps, texts.maxFps, ParseMaxFps, maxFps, commandLine.maxFps);
}

// Its own message, which does not repeat the bytes that are not UTF-8.
std::optional<std::string> ReadPath(std::string_view option, const std::optional<std::string>& text,
                                    std::optional<std::filesystem::path>& path)
{
    if (!text)
    {
        return std::nullopt;
    }
    path = Client::App::PathFromArgument(*text);
    if (!path)
    {
        return std::format("{} needs a path in UTF-8", option);
    }
    return std::nullopt;
}

// A folder's name, not a path: "skins/<name>" stays a folder of the skins.
std::optional<std::string> ParseSkinName(std::string_view text)
{
    const bool path = text.empty() || text == "." || text.find_first_of("/\\") != std::string_view::npos ||
                      text.find("..") != std::string_view::npos;
    return path ? std::nullopt : std::optional<std::string>(text);
}

// --skin names a folder of the skins, which only a development build reads.
std::optional<std::string> ReadSkin(const std::optional<std::string>& text, std::optional<std::string>& skin)
{
    if (text && !Client::App::SkinFolderBuild)
    {
        return std::format(
            "{} reads a skin's folder, and this build carries its skins inside it (MU_SKIN_FOLDER is off)",
            OptionNames::Skin);
    }
    return ReadValue(OptionNames::Skin, text, ParseSkinName, R"(a skin's folder name, without /, \ or ..)", skin);
}

std::optional<ServerTexts> OptionServer(const OptionTexts& texts)
{
    if (!texts.host && !texts.port)
    {
        return std::nullopt;
    }
    return ServerTexts{.hostName = std::string(OptionNames::Host),
                       .host = texts.host,
                       .portName = std::string(OptionNames::Port),
                       .port = texts.port};
}

// A half server is a mistake of whoever starts the client: the config does not complete it.
Client::Core::Expected<ServerAddress, std::string> ReadServer(const ServerTexts& texts)
{
    if (!texts.port)
    {
        return Unexpected(std::format("{} needs {}", texts.hostName, texts.portName));
    }
    if (!texts.host)
    {
        return Unexpected(std::format("{} needs {}", texts.portName, texts.hostName));
    }
    auto host = Client::FrontEnd::ParseHost(*texts.host);
    if (!host.HasValue())
    {
        return Unexpected(std::format("{}: {}", texts.hostName, host.Error()));
    }
    const auto port = Client::FrontEnd::ParsePort(*texts.port);
    if (!port.HasValue())
    {
        return Unexpected(std::format("{}: {}", texts.portName, port.Error()));
    }
    return ServerAddress{std::move(host).Value(), port.Value()};
}
} // namespace

namespace Client::App
{
std::optional<std::string> ReadOptions(const OptionTexts& texts, CommandLine& commandLine)
{
    commandLine.stats = texts.stats;
    if (texts.auditGui && !Client::App::SkinFolderBuild)
    {
        return std::format("{} is a development build's tool, and this build has MU_SKIN_FOLDER off",
                           OptionNames::AuditGui);
    }
    commandLine.auditGui = texts.auditGui;
    commandLine.autoLogin = texts.autoLogin;
    commandLine.autoEnter = texts.autoEnter;
    if (auto error = ReadTiming(texts, commandLine))
    {
        return error;
    }
    if (auto error = ReadValue(OptionNames::Trigonometry, texts.trigonometry, ParseTrigonometry, "x87 or model",
                               commandLine.trigonometry))
    {
        return error;
    }
    const std::string renderScale = std::format("a number from {} to {}", Client::Render::MinRenderScalePercent,
                                                Client::Render::MaxRenderScalePercent);
    if (auto error = ReadValue(OptionNames::RenderScale, texts.renderScale, ParseRenderScale, renderScale,
                               commandLine.renderScale))
    {
        return error;
    }
    const std::string sharpness =
        std::format("a number from {} to {}", Client::Render::MinSharpnessPercent, Client::Render::MaxSharpnessPercent);
    if (auto error =
            ReadValue(OptionNames::Sharpness, texts.sharpness, ParseSharpness, sharpness, commandLine.sharpness))
    {
        return error;
    }
    const std::string interfaceScale = std::format("a number from {} to {}", Client::Render::MinInterfaceScalePercent,
                                                   Client::Render::MaxInterfaceScalePercent);
    if (auto error = ReadValue(OptionNames::InterfaceScale, texts.interfaceScale, ParseInterfaceScale, interfaceScale,
                               commandLine.interfaceScale))
    {
        return error;
    }
    if (auto error = ReadSkin(texts.skin, commandLine.skin))
    {
        return error;
    }
    if (auto error = ReadPath(OptionNames::Config, texts.configPath, commandLine.configPath))
    {
        return error;
    }
    return ReadPath(OptionNames::Data, texts.dataPath, commandLine.dataPath);
}

std::optional<std::string> ReadConnect(const OptionTexts& texts, const std::optional<ServerTexts>& launcher,
                                       CommandLine& commandLine)
{
    const std::optional<ServerTexts> options = OptionServer(texts);
    if (options && launcher)
    {
        return std::format("{} and {} do not go with {} and {}", launcher->hostName, launcher->portName,
                           options->hostName, options->portName);
    }
    const std::optional<ServerTexts>& server = launcher ? launcher : options;
    if (!server)
    {
        return std::nullopt;
    }
    auto address = ReadServer(*server);
    if (!address.HasValue())
    {
        return address.Error();
    }
    commandLine.connect = std::move(address).Value();
    return std::nullopt;
}
} // namespace Client::App
