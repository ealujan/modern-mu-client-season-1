#pragma once

#include "Math/X87Trigonometry.h"
#include "FrontEnd/ServerAddress.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Render/RendererChoice.h"
#include "Core/Expected.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// Main's arguments, by each system's convention (AR1.3). Main --help lists them:
//
//   --host HOST --port PORT  the ConnectServer, instead of [Server] Host and Port; one needs the other
//   --auto-login             with a server, pick the first one and log in with the account and password from the
//                            environment, without the UI (App/AutoLogin.h); without a server it is an error (Resolve)
//   --auto-enter             enter the world with the first character as soon as the selection has its list, without
//                            clicks (the crowd scene's measurement, Client/tools/crowd)
//   --config PATH            read this config instead of muret-client.ini next to the executable
//   --data PATH              the data folder, instead of [Data] Path
//   --frames N               draw N frames and exit
//   --resolution WxH         the window's size, instead of [Video] Width and Height (1920x1080 or 1920×1080)
//   --display-mode MODE      windowed, borderless or fullscreen, instead of [Video] DisplayMode
//   --vsync MODE             on (the default), adaptive or off
//   --renderer MODE          auto (the default), gpu or opengl, instead of [Video] Renderer
//   --max-fps N              the FPS cap with VSync off: 0 (none) or MinFpsLimit to MaxFpsLimit
//   --render-scale N         the share of the window the 3D is drawn at, 50 to 100 (SDL GPU), instead of
//                            [Video] RenderScale
//   --sharpness N            how much FSR 1 sharpens the 3D, 0 to 100 (SDL GPU), instead of [Video] Sharpness
//   --interface-scale N      how much the interface grows or shrinks, 75 to 150, instead of [Video] InterfaceScale
//   --audit-gui              in a development build: draw no 2D over the scene but the sands and the documents
//   --stats                  print the FPS and the steps per second every StatsInterval (App/FrameRateMeter.h)
//   --trigonometry MODE      x87 (the CPU's FSIN, FCOS and FPATAN, the default on x86 and x64) or model (the exact
//                            ones, the same on every CPU), instead of [Math] Trigonometry
//   --skin NAME              the skin of Client/assets/Interface/skins the interface's windows come from, instead of
//                            the build's (MU_SKIN); only a development build has it (App/SkinBuild.h)
//
// Linux takes only these, as --name value or --name=value, and ignores what is not an option. Windows also takes
// /name value and /name:value, in any case, /? and the launcher's connect /u<host> /p<port> (Q-C36). -- ends the
// options on both.
namespace Client::App
{
struct CommandLine
{
    std::optional<std::uint64_t> maxFrames;
    std::optional<Platform::Resolution> resolution;
    std::optional<Platform::DisplayMode> displayMode;
    std::optional<Platform::VSyncMode> vsync;
    std::optional<Render::RendererKind> renderer;
    std::optional<int> maxFps;
    std::optional<int> renderScale;
    std::optional<int> sharpness;
    std::optional<int> interfaceScale;
    std::optional<Math::TrigonometrySource> trigonometry;
    bool stats = false;
    // --audit-gui, in a development build: of the 2D drawn over the scene, only the sands and the documents are drawn
    // (App/AuditFrameTarget.h).
    bool auditGui = false;
    bool autoLogin = false;
    bool autoEnter = false;
    std::optional<FrontEnd::ServerAddress> connect;
    // Relative to the current folder: they belong to whoever starts the client.
    std::optional<std::filesystem::path> configPath;
    std::optional<std::filesystem::path> dataPath;
    // --skin, in a development build.
    std::optional<std::string> skin;
};

inline constexpr int UsageErrorExitCode = 2;

// The command line ends Main before it starts: the help or the version, to stdout with exit code 0, or a usage error,
// its line and the usage, to stderr with UsageErrorExitCode.
struct CommandLineExit
{
    std::string text;
    int exitCode = 0;
};

// The arguments without the program's name (argv[1..]). Resolve (Config.h) checks the combinations.
Core::Expected<CommandLine, CommandLineExit> ParseCommandLine(std::span<const std::string_view> arguments,
                                                              std::string_view version);
} // namespace Client::App
