#include "App/Config.h"

#include "App/CommandLine.h"
#include "App/ConfigError.h"
#include "App/ConfigLines.h"
#include "Audio/Volumes.h"
#include "Diagnostics/CrashReporter.h"
#include "Gui/Languages.h"
#include "Gui/OptionsSettings.h"
#include "Kernel/LoopTiming.h"
#include "Math/X87Trigonometry.h"
#include "Platform/DisplayMode.h"
#include "Ui/BarDragons.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ServerAddress.h"
#include "Platform/VSyncMode.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Render/InterfaceScale.h"
#include "Render/RenderScale.h"
#include "Render/RendererChoice.h"
#include "Render/SceneEffects.h"
#include "Core/Ascii.h"
#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Core/TextCodec.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace Client::App
{
using Core::EqualsIgnoringAsciiCase;
using Core::Unexpected;

namespace
{
// Notepad puts it at the start when it saves as UTF-8.
constexpr std::string_view Utf8Bom = "\xEF\xBB\xBF";

enum class Key : std::uint8_t
{
    DataPath,
    DataTextEncoding,
    ServerHost,
    ServerPort,
    ServerVersion,
    ServerSerial,
    ServerTextEncoding,
    VideoWidth,
    VideoHeight,
    VideoDisplayMode,
    VideoVSync,
    VideoRenderer,
    VideoGpuDriver,
    VideoBarDragons,
    VideoMaxFps,
    VideoRenderScale,
    VideoSharpness,
    VideoInterfaceScale,
    VideoItemGlow,
    VideoFontFile,
    VideoBoldFontFile,
    AudioSoundOnOff,
    AudioMusicOnOff,
    AudioVolume,
    AudioMasterVolume,
    AudioMusicVolume,
    AudioAmbienceVolume,
    AudioInterfaceVolume,
    InterfaceLanguage,
    LoginId,
    LogPath,
    MathTrigonometry,
    DiagnosticsCrashReports,
    DiagnosticsCrashUploadUrl,
    ExperimentalModernGraphics,
    ExperimentalEffect,
};

struct KnownKey
{
    std::string_view section;
    std::string_view name;
    Key key;
    // ExperimentalEffect's.
    bool Render::SceneEffects::*effect = nullptr;
};

constexpr std::array KnownKeys = {
    KnownKey{"Data", "Path", Key::DataPath},
    KnownKey{"Data", "TextEncoding", Key::DataTextEncoding},
    KnownKey{"Server", "Host", Key::ServerHost},
    KnownKey{"Server", "Port", Key::ServerPort},
    KnownKey{"Server", "Version", Key::ServerVersion},
    KnownKey{"Server", "Serial", Key::ServerSerial},
    KnownKey{"Server", "TextEncoding", Key::ServerTextEncoding},
    KnownKey{"Video", "Width", Key::VideoWidth},
    KnownKey{"Video", "Height", Key::VideoHeight},
    KnownKey{"Video", "DisplayMode", Key::VideoDisplayMode},
    KnownKey{"Video", "VSync", Key::VideoVSync},
    KnownKey{"Video", "Renderer", Key::VideoRenderer},
    KnownKey{"Video", "GpuDriver", Key::VideoGpuDriver},
    KnownKey{"Video", "BarDragons", Key::VideoBarDragons},
    KnownKey{"Video", "MaxFps", Key::VideoMaxFps},
    KnownKey{"Video", "RenderScale", Key::VideoRenderScale},
    KnownKey{"Video", "Sharpness", Key::VideoSharpness},
    KnownKey{"Video", "InterfaceScale", Key::VideoInterfaceScale},
    KnownKey{"Video", "ItemGlow", Key::VideoItemGlow},
    KnownKey{"Video", "FontFile", Key::VideoFontFile},
    KnownKey{"Video", "BoldFontFile", Key::VideoBoldFontFile},
    KnownKey{"Audio", "SoundOnOff", Key::AudioSoundOnOff},
    KnownKey{"Audio", "MusicOnOff", Key::AudioMusicOnOff},
    KnownKey{"Audio", "Volume", Key::AudioVolume},
    KnownKey{"Audio", "MasterVolume", Key::AudioMasterVolume},
    KnownKey{"Audio", "MusicVolume", Key::AudioMusicVolume},
    KnownKey{"Audio", "AmbienceVolume", Key::AudioAmbienceVolume},
    KnownKey{"Audio", "InterfaceVolume", Key::AudioInterfaceVolume},
    KnownKey{"Interface", "Language", Key::InterfaceLanguage},
    KnownKey{"Login", "ID", Key::LoginId},
    KnownKey{"Log", "Path", Key::LogPath},
    KnownKey{"Math", "Trigonometry", Key::MathTrigonometry},
    KnownKey{"Diagnostics", "CrashReports", Key::DiagnosticsCrashReports},
    KnownKey{"Diagnostics", "CrashUploadUrl", Key::DiagnosticsCrashUploadUrl},
    KnownKey{"Experimental", "ModernGraphics", Key::ExperimentalModernGraphics},
    KnownKey{"Experimental", "SmoothEdges", Key::ExperimentalEffect, &Render::SceneEffects::edges},
    KnownKey{"Experimental", "SharpTextures", Key::ExperimentalEffect, &Render::SceneEffects::filtering},
    KnownKey{"Experimental", "LightGlow", Key::ExperimentalEffect, &Render::SceneEffects::glow},
    KnownKey{"Experimental", "RealShadows", Key::ExperimentalEffect, &Render::SceneEffects::shadows},
    KnownKey{"Experimental", "DetailedLight", Key::ExperimentalEffect, &Render::SceneEffects::light},
    KnownKey{"Experimental", "ContactShadows", Key::ExperimentalEffect, &Render::SceneEffects::contact},
    KnownKey{"Experimental", "SoftEffects", Key::ExperimentalEffect, &Render::SceneEffects::softness},
    KnownKey{"Experimental", "MapColors", Key::ExperimentalEffect, &Render::SceneEffects::grading},
};

bool IsVisibleAscii(char c)
{
    return c > ' ' && c <= '~';
}

// Strips a pair of surrounding double quotes, the ones Explorer's "Copy as path" adds. A lone quote stays part of
// the value.
std::string_view WithoutQuotes(std::string_view value)
{
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
    {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

bool IsKnownSection(std::string_view section)
{
    return std::ranges::any_of(KnownKeys, [section](const KnownKey& known)
                               { return EqualsIgnoringAsciiCase(known.section, section); });
}

// [Server] Obfuscation is gone: the build chooses the server's packet shape (App/MakeObfuscation.h).
bool IsRemovedObfuscationKey(std::string_view section, std::string_view name)
{
    return EqualsIgnoringAsciiCase(section, "Server") && EqualsIgnoringAsciiCase(name, "Obfuscation");
}

// [Video] Pacing is gone: the client always runs at 60 FPS (ADR 0032).
bool IsRemovedPacingKey(std::string_view section, std::string_view name)
{
    return EqualsIgnoringAsciiCase(section, "Video") && EqualsIgnoringAsciiCase(name, "Pacing");
}

std::size_t FindKey(std::string_view section, std::string_view name)
{
    const auto found = std::ranges::find_if(
        KnownKeys, [section, name](const KnownKey& known)
        { return EqualsIgnoringAsciiCase(known.section, section) && EqualsIgnoringAsciiCase(known.name, name); });
    return static_cast<std::size_t>(found - KnownKeys.begin());
}

Core::Expected<int, std::string> ParseSize(std::string_view value)
{
    // As in ParsePort: the digits are checked first, for the message.
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int size = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), size);
    if (result.ec != std::errc{} || size == 0 || size > MaxWindowSize)
    {
        return Unexpected(std::format("va de 1 a {}", MaxWindowSize));
    }
    return size;
}

// As in ParseSize, the digits are checked first, for the message.
Core::Expected<int, std::string> ParseMaxFps(std::string_view value)
{
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int maxFps = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), maxFps);
    if (result.ec != std::errc{} || !Kernel::IsValidMaxFps(maxFps))
    {
        return Unexpected(std::format("va de {} a {}, o 0 (sin tope)", Kernel::MinFpsLimit, Kernel::MaxFpsLimit));
    }
    return maxFps;
}

// As in ParseSize, the digits are checked first, for the message.
Core::Expected<int, std::string> ParseRenderScale(std::string_view value)
{
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int percent = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), percent);
    if (result.ec != std::errc{} || !Render::IsValidRenderScale(percent))
    {
        return Unexpected(std::format("va de {} a {}", Render::MinRenderScalePercent, Render::MaxRenderScalePercent));
    }
    return percent;
}

Core::Expected<int, std::string> ParseSharpness(std::string_view value)
{
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int percent = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), percent);
    if (result.ec != std::errc{} || !Render::IsValidSharpness(percent))
    {
        return Unexpected(std::format("va de {} a {}", Render::MinSharpnessPercent, Render::MaxSharpnessPercent));
    }
    return percent;
}

Core::Expected<int, std::string> ParseInterfaceScale(std::string_view value)
{
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int percent = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), percent);
    if (result.ec != std::errc{} || !Render::IsValidInterfaceScale(percent))
    {
        return Unexpected(
            std::format("va de {} a {}", Render::MinInterfaceScalePercent, Render::MaxInterfaceScalePercent));
    }
    return percent;
}

// A whole number from 0 to `top`; as in ParseSize, the digits are checked first, for the message.
Core::Expected<int, std::string> ParseUpTo(std::string_view value, int top)
{
    if (!std::ranges::all_of(value, Core::IsAsciiDigit))
    {
        return Unexpected(std::string("tiene que ser un número"));
    }
    int number = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
    if (result.ec != std::errc{} || number > top)
    {
        return Unexpected(std::format("va de 0 a {}", top));
    }
    return number;
}

Core::Expected<int, std::string> ParseItemGlow(std::string_view value)
{
    return ParseUpTo(value, GameGui::GlowMax);
}

Core::Expected<int, std::string> ParseVolume(std::string_view value)
{
    return ParseUpTo(value, GameGui::VolumeMax);
}

Core::Expected<std::uint8_t, std::string> ParseVolumePercent(std::string_view value)
{
    auto percent = ParseUpTo(value, Audio::MaxVolumePercent);
    if (!percent.HasValue())
    {
        return Unexpected(std::move(percent).Error());
    }
    return static_cast<std::uint8_t>(percent.Value());
}

Core::Expected<bool, std::string> ParseOnOff(std::string_view value)
{
    if (value == "0")
    {
        return false;
    }
    if (value == "1")
    {
        return true;
    }
    return Unexpected(std::string("tiene que ser 0 o 1"));
}

Core::Expected<Platform::VSyncMode, std::string> ParseVSync(std::string_view value)
{
    if (EqualsIgnoringAsciiCase(value, "on"))
    {
        return Platform::VSyncMode::On;
    }
    if (EqualsIgnoringAsciiCase(value, "adaptive"))
    {
        return Platform::VSyncMode::Adaptive;
    }
    if (EqualsIgnoringAsciiCase(value, "off"))
    {
        return Platform::VSyncMode::Off;
    }
    return Unexpected(std::string("tiene que ser on, adaptive u off"));
}

Core::Expected<Platform::DisplayMode, std::string> ParseDisplayMode(std::string_view value)
{
    if (const auto mode = Platform::ParseDisplayMode(value))
    {
        return *mode;
    }
    return Unexpected(std::string("tiene que ser windowed, borderless o fullscreen"));
}

Core::Expected<Render::RendererKind, std::string> ParseRenderer(std::string_view value)
{
    if (const auto kind = Render::ParseRendererKind(value))
    {
        return *kind;
    }
    return Unexpected(std::string("tiene que ser opengl, gpu o auto"));
}

Core::Expected<Render::GpuDriver, std::string> ParseGpuDriver(std::string_view value)
{
    if (const auto driver = Render::ParseGpuDriver(value))
    {
        return *driver;
    }
    return Unexpected(std::string("tiene que ser auto, vulkan, direct3d12 o metal"));
}

Core::Expected<Math::TrigonometrySource, std::string> ParseTrigonometry(std::string_view value)
{
    if (EqualsIgnoringAsciiCase(value, "model"))
    {
        return Math::TrigonometrySource::Model;
    }
    if (EqualsIgnoringAsciiCase(value, "x87"))
    {
        return Math::TrigonometrySource::X87;
    }
    return Unexpected(std::string("tiene que ser model o x87"));
}

Core::Expected<Ui::BarDragons, std::string> ParseBarDragons(std::string_view value)
{
    if (EqualsIgnoringAsciiCase(value, "auto"))
    {
        return Ui::BarDragons::Auto;
    }
    if (EqualsIgnoringAsciiCase(value, "shown"))
    {
        return Ui::BarDragons::Shown;
    }
    if (EqualsIgnoringAsciiCase(value, "hidden"))
    {
        return Ui::BarDragons::Hidden;
    }
    return Unexpected(std::string("tiene que ser auto, shown o hidden"));
}

using VersionField = std::array<char, Protocol::Session::VersionSize>;
using SerialField = std::array<char, Protocol::Session::SerialSize>;

// Without the dots of the server's ClientExeVersion, which the GameServer drops too.
Core::Expected<VersionField, std::string> ParseServerVersion(std::string_view value)
{
    std::string version;
    std::ranges::copy_if(WithoutQuotes(value), std::back_inserter(version), [](char c) { return c != '.'; });
    if (version.size() != Protocol::Session::VersionSize || !std::ranges::all_of(version, IsVisibleAscii))
    {
        return Unexpected(
            std::format("it has to be {} ASCII characters, such as 10209 or 1.02.09", Protocol::Session::VersionSize));
    }
    return Protocol::Session::PaddedText<Protocol::Session::VersionSize>(version);
}

Core::Expected<SerialField, std::string> ParseServerSerial(std::string_view value)
{
    const std::string_view serial = WithoutQuotes(value);
    if (serial.empty() || serial.size() > Protocol::Session::SerialSize || !std::ranges::all_of(serial, IsVisibleAscii))
    {
        return Unexpected(
            std::format("it has to be 1 to {} ASCII characters without spaces", Protocol::Session::SerialSize));
    }
    return Protocol::Session::PaddedText<Protocol::Session::SerialSize>(serial);
}

std::string TextEncodingChoices()
{
    constexpr std::array<Core::TextEncoding, 7> encodings = {
        Core::TextEncoding::Windows1252, Core::TextEncoding::Windows1250, Core::TextEncoding::Windows1251,
        Core::TextEncoding::Windows1253, Core::TextEncoding::Windows1254, Core::TextEncoding::Windows1257,
        Core::TextEncoding::Utf8,
    };
    std::string choices;
    for (std::size_t index = 0; index < encodings.size(); ++index)
    {
        if (index > 0)
        {
            choices += index + 1 == encodings.size() ? " o " : ", ";
        }
        choices += Core::NameOf(encodings[index]);
    }
    return choices;
}

Core::Expected<Core::TextEncoding, std::string> ParseTextEncoding(std::string_view value)
{
    if (const auto encoding = Core::TextEncodingNamed(value))
    {
        return *encoding;
    }
    return Unexpected("tiene que ser " + TextEncodingChoices());
}

Core::Expected<Diagnostics::CrashReportMode, std::string> ParseCrashReports(std::string_view value)
{
    if (EqualsIgnoringAsciiCase(value, "off"))
    {
        return Diagnostics::CrashReportMode::Off;
    }
    if (EqualsIgnoringAsciiCase(value, "local"))
    {
        return Diagnostics::CrashReportMode::Local;
    }
    if (EqualsIgnoringAsciiCase(value, "send"))
    {
        return Diagnostics::CrashReportMode::Send;
    }
    return Unexpected(std::string("it has to be off, local or send"));
}

constexpr std::string_view HttpsPrefix = "https://";

// An upload goes over https only. The scheme is case-insensitive; the rest is kept as it is.
Core::Expected<std::string, std::string> ParseUploadUrl(std::string_view value)
{
    const std::string_view url = WithoutQuotes(value);
    if (url.size() <= HttpsPrefix.size() || !EqualsIgnoringAsciiCase(url.substr(0, HttpsPrefix.size()), HttpsPrefix))
    {
        return Unexpected(std::string("it has to start with https://"));
    }
    if (std::ranges::any_of(url, [](char c) { return Core::IsAsciiControl(c) || Core::IsAsciiBlank(c); }))
    {
        return Unexpected(std::string("the URL cannot have spaces or control characters"));
    }
    return std::string(url);
}

// The file is UTF-8, and path(std::string) on Windows reads the ANSI code page: a folder with a non-ASCII letter
// would come out wrong. Core::PathFromUtf8 reads it as UTF-8 and rejects text that is not.
Core::Expected<std::filesystem::path, std::string> ParsePath(std::string_view value)
{
    const std::string_view text = WithoutQuotes(value);
    if (text.empty())
    {
        return Unexpected(std::string("la ruta está vacía"));
    }
    if (std::ranges::any_of(text, Core::IsAsciiControl))
    {
        return Unexpected(std::string("la ruta no puede tener caracteres de control"));
    }
    auto path = Core::PathFromUtf8(text);
    if (!path)
    {
        return Unexpected(std::string("no es UTF-8: guardalo como UTF-8"));
    }
    return std::move(*path);
}

// The account that the login's field starts with. Whether it fits waits for the server's encoding
// (WhyTheAccountIsLong).
Core::Expected<std::string, std::string> ParseSavedAccount(std::string_view value)
{
    if (std::ranges::any_of(value, Core::IsAsciiControl))
    {
        return Unexpected(std::string("the account cannot have control characters"));
    }
    if (!Core::Encode(Core::TextEncoding::Utf8, value, value.size()).HasValue())
    {
        return Unexpected(std::string("it is not UTF-8: save the file as UTF-8"));
    }
    return std::string(value);
}

std::optional<std::filesystem::path>& PathField(ClientConfig& config, Key key)
{
    switch (key)
    {
    case Key::VideoFontFile:
        return config.fontFile;
    case Key::VideoBoldFontFile:
        return config.boldFontFile;
    case Key::LogPath:
        return config.logPath;
    default:
        return config.dataPath;
    }
}

std::uint8_t& VolumeField(ClientConfig& config, Key key)
{
    switch (key)
    {
    case Key::AudioMusicVolume:
        return config.volumes.music;
    case Key::AudioAmbienceVolume:
        return config.volumes.ambience;
    case Key::AudioInterfaceVolume:
        return config.volumes.interfaceSounds;
    default:
        return config.volumes.master;
    }
}

// Reads `value` with `parse` and hands what it read to `assign`; otherwise, why it cannot be read.
template <class Parse, class Assign>
std::optional<std::string> StoreParsed(std::string_view value, Parse parse, Assign assign)
{
    auto parsed = parse(value);
    if (!parsed.HasValue())
    {
        return parsed.Error();
    }
    assign(std::move(parsed).Value());
    return std::nullopt;
}

FrontEnd::ServerAddress& ServerOf(ClientConfig& config)
{
    if (!config.server.has_value())
    {
        config.server.emplace();
    }
    return *config.server;
}

// [Server]'s keys but the text encoding: the address and the build it accepts.
std::optional<std::string> StoreServer(ClientConfig& config, Key key, std::string_view value)
{
    switch (key)
    {
    case Key::ServerHost:
        // ParseHost accepts only ASCII, so UTF-8 needs no check here.
        return StoreParsed(WithoutQuotes(value), FrontEnd::ParseHost,
                           [&](std::string host) { ServerOf(config).host = std::move(host); });
    case Key::ServerPort:
        return StoreParsed(value, FrontEnd::ParsePort, [&](std::uint16_t port) { ServerOf(config).port = port; });
    case Key::ServerVersion:
        return StoreParsed(value, ParseServerVersion,
                           [&](const VersionField& version) { config.build.version = version; });
    case Key::ServerSerial:
        return StoreParsed(value, ParseServerSerial, [&](const SerialField& serial) { config.build.serial = serial; });
    default:
        return std::nullopt;
    }
}

// Store for the [Video] keys but the font files, which Store reads as paths.
std::optional<std::string> StoreVideo(ClientConfig& config, Key key, std::string_view value)
{
    switch (key)
    {
    case Key::VideoWidth:
    case Key::VideoHeight:
        return StoreParsed(value, ParseSize,
                           [&](int size) { (key == Key::VideoWidth ? config.width : config.height) = size; });
    case Key::VideoDisplayMode:
        return StoreParsed(value, ParseDisplayMode, [&](Platform::DisplayMode mode) { config.displayMode = mode; });
    case Key::VideoMaxFps:
        return StoreParsed(value, ParseMaxFps, [&](int maxFps) { config.maxFps = maxFps; });
    case Key::VideoRenderScale:
        return StoreParsed(value, ParseRenderScale, [&](int percent) { config.renderScale = percent; });
    case Key::VideoSharpness:
        return StoreParsed(value, ParseSharpness, [&](int percent) { config.sharpness = percent; });
    case Key::VideoInterfaceScale:
        return StoreParsed(value, ParseInterfaceScale, [&](int percent) { config.interfaceScale = percent; });
    case Key::VideoItemGlow:
        return StoreParsed(value, ParseItemGlow, [&](int glow) { config.itemGlow = glow; });
    case Key::VideoVSync:
        return StoreParsed(value, ParseVSync, [&](Platform::VSyncMode vsync) { config.vsync = vsync; });
    case Key::VideoRenderer:
        return StoreParsed(value, ParseRenderer, [&](Render::RendererKind kind) { config.renderer = kind; });
    case Key::VideoGpuDriver:
        return StoreParsed(value, ParseGpuDriver, [&](Render::GpuDriver driver) { config.gpuDriver = driver; });
    case Key::VideoBarDragons:
        return StoreParsed(value, ParseBarDragons, [&](Ui::BarDragons dragons) { config.barDragons = dragons; });
    default:
        return std::nullopt;
    }
}

// [Audio]'s keys: the effects and music switches, the effects' level and the volumes.
std::optional<std::string> StoreAudio(ClientConfig& config, Key key, std::string_view value)
{
    if (key == Key::AudioSoundOnOff || key == Key::AudioMusicOnOff)
    {
        return StoreParsed(value, ParseOnOff, [&](bool enabled)
                           { (key == Key::AudioSoundOnOff ? config.soundOnOff : config.musicOnOff) = enabled; });
    }
    if (key == Key::AudioVolume)
    {
        return StoreParsed(value, ParseVolume, [&](int volume) { config.volume = volume; });
    }
    return StoreParsed(value, ParseVolumePercent, [&](std::uint8_t percent) { VolumeField(config, key) = percent; });
}

// A language the client does not have leaves the default, with a warning: the game still starts, and its options have
// the ones there are.
void StoreLanguage(ClientConfig& config, std::string_view value)
{
    config.languageGiven = true;
    const auto known = std::ranges::find_if(GameGui::Languages, [value](const GameGui::Language& language)
                                            { return EqualsIgnoringAsciiCase(language.code, value); });
    if (known != GameGui::Languages.end())
    {
        config.language = known->code;
        return;
    }
    std::string codes;
    for (const GameGui::Language& language : GameGui::Languages)
    {
        codes += codes.empty() ? "" : ", ";
        codes += language.code;
    }
    config.language = GameGui::Languages.front().code;
    config.warnings.push_back(std::format("[Interface] Language is \"{}\", which is none of {}: the game is in {}",
                                          value, codes, config.language));
}

// [Diagnostics]'s keys: the crash reports and where they are sent.
std::optional<std::string> StoreDiagnostics(ClientConfig& config, Key key, std::string_view value)
{
    if (key == Key::DiagnosticsCrashReports)
    {
        return StoreParsed(value, ParseCrashReports,
                           [&](Diagnostics::CrashReportMode mode) { config.crashReports = mode; });
    }
    return StoreParsed(value, ParseUploadUrl, [&](std::string url) { config.crashUploadUrl = std::move(url); });
}

// Returns why the value cannot be read, if it cannot.
std::optional<std::string> Store(ClientConfig& config, const KnownKey& known, std::string_view value)
{
    const Key key = known.key;
    switch (key)
    {
    case Key::DataPath:
    case Key::VideoFontFile:
    case Key::VideoBoldFontFile:
    case Key::LogPath:
        return StoreParsed(value, ParsePath,
                           [&](std::filesystem::path path) { PathField(config, key) = std::move(path); });
    case Key::ServerHost:
    case Key::ServerPort:
    case Key::ServerVersion:
    case Key::ServerSerial:
        return StoreServer(config, key, value);
    case Key::VideoWidth:
    case Key::VideoHeight:
    case Key::VideoDisplayMode:
    case Key::VideoVSync:
    case Key::VideoRenderer:
    case Key::VideoGpuDriver:
    case Key::VideoBarDragons:
    case Key::VideoMaxFps:
    case Key::VideoRenderScale:
    case Key::VideoSharpness:
    case Key::VideoInterfaceScale:
    case Key::VideoItemGlow:
        return StoreVideo(config, key, value);
    case Key::ServerTextEncoding:
    case Key::DataTextEncoding:
        return StoreParsed(value, ParseTextEncoding, [&](Core::TextEncoding encoding)
                           { (key == Key::ServerTextEncoding ? config.serverText : config.dataText) = encoding; });
    case Key::MathTrigonometry:
        return StoreParsed(value, ParseTrigonometry,
                           [&](Math::TrigonometrySource source) { config.trigonometry = source; });
    case Key::AudioSoundOnOff:
    case Key::AudioMusicOnOff:
    case Key::AudioVolume:
    case Key::AudioMasterVolume:
    case Key::AudioMusicVolume:
    case Key::AudioAmbienceVolume:
    case Key::AudioInterfaceVolume:
        return StoreAudio(config, key, value);
    case Key::DiagnosticsCrashReports:
    case Key::DiagnosticsCrashUploadUrl:
        return StoreDiagnostics(config, key, value);
    case Key::ExperimentalModernGraphics:
        return StoreParsed(value, ParseOnOff, [&](bool on) { config.modernGraphics.on = on; });
    case Key::ExperimentalEffect:
        return StoreParsed(value, ParseOnOff, [&](bool on) { config.modernGraphics.effects.*known.effect = on; });
    case Key::InterfaceLanguage:
        StoreLanguage(config, value);
        return std::nullopt;
    case Key::LoginId:
        return StoreParsed(value, ParseSavedAccount,
                           [&](std::string account) { config.savedAccount = std::move(account); });
    }
    return std::nullopt;
}

// The login sends the account in the server's bytes, whose encoding may come after it in the file.
std::optional<std::string> WhyTheAccountIsLong(const ClientConfig& config)
{
    const auto account = Core::Encode(config.serverText, config.savedAccount, FrontEnd::MaxCredentialBytes);
    if (account.HasValue() && !account.Value().cut)
    {
        return std::nullopt;
    }
    return std::format("[Login] ID: the account has more than {} bytes", FrontEnd::MaxCredentialBytes);
}

ConfigError ErrorAt(std::size_t line, std::string message)
{
    return ConfigError{line, std::move(message)};
}

std::filesystem::path FromFolder(const std::filesystem::path& folder, const std::filesystem::path& path)
{
    return path.is_relative() ? folder / path : path;
}

// Empty if the file is missing; with `required`, missing is an error. Only not_found gives the defaults: a system
// error (a permission) is reported. Read without exceptions: with istreambuf_iterator, an opened folder on Linux
// throws ios_base::failure.
Core::Expected<std::optional<std::string>, std::string> ReadConfigFile(const std::filesystem::path& path, bool required)
{
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::status(path, error);
    if (status.type() == std::filesystem::file_type::not_found)
    {
        if (required)
        {
            return Unexpected(std::format("no existe la config {}", Core::PathText(path)));
        }
        return std::optional<std::string>();
    }
    if (error)
    {
        return Unexpected(
            std::format("no se pudo leer la config {}: {}", Core::PathText(path), Core::ErrorText(error)));
    }
    if (!std::filesystem::is_regular_file(status))
    {
        return Unexpected(std::format("la config {} no es un archivo", Core::PathText(path)));
    }
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error)
    {
        return Unexpected(
            std::format("no se pudo leer la config {}: {}", Core::PathText(path), Core::ErrorText(error)));
    }
    if (size > MaxConfigBytes)
    {
        return Unexpected(std::format("la config {} pasa de {} bytes", Core::PathText(path), MaxConfigBytes));
    }
    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<std::size_t>(size), '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.is_open() || file.bad())
    {
        return Unexpected(std::format("no se pudo leer la config {}", Core::PathText(path)));
    }
    text.resize(static_cast<std::size_t>(file.gcount()));
    return std::optional<std::string>(std::move(text));
}

// What ParseConfig carries from one line to the next.
struct ConfigReading
{
    ClientConfig config;
    std::string_view section;
    std::array<bool, KnownKeys.size()> seen{};
};

// A [Section] line: the section it opens, or why it cannot be read.
Core::Expected<std::string_view, std::string> ReadSection(std::string_view line)
{
    const std::size_t close = line.find(']');
    if (close == std::string_view::npos)
    {
        return Unexpected(std::string("a la sección le falta el ]"));
    }
    if (close != line.size() - 1)
    {
        return Unexpected(std::string("hay texto después del ] de la sección"));
    }
    const std::string_view section = WithoutBlanksAround(line.substr(1, line.size() - 2));
    if (!IsKnownSection(section))
    {
        return Unexpected(std::format("no existe la sección [{}]", section));
    }
    return section;
}

// A Key = value line of the current section, stored in the config; otherwise, why it cannot be read.
std::optional<std::string> ReadKey(ConfigReading& reading, std::string_view line)
{
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos)
    {
        return "se esperaba [Sección] o Clave = valor";
    }
    const std::string_view name = WithoutBlanksAround(line.substr(0, equals));
    const std::string_view value = WithoutBlanksAround(line.substr(equals + 1));
    if (name.empty())
    {
        return "falta el nombre de la clave";
    }
    if (reading.section.empty())
    {
        return std::format("{} está antes de la primera sección", name);
    }
    const std::size_t index = FindKey(reading.section, name);
    if (index == KnownKeys.size() && IsRemovedObfuscationKey(reading.section, name))
    {
        return "Obfuscation no longer exists: the server's packet shape is chosen when building (-DMU_XOR_REMAP=OFF "
               "for a server that speaks like main.exe)";
    }
    if (index == KnownKeys.size() && IsRemovedPacingKey(reading.section, name))
    {
        return "Pacing no longer exists: the client always runs at 60 FPS (ADR 0032). Delete the line.";
    }
    if (index == KnownKeys.size())
    {
        return std::format("no existe la clave {} en [{}]", name, reading.section);
    }
    const KnownKey& known = KnownKeys[index];
    if (reading.seen[index])
    {
        return std::format("[{}] {} está repetida", known.section, known.name);
    }
    reading.seen[index] = true;
    if (value.empty())
    {
        return std::format("[{}] {} no tiene valor", known.section, known.name);
    }
    if (const auto error = Store(reading.config, known, value))
    {
        return std::format("[{}] {}: {}", known.section, known.name, *error);
    }
    return std::nullopt;
}

// The config file, the command line's or the one next to the executable, with its paths taken from the executable's
// folder. A missing default file gives the defaults.
Core::Expected<ClientConfig, std::string> ReadTheConfig(const std::filesystem::path& exeFolder,
                                                        const CommandLine& commandLine)
{
    const std::filesystem::path configPath = ConfigPathOf(exeFolder, commandLine);
    const auto text = ReadConfigFile(configPath, commandLine.configPath.has_value());
    if (!text.HasValue())
    {
        return Unexpected(text.Error());
    }
    if (!text.Value())
    {
        return ClientConfig{};
    }
    auto parsed = ParseConfig(*text.Value());
    if (!parsed.HasValue())
    {
        return Unexpected(
            std::format("{}, línea {}: {}", Core::PathText(configPath), parsed.Error().line, parsed.Error().message));
    }
    ClientConfig config = std::move(parsed).Value();
    for (std::optional<std::filesystem::path>* path :
         {&config.dataPath, &config.logPath, &config.fontFile, &config.boldFontFile})
    {
        if (*path)
        {
            *path = FromFolder(exeFolder, **path);
        }
    }
    return config;
}

// The command line wins over the config.
void ApplyTheCommandLine(ClientConfig& config, const CommandLine& commandLine)
{
    if (commandLine.connect)
    {
        config.server = commandLine.connect;
    }
    if (commandLine.dataPath)
    {
        config.dataPath = commandLine.dataPath;
    }
    if (commandLine.resolution)
    {
        config.width = commandLine.resolution->width;
        config.height = commandLine.resolution->height;
    }
    if (commandLine.displayMode)
    {
        config.displayMode = *commandLine.displayMode;
    }
    if (commandLine.vsync)
    {
        config.vsync = commandLine.vsync;
    }
    if (commandLine.renderer)
    {
        config.renderer = *commandLine.renderer;
    }
    if (commandLine.maxFps)
    {
        config.maxFps = *commandLine.maxFps;
    }
    if (commandLine.renderScale)
    {
        config.renderScale = *commandLine.renderScale;
    }
    if (commandLine.sharpness)
    {
        config.sharpness = *commandLine.sharpness;
    }
    if (commandLine.interfaceScale)
    {
        config.interfaceScale = *commandLine.interfaceScale;
    }
    if (commandLine.trigonometry)
    {
        config.trigonometry = *commandLine.trigonometry;
    }
}

// The data folder, only if given (Q-C35: the original exited without a warning): why it cannot be used, if it cannot.
std::optional<std::string> CheckTheDataFolder(const std::filesystem::path& dataPath)
{
    const std::string folder = Core::PathText(dataPath);
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::status(dataPath, error);
    if (status.type() == std::filesystem::file_type::not_found)
    {
        return std::format("no existe la carpeta de datos {}", folder);
    }
    if (error)
    {
        return std::format("no se pudo leer la carpeta de datos {}: {}", folder, Core::ErrorText(error));
    }
    if (!std::filesystem::is_directory(status))
    {
        return std::format("la carpeta de datos {} no es una carpeta", folder);
    }
    return std::nullopt;
}
} // namespace

Core::Expected<ClientConfig, ConfigError> ParseConfig(std::string_view text)
{
    if (StartsWithUtf16Bom(text))
    {
        return Unexpected(ErrorAt(1, std::string(Utf16ConfigError)));
    }
    if (text.starts_with(Utf8Bom))
    {
        text.remove_prefix(Utf8Bom.size());
    }
    ConfigReading reading;
    std::size_t lineNumber = 0;
    std::size_t accountLine = 0;
    while (!text.empty())
    {
        const std::size_t newline = text.find('\n');
        std::string_view rawLine = text.substr(0, newline);
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
        ++lineNumber;

        // The line end is \n or \r\n. A lone \r (old Macs) does not end the line, and without this error everything
        // after a comment would end up inside it.
        if (rawLine.ends_with('\r'))
        {
            rawLine.remove_suffix(1);
        }
        if (rawLine.find('\r') != std::string_view::npos)
        {
            return Unexpected(ErrorAt(lineNumber, "hay un \\r sin \\n: el fin de línea es \\n o \\r\\n"));
        }
        const std::string_view line = WithoutBlanksAround(WithoutComment(rawLine));
        if (line.empty())
        {
            continue;
        }
        if (line.front() == '[')
        {
            const auto section = ReadSection(line);
            if (!section.HasValue())
            {
                return Unexpected(ErrorAt(lineNumber, section.Error()));
            }
            reading.section = section.Value();
            continue;
        }
        if (auto error = ReadKey(reading, line))
        {
            return Unexpected(ErrorAt(lineNumber, std::move(*error)));
        }
        if (accountLine == 0 && !reading.config.savedAccount.empty())
        {
            accountLine = lineNumber;
        }
    }
    if (auto error = WhyTheAccountIsLong(reading.config))
    {
        return Unexpected(ErrorAt(accountLine, std::move(*error)));
    }
    return std::move(reading.config);
}

Core::Expected<ClientConfig, std::string> Resolve(const std::filesystem::path& exeFolder,
                                                  const CommandLine& commandLine)
{
    auto read = ReadTheConfig(exeFolder, commandLine);
    if (!read.HasValue())
    {
        return read;
    }
    ClientConfig config = std::move(read).Value();
    ApplyTheCommandLine(config, commandLine);
    if (!config.vsync)
    {
        config.vsync = Platform::VSyncMode::On;
    }
    if (config.modernGraphics.on && !commandLine.renderer && config.renderer == Render::RendererKind::OpenGl)
    {
        config.renderer = Render::RendererKind::Auto;
    }
    if (config.trigonometry == Math::TrigonometrySource::X87 && !Math::HasX87Trigonometry())
    {
        return Unexpected(std::string("Trigonometry = x87 (o --trigonometry x87) necesita un build de x86 o x64"));
    }
    // --auto-login enters a server (CL5.5): without a host there is none to enter.
    if (commandLine.autoLogin && !HasServerHost(config))
    {
        return Unexpected(
            std::string("--auto-login needs a server: --host and --port, or [Server] Host in the config"));
    }
    if (config.dataPath)
    {
        if (auto error = CheckTheDataFolder(*config.dataPath))
        {
            return Unexpected(std::move(*error));
        }
    }
    return config;
}

std::filesystem::path ConfigPathOf(const std::filesystem::path& exeFolder, const CommandLine& commandLine)
{
    return commandLine.configPath.value_or(exeFolder / DefaultConfigFileName);
}

bool HasServerHost(const ClientConfig& config)
{
    return config.server && !config.server->host.empty();
}

int EffectiveMaxFps(int maxFps, Platform::VSyncMode vsync)
{
    return vsync == Platform::VSyncMode::Off ? maxFps : 0;
}
} // namespace Client::App
