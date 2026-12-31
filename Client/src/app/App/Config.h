#pragma once

#include "App/CommandLine.h"
#include "App/ConfigError.h"
#include "Audio/Volumes.h"
#include "Diagnostics/CrashReporter.h"
#include "Math/X87Trigonometry.h"
#include "Gui/Languages.h"
#include "Gui/ModernGraphics.h"
#include "Gui/OptionsSettings.h"
#include "FrontEnd/ServerAddress.h"
#include "Platform/DisplayMode.h"
#include "Platform/VSyncMode.h"
#include "Protocol/Session/ClientBuild.h"
#include "Render/InterfaceScale.h"
#include "Render/RenderScale.h"
#include "Render/RendererChoice.h"
#include "Ui/BarDragons.h"
#include "Core/Expected.h"
#include "Core/TextCodec.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The client config, muret-client.ini (CL3.4; 02 § Qué implica para MuRet). The original reads the registry
// (HKCU\SOFTWARE\Webzen\Mu\Config) and a config.ini; MuRet reads only this file:
//
//   [Data]
//   Path = C:\MU\Data          ; the data folder (if not given, the one Data::DataPath says)
//   TextEncoding = windows-1252 ; the text encoding of the data files (the default)
//   [Server]
//   Host = 10.0.0.1            ; 1 to 255 bytes, no spaces (Q-C37)
//   Port = 44405               ; 1 to 65535
//   Version = 10209            ; the server's ClientExeVersion, 5 ASCII characters; its dots (1.02.09) do not count
//   Serial = MULORDSVERSAO102  ; the server's ClientExeSerial, 1 to 16 visible ASCII characters
//   TextEncoding = windows-1252 ; the text encoding of the server: windows-1252 (the default; the 1.02 server's),
//                               ; windows-1250, windows-1251, windows-1253, windows-1254, windows-1257 or utf-8
//                               ; (OpenMU's)
//   [Video]
//   Width = 640
//   Height = 480
//   DisplayMode = windowed     ; windowed, borderless (over the desktop, at its size) or fullscreen
//   VSync = on                 ; on (the default), adaptive or off
//   Renderer = opengl          ; opengl (the default), gpu (SDL's GPU API) or auto
//   GpuDriver = auto           ; auto (SDL picks), vulkan, direct3d12 or metal
//   BarDragons = auto          ; the bottom bar's dragons: auto (while the bar fills the width), shown or hidden
//   MaxFps = 0                 ; FPS cap with VSync off: 0 (no cap), or MinFpsLimit to MaxFpsLimit
//   RenderScale = 100          ; the share of the window the 3D is drawn at, 50 to 100 (SDL GPU only)
//   Sharpness = 0              ; how much FSR 1 sharpens the 3D, 0 to 100 (SDL GPU only)
//   InterfaceScale = 100       ; how much the interface grows or shrinks, 75 to 150 (MuMain's UIScalePercent)
//   ItemGlow = 4               ; how much the items glow, 0 to 4 (the options' +Cor)
//   FontFile = letra.ttf       ; the TrueType font of the text (CL5.3)
//   BoldFontFile = negrita.ttf ; its bold; if not given, FontFile's is widened
//   [Audio]
//   SoundOnOff = 1              ; 1 for effects, 0 to turn them off
//   MusicOnOff = 1              ; 1 for music, 0 to turn it off
//   Volume = 5                  ; the effects' volume, 0 to 9
//   MasterVolume = 100          ; the whole sound, 0 to 100 (%)
//   MusicVolume = 100           ; the music, 0 to 100 (%)
//   AmbienceVolume = 100        ; the wind, the birds, the rain and the rest of the ambience, 0 to 100 (%)
//   InterfaceVolume = 100       ; the windows' and buttons' sounds, 0 to 100 (%)
//   [Interface]
//   Language = en               ; the language of the interface and of the game's texts: en or es; without it, the
//                               ; system's if it is one of them, and en otherwise
//   [Login]
//   ID = cuenta                 ; the saved account the login starts with (the registry's ID, 0x4b928c)
//   [Log]
//   Path = muret-client.log
//   [Diagnostics]
//   CrashReports = local        ; off (no handler), local (reports stay in the Crashes folder) or send (also uploaded)
//   CrashUploadUrl = https://... ; where send uploads to; a BugSplat URL also names its database; empty: no upload
//   [Experimental]              ; the options' experimental graphics, all of them 0 or 1
//   ModernGraphics = 0          ; 1 draws the scene with the effects below, which need SDL GPU: the game tries it
//                               ; first, whatever [Video] Renderer says, and goes back to OpenGL if it does not open
//   SmoothEdges = 1             ; and SharpTextures, LightGlow, RealShadows, DetailedLight, ContactShadows, SoftEffects
//                               ; and MapColors: which effects
//   [Math]
//   Trigonometry = x87          ; x87 (the CPU's FSIN, FCOS and FPATAN, like the original; the default on x86 and x64)
//                               ; or model (the exact ones of ADR 0014: slower, the same bits on every CPU)
//
// Sections, keys and the DisplayMode, VSync, Renderer, GpuDriver, BarDragons, Trigonometry, CrashReports and
// TextEncoding values are case-insensitive. A `;` at the start of a line, or after a space, starts a comment; `#` is
// not a comment, and a line that starts with `#` is an error. The UTF-8 BOM and the Windows line end are accepted. A
// pair of double quotes around a path or the host is stripped (what Explorer's "Copy as path" gives); a lone quote
// stays part of the value. Errors, naming their line: a line that is neither `[Section]` nor `Key = value`, a section
// or key that does not exist, a repeated key or one without a value, a value that cannot be read, a \r without \n, a
// path with control characters or that is not UTF-8, a host that is not visible ASCII (ParseHost), and a saved account
// that is not UTF-8, has control characters or passes FrontEnd::MaxCredentialBytes in the code page. A language the
// client does not have is only a warning (ClientConfig::warnings), and the game starts in English. A file that starts
// with a UTF-16 BOM is an error on line 1, and a text that is not UTF-8 says to save the file as UTF-8 (Windows 7's
// Notepad saves ANSI).
//
// The parser is our own, not inih (CODING_RULES §10; step 1 of CL3.4 in the CL3 plan). The vcpkg port (inih 62)
// builds with its meson defaults. What rules it out: the line length is fixed at build time (max_line_length = 200)
// and the portfile does not let it change, so a line over 198 bytes without the line end is an error, and a
// `Host = ` with 255 bytes (Q-C37) fits through neither of its two APIs. Also, an indented line continues the
// previous key's value (multi-line_entries), and the INIReader of the `cpp` feature joins repeated keys with "\n"
// and does not give a bad value's line; those two could be rejected from the C API's handler, but not the first.
namespace Client::App
{
// Not from the original: with 16384, Width * Height fits in an int (2^28), and it is plenty for today's monitors (8K
// is 7680 × 4320).
inline constexpr int MaxWindowSize = 16384;
// Not from the original: a whole config is under 1 KiB, and with the cap a huge file or a device (/dev/zero) is not
// read whole.
inline constexpr std::uintmax_t MaxConfigBytes = 64 * 1024;
inline constexpr std::string_view DefaultConfigFileName = "muret-client.ini";
// What the ini says when it is UTF-16 (Notepad's "Unicode", PowerShell 5.1's `>`), here and in WriteConfigChanges.
inline constexpr std::string_view Utf16ConfigError = "el archivo está en UTF-16: guardalo como UTF-8";

// A UTF-16 file starts with its BOM, FF FE (little endian) or FE FF (big endian). One without a BOM is not seen.
[[nodiscard]] inline bool StartsWithUtf16Bom(std::string_view text)
{
    return text.starts_with("\xFF\xFE") || text.starts_with("\xFE\xFF");
}

struct ClientConfig
{
    // [Data] Path. Empty: not given, and the default folder applies.
    std::optional<std::filesystem::path> dataPath;
    // [Server] Host and Port. Empty if neither is there; with only one, the other keeps its default (empty host, port
    // DefaultConnectPort).
    std::optional<FrontEnd::ServerAddress> server;
    // [Server] Version and Serial, each the original's if not given.
    Protocol::Session::ClientBuild build;
    // [Server] TextEncoding: the code page of the texts on the wire (names, chat). Nothing reads it yet.
    Core::TextEncoding serverText = Core::TextEncoding::Windows1252;
    // [Data] TextEncoding: the code page of the text in the original's data files. Nothing reads it yet.
    Core::TextEncoding dataText = Core::TextEncoding::Windows1252;
    // [Video] Width and Height, 1 to MaxWindowSize. To open the window they must be a valid resolution
    // (Platform/Resolution.h): main.cpp checks that against the monitor's modes after SDL_Init.
    int width = 640;
    int height = 480;
    // [Video] DisplayMode. Borderless takes the desktop's size instead of Width and Height (Platform/WindowPlan.h).
    Platform::DisplayMode displayMode = Platform::DisplayMode::Windowed;
    // [Video] VSync. Empty: Resolve turns it on (step 4).
    std::optional<Platform::VSyncMode> vsync;
    // [Video] Renderer and GpuDriver. Until the GPU backend draws (PlanTheRenderer), gpu and auto run OpenGL.
    Render::RendererKind renderer = Render::RendererKind::OpenGl;
    Render::GpuDriver gpuDriver = Render::GpuDriver::Auto;
    // [Video] BarDragons (ADR 0031): the game starts with it and the Options' row changes it until the client closes.
    Ui::BarDragons barDragons = Ui::BarDragons::Auto;
    // [Video] MaxFps, 0 or MinFpsLimit to MaxFpsLimit: the FPS cap (MuMain's FpsCap), used only with
    // VSync off (EffectiveMaxFps). 0 means no cap, like MuMain.
    int maxFps = 0;
    // [Video] RenderScale, MinRenderScalePercent to MaxRenderScalePercent: the share of the window the 3D scene is
    // drawn at before it is stretched (MuMain's RenderScale). Only SDL GPU uses it.
    int renderScale = Render::MaxRenderScalePercent;
    // [Video] Sharpness, MinSharpnessPercent to MaxSharpnessPercent: how much FSR 1's RCAS sharpens the 3D scene
    // (MuMain's Sharpness); 0 leaves it as drawn. Only SDL GPU uses it.
    int sharpness = Render::MinSharpnessPercent;
    // [Video] InterfaceScale, MinInterfaceScalePercent to MaxInterfaceScalePercent: how much the player grows or
    // shrinks the interface past MuMain's ceilings (MuMain's [UI] UIScalePercent, ADR 0031 decision 10).
    int interfaceScale = Render::DefaultInterfaceScalePercent;
    // [Video] ItemGlow, 0 to GlowMax: the items' glow detail the game starts with (0x6c9dcc); the options change it.
    int itemGlow = GameGui::OptionsSettings{}.glowDetail;
    // [Video] FontFile and BoldFontFile: the TrueType fonts of the text (question 8 of the CL5 plan). Empty: not given.
    // Without BoldFontFile, the bold is FontFile's widened.
    std::optional<std::filesystem::path> fontFile;
    std::optional<std::filesystem::path> boldFontFile;
    // [Audio] SoundOnOff and MusicOnOff. The official launcher starts them on.
    bool soundOnOff = true;
    bool musicOnOff = true;
    // [Audio] Volume, 0 to VolumeMax: the effects' volume the game starts with, in place of the registry's VolumeLevel
    // that WinMain reads into 0x7d3a118; the options change it.
    int volume = GameGui::OptionsSettings{}.volume;
    // [Audio] MasterVolume, MusicVolume, AmbienceVolume and InterfaceVolume, 0 to 100 (ADR 0037). The game's 0 to 9
    // effects level goes on under them.
    Audio::Volumes volumes;
    // [Interface] Language: the code of one of GameGui::Languages.
    std::string language{GameGui::Languages.front().code};
    // The file has that key, with a language of the client's or not: the system's does not count (ReadStartup).
    bool languageGiven = false;
    // [Login] ID, in UTF-8, of up to 10 of the server's bytes ([Server] TextEncoding): they fit, with their 0, in the
    // 11 of 0x57630a0 (RegQueryValueExA with 0xb at 0x4b92cd). Nothing in main.exe writes the registry's value: the
    // launcher does (02). Empty: not given.
    std::string savedAccount;
    // [Log] Path. Empty: muret-client.log next to the executable.
    std::optional<std::filesystem::path> logPath;
    // [Math] Trigonometry: x87 where the build has it. X87 in a build without it is an error.
    Math::TrigonometrySource trigonometry =
        Math::HasX87Trigonometry() ? Math::TrigonometrySource::X87 : Math::TrigonometrySource::Model;
    // [Diagnostics] CrashReports (ADR 0033).
    Diagnostics::CrashReportMode crashReports = Diagnostics::CrashReportMode::Local;
    // [Diagnostics] CrashUploadUrl, which starts with https://. Empty: not given, and `send` uploads nothing.
    std::string crashUploadUrl;
    // [Experimental]: they need SDL GPU, so on they take OpenGL's place as auto does, unless --renderer says otherwise.
    GameGui::ModernGraphics modernGraphics;
    // What the file asks for and the client does without. Main logs them once the log it names is open.
    std::vector<std::string> warnings;
};

// Does not open the file or check that the paths exist: Resolve does. The first error stops it.
Core::Expected<ClientConfig, ConfigError> ParseConfig(std::string_view text);

// The config Main uses, in this order (the first error stops):
//   1. the file: the --config one, which must exist, or DefaultConfigFileName in exeFolder, and if that one is
//      missing, the defaults (so Main --frames 60 works with nothing);
//   2. ParseConfig: an error names the file and the line. A relative path in the config (the data folder, the log
//      and the fonts) is taken from exeFolder, not from the current folder;
//   3. the command line overrides the config (/u /p, --data, --resolution, --display-mode, --vsync,
//      --renderer, --max-fps, --trigonometry); x87 in a build without it is an error;
//   4. without VSync it stays on, and [Experimental] ModernGraphics without --renderer asks for auto. --auto-login
//   without a host (HasServerHost) is an error too (CL5.5);
//   5. the data folder, only if given, must exist.
// Without --auto-login, an empty host is not an error here: Main goes on without network.
Core::Expected<ClientConfig, std::string> Resolve(const std::filesystem::path& exeFolder,
                                                  const CommandLine& commandLine);

// The config file Resolve reads: the --config one, or DefaultConfigFileName in exeFolder. The options panel saves
// there.
[[nodiscard]] std::filesystem::path ConfigPathOf(const std::filesystem::path& exeFolder,
                                                 const CommandLine& commandLine);

// A host that is not empty. A [Server] with only the port is not enough, and Main goes on without network (the CL4
// plan, CL4.4).
[[nodiscard]] bool HasServerHost(const ClientConfig& config);

// `maxFps` only when the VSync the window ended up with is off, otherwise 0 (no cap), like MuMain's FpsCap
// (ApplyVSyncPreferenceNow in Winmain.cpp). With VSync the swap already paces to the refresh, and a cap that does
// not divide it (50 at 60 Hz) would draw in jerks.
[[nodiscard]] int EffectiveMaxFps(int maxFps, Platform::VSyncMode vsync);
} // namespace Client::App
