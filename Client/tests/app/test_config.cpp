#include "App/Config.h"

#include "App/CommandLine.h"
#include "App/ConfigError.h"
#include "Core/TextCodec.h"
#include "Diagnostics/CrashReporter.h"
#include "Kernel/LoopTiming.h"
#include "Math/X87Trigonometry.h"
#include "FrontEnd/ServerAddress.h"
#include "Gui/ModernGraphics.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Render/RendererChoice.h"
#include "Render/SceneEffects.h"
#include "Ui/BarDragons.h"

#include "support/AppPrinters.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>

using namespace std::string_view_literals;

// Client::App::ParseConfig (CL3.4), and at the end Resolve, which opens the file and merges the config with the
// command line.
namespace
{
using Client::App::ClientConfig;
using Client::App::CommandLine;
using Client::App::ConfigError;
using Client::App::EffectiveMaxFps;
using Client::App::HasServerHost;
using Client::App::MaxWindowSize;
using Client::App::ParseConfig;
using Client::App::Resolve;
using Client::FrontEnd::DefaultConnectPort;
using Client::FrontEnd::MaxHostBytes;
using Client::FrontEnd::ServerAddress;
using Client::GameGui::ModernGraphics;
using Client::Kernel::MaxFpsLimit;
using Client::Kernel::MinFpsLimit;
using Client::Platform::DisplayMode;
using Client::Platform::VSyncMode;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Render::EverySceneEffect;
using Client::Render::GpuDriver;
using Client::Render::RendererKind;
using Client::Render::SceneEffects;

ConfigError ErrorOf(std::string_view text)
{
    const auto config = ParseConfig(text);
    EXPECT_FALSE(config.HasValue());
    return config.HasValue() ? ConfigError{} : config.Error();
}

TEST(ConfigTest, ReadsTheSections)
{
    const auto config = ParseConfig("[Data]\n"
                                    "Path = C:\\MU\\Data\n"
                                    "[Server]\n"
                                    "Host = 10.0.0.1\n"
                                    "Port = 55901\n"
                                    "[Video]\n"
                                    "Width = 800\n"
                                    "Height = 600\n"
                                    "VSync = adaptive\n"
                                    "[Log]\n"
                                    "Path = cliente.log\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().dataPath, std::filesystem::path("C:\\MU\\Data"));
    ASSERT_TRUE(config.Value().server.has_value());
    EXPECT_EQ(config.Value().server->host, "10.0.0.1");
    EXPECT_EQ(config.Value().server->port, 55901);
    EXPECT_EQ(config.Value().width, 800);
    EXPECT_EQ(config.Value().height, 600);
    EXPECT_EQ(config.Value().vsync, VSyncMode::Adaptive);
    EXPECT_TRUE(config.Value().soundOnOff);
    EXPECT_TRUE(config.Value().musicOnOff);
    EXPECT_EQ(config.Value().logPath, std::filesystem::path("cliente.log"));
}

// Resolve's part (VSync on) goes with its tests.
TEST(ConfigTest, DefaultsWhenAKeyIsMissing)
{
    const auto empty = ParseConfig("");
    ASSERT_TRUE(empty.HasValue());
    EXPECT_FALSE(empty.Value().dataPath.has_value());
    EXPECT_FALSE(empty.Value().server.has_value());
    EXPECT_EQ(empty.Value().width, 640);
    EXPECT_EQ(empty.Value().height, 480);
    EXPECT_TRUE(empty.Value().soundOnOff);
    EXPECT_TRUE(empty.Value().musicOnOff);
    EXPECT_FALSE(empty.Value().vsync.has_value());
    EXPECT_FALSE(empty.Value().logPath.has_value());

    const auto onlyHost = ParseConfig("[Server]\nHost = 10.0.0.1\n");
    ASSERT_TRUE(onlyHost.HasValue());
    ASSERT_TRUE(onlyHost.Value().server.has_value());
    EXPECT_EQ(onlyHost.Value().server->port, DefaultConnectPort);
    EXPECT_EQ(onlyHost.Value().server->port, 44405);

    // An empty host is not an error here: CL4 asks for it when connecting.
    const auto onlyPort = ParseConfig("[Server]\nPort = 55901\n");
    ASSERT_TRUE(onlyPort.HasValue());
    ASSERT_TRUE(onlyPort.Value().server.has_value());
    EXPECT_TRUE(onlyPort.Value().server->host.empty());
    EXPECT_EQ(onlyPort.Value().server->port, 55901);
}

TEST(ConfigTest, ReadsIndependentAudioPreferences)
{
    const auto config = ParseConfig("[Audio]\nSoundOnOff = 0\nMusicOnOff = 1\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_FALSE(config.Value().soundOnOff);
    EXPECT_TRUE(config.Value().musicOnOff);

    const auto bothOff = ParseConfig("[Audio]\nSoundOnOff = 0\nMusicOnOff = 0\n");
    ASSERT_TRUE(bothOff.HasValue());
    EXPECT_FALSE(bothOff.Value().soundOnOff);
    EXPECT_FALSE(bothOff.Value().musicOnOff);
}

TEST(ConfigTest, RejectsAnInvalidAudioPreference)
{
    const ConfigError error = ErrorOf("[Audio]\nSoundOnOff = true\n");

    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Audio] SoundOnOff: tiene que ser 0 o 1");
}

// [Audio] MasterVolume, MusicVolume, AmbienceVolume and InterfaceVolume, 0 to 100, 100 by default (ADR 0037).
TEST(ConfigTest, TheVolumesDefaultTo100)
{
    const auto defaults = ParseConfig("");

    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().volumes.master, 100);
    EXPECT_EQ(defaults.Value().volumes.music, 100);
    EXPECT_EQ(defaults.Value().volumes.ambience, 100);
    EXPECT_EQ(defaults.Value().volumes.interfaceSounds, 100);
}

TEST(ConfigTest, ReadsTheVolumes)
{
    const auto config =
        ParseConfig("[Audio]\nMasterVolume = 80\nMusicVolume = 0\nAmbienceVolume = 45\ninterfacevolume = 100\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().volumes.master, 80);
    EXPECT_EQ(config.Value().volumes.music, 0);
    EXPECT_EQ(config.Value().volumes.ambience, 45);
    EXPECT_EQ(config.Value().volumes.interfaceSounds, 100);
}

TEST(ConfigTest, RejectsAVolumePercentOutOfRange)
{
    for (const std::string_view volume : {"101", "256", "99999999999"})
    {
        EXPECT_EQ(ErrorOf("[Audio]\nMusicVolume = " + std::string(volume) + "\n").message,
                  "[Audio] MusicVolume: va de 0 a 100")
            << volume;
    }
    EXPECT_EQ(ErrorOf("[Audio]\nMasterVolume = -1\n").message, "[Audio] MasterVolume: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Audio]\nAmbienceVolume = 50%\n").message, "[Audio] AmbienceVolume: tiene que ser un número");
}

// [Login] ID is the registry's ID (0x4b928c): the saved account that the login's field gets (0x6415c0), in the file's
// UTF-8. Without the key, none.
TEST(ConfigTest, ReadsTheSavedAccount)
{
    const auto config = ParseConfig("[Login]\nID = user0003\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().savedAccount, "user0003");

    const auto accented = ParseConfig("[login]\nid = \xc3\xb1"
                                      "and\xc3\xba\n");
    ASSERT_TRUE(accented.HasValue());
    EXPECT_EQ(accented.Value().savedAccount, "ñandú");

    const auto without = ParseConfig("[Audio]\nSoundOnOff = 0\n");
    ASSERT_TRUE(without.HasValue());
    EXPECT_TRUE(without.Value().savedAccount.empty());
}

// The 11 bytes of 0x57630a0 hold an account of 10 and its 0 (RegQueryValueExA with 0xb, 0x4b92cd): the limit counts
// the bytes of the server's encoding, windows-1252 by default, and not the UTF-8 of the file.
TEST(ConfigTest, RejectsASavedAccountThatDoesNotFit)
{
    const auto tenLetters = ParseConfig("[Login]\nID = \xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1"
                                        "\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\n");
    ASSERT_TRUE(tenLetters.HasValue());
    EXPECT_EQ(tenLetters.Value().savedAccount, "ññññññññññ");

    const ConfigError tooLong = ErrorOf("[Login]\nID = user0001234\n");
    EXPECT_EQ(tooLong.line, 2u);
    EXPECT_EQ(tooLong.message, "[Login] ID: the account has more than 10 bytes");

    const ConfigError notUtf8 = ErrorOf("[Login]\nID = user\xff\n");
    EXPECT_EQ(notUtf8.line, 2u);
    EXPECT_EQ(notUtf8.message, "[Login] ID: it is not UTF-8: save the file as UTF-8");
}

// The account goes out in the server's encoding, wherever the file gives it: ten accented letters are twenty bytes of
// UTF-8, and five are ten.
TEST(ConfigTest, TheSavedAccountsLimitCountsTheServersBytes)
{
    const ConfigError tooLong = ErrorOf("[Login]\nID = ññññññ\n[Server]\nTextEncoding = utf-8\n");
    EXPECT_EQ(tooLong.line, 2u);
    EXPECT_EQ(tooLong.message, "[Login] ID: the account has more than 10 bytes");
    EXPECT_EQ(ErrorOf("[Server]\nTextEncoding = utf-8\n[Login]\nID = ññññññ\n").line, 4u);

    const auto five = ParseConfig("[Login]\nID = ñññññ\n[Server]\nTextEncoding = utf-8\n");
    ASSERT_TRUE(five.HasValue());
    EXPECT_EQ(five.Value().savedAccount, "ñññññ");
}

TEST(ConfigTest, ReportsTheLineOfAnError)
{
    const ConfigError error = ErrorOf("[Video]\nWidth = 800\nHeight 600\nVSync = on\n");

    EXPECT_EQ(error.line, 3u);
    EXPECT_NE(error.message.find("Clave = valor"), std::string::npos) << error.message;
}

TEST(ConfigTest, RejectsAnUnknownVSyncValue)
{
    const ConfigError error = ErrorOf("[Video]\nVSync = sometimes\n");

    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Video] VSync: tiene que ser on, adaptive u off");
}

// The config is UTF-8: on Windows, a path read as ANSI would come out wrong. It only tells them apart on Windows: on
// Linux, path(std::string) and path(std::u8string) give the same.
TEST(ConfigTest, ReadsAPathThatIsNotAscii)
{
    const auto config = ParseConfig("[Data]\nPath = C:\\Juegos\\M\xC3\x9A\n[Log]\nPath = registro-\xC3\xB1.log\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().dataPath, std::filesystem::path(u8"C:\\Juegos\\M\u00DA"));
    EXPECT_EQ(config.Value().logPath, std::filesystem::path(u8"registro-\u00F1.log"));
}

TEST(ConfigTest, ReadsDisplayMode)
{
    EXPECT_EQ(ClientConfig{}.displayMode, DisplayMode::Windowed);
    const auto config = ParseConfig("[Video]\nDisplayMode = Borderless\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().displayMode, DisplayMode::Borderless);

    const ConfigError error = ErrorOf("[Video]\nDisplayMode = x\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Video] DisplayMode: tiene que ser windowed, borderless o fullscreen");
}

TEST(ConfigTest, ReadsTheRendererAndDriver)
{
    const auto config = ParseConfig("[Video]\nRenderer = GPU\nGpuDriver = Direct3D12\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().renderer, RendererKind::Gpu);
    EXPECT_EQ(config.Value().gpuDriver, GpuDriver::Direct3D12);
}

TEST(ConfigTest, DefaultsToOpenGl)
{
    const auto config = ParseConfig("");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().renderer, RendererKind::OpenGl);
    EXPECT_EQ(config.Value().gpuDriver, GpuDriver::Auto);
}

TEST(ConfigTest, RejectsAnUnknownRenderer)
{
    const ConfigError renderer = ErrorOf("[Video]\nRenderer = vulkan\n");
    EXPECT_EQ(renderer.line, 2u);
    EXPECT_EQ(renderer.message, "[Video] Renderer: tiene que ser opengl, gpu o auto");

    const ConfigError driver = ErrorOf("[Video]\nWidth = 800\nGpuDriver = d3d12\n");
    EXPECT_EQ(driver.line, 3u);
    EXPECT_EQ(driver.message, "[Video] GpuDriver: tiene que ser auto, vulkan, direct3d12 o metal");
}

// ADR 0032: the client always runs at 60 FPS, so an .ini that still has the key says so, with its line, whatever the
// value and the case.
TEST(ConfigTest, RejectsTheRemovedPacingKey)
{
    const ConfigError error = ErrorOf("[Video]\nPacing = original\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_NE(error.message.find("60 FPS"), std::string::npos);
    EXPECT_EQ(ErrorOf("[video]\npacing = smooth\n").message, error.message);
}

// The build chooses the server's packet shape (MU_XOR_REMAP): an .ini that still has the key says so, with its line.
TEST(ConfigTest, RejectsTheRemovedObfuscationKey)
{
    const ConfigError error = ErrorOf("[Server]\nObfuscation = foxanti\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_NE(error.message.find("MU_XOR_REMAP"), std::string::npos);
    EXPECT_EQ(ErrorOf("[server]\nobfuscation = none\n").message, error.message);
}

TEST(ConfigTest, SkipsCommentsBlankLinesAndTheBom)
{
    const auto config = ParseConfig("\xEF\xBB\xBF; muret-client.ini\r\n"
                                    "\r\n"
                                    "[Server] ; el ConnectServer\r\n"
                                    "  Host = 10.0.0.1   ; el del launcher\r\n"
                                    "Port = 55901;\r\n");

    // "55901;" is not a comment: the `;` has no space before it.
    ASSERT_FALSE(config.HasValue());
    EXPECT_EQ(config.Error().line, 5u);

    const auto fixed = ParseConfig("\xEF\xBB\xBF; muret-client.ini\r\n"
                                   "\r\n"
                                   "[Server] ; el ConnectServer\r\n"
                                   "  Host = 10.0.0.1   ; el del launcher\r\n"
                                   "Port = 55901 ;\r\n");
    ASSERT_TRUE(fixed.HasValue());
    EXPECT_EQ(fixed.Value().server->host, "10.0.0.1");
    EXPECT_EQ(fixed.Value().server->port, 55901);
}

TEST(ConfigTest, IgnoresTheCaseOfSectionsKeysAndModes)
{
    const auto config = ParseConfig("[VIDEO]\nvsync = OFF\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().vsync, VSyncMode::Off);
}

TEST(ConfigTest, RejectsARepeatedKey)
{
    const ConfigError error = ErrorOf("[Server]\nPort = 1\n[Video]\n[Server]\nport = 2\n");

    EXPECT_EQ(error.line, 5u);
    EXPECT_EQ(error.message, "[Server] Port está repetida");
}

TEST(ConfigTest, RejectsAnUnknownSectionOrKey)
{
    EXPECT_EQ(ErrorOf("[Sever]\nHost = 10.0.0.1\n").line, 1u);
    EXPECT_EQ(ErrorOf("[Server]\nHots = 10.0.0.1\n").line, 2u);
    EXPECT_EQ(ErrorOf("Host = 10.0.0.1\n").message, "Host está antes de la primera sección");
}

TEST(ConfigTest, RejectsAKeyWithoutAValue)
{
    const ConfigError error = ErrorOf("[Server]\nHost =\n");

    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Server] Host no tiene valor");
}

TEST(ConfigTest, RejectsAPortOutOfRange)
{
    EXPECT_EQ(ErrorOf("[Server]\nPort = 0\n").message, "[Server] Port: the port must be from 1 to 65535");
    EXPECT_EQ(ErrorOf("[Server]\nPort = 65536\n").message, "[Server] Port: the port must be from 1 to 65535");
    EXPECT_EQ(ParseConfig("[Server]\nPort = 65535\n").Value().server->port, 65535);
    EXPECT_EQ(ErrorOf("[Server]\nPort = 12a\n").message, "[Server] Port: the port must be a number");
    EXPECT_EQ(ErrorOf("[Server]\nPort = -1\n").message, "[Server] Port: the port must be a number");
}

// Q-C37: the original copied the host without checking its length.
TEST(ConfigTest, AcceptsAHostOf255BytesAndRejects256)
{
    const auto config = ParseConfig("[Server]\nHost = " + std::string(MaxHostBytes, 'a') + "\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().server->host.size(), 255u);

    const ConfigError error = ErrorOf("[Server]\nHost = " + std::string(MaxHostBytes + 1, 'a') + "\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Server] Host: the host must be 1 to 255 bytes");
}

TEST(ConfigTest, RejectsAHostWithSpaces)
{
    EXPECT_EQ(ErrorOf("[Server]\nHost = 10.0.0.1 x\n").message, "[Server] Host: the host cannot have spaces");
    EXPECT_EQ(ErrorOf("[Server]\nHost = a\tb\n").message, "[Server] Host: the host cannot have spaces");
}

TEST(ConfigTest, RejectsASizeOutOfRange)
{
    const auto largest = ParseConfig("[Video]\nWidth = 16384\nHeight = 1\n");
    ASSERT_TRUE(largest.HasValue());
    EXPECT_EQ(largest.Value().width, MaxWindowSize);
    EXPECT_EQ(largest.Value().height, 1);

    EXPECT_EQ(ErrorOf("[Video]\nWidth = 0\n").message, "[Video] Width: va de 1 a 16384");
    EXPECT_EQ(ErrorOf("[Video]\nWidth = 16385\n").message, "[Video] Width: va de 1 a 16384");
    EXPECT_EQ(ErrorOf("[Video]\nHeight = 2147483648\n").message, "[Video] Height: va de 1 a 16384");
    EXPECT_EQ(ErrorOf("[Video]\nHeight = 480px\n").message, "[Video] Height: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Video]\nHeight = -5\n").message, "[Video] Height: tiene que ser un número");
}

TEST(ConfigTest, ReadsEachVSyncValue)
{
    EXPECT_EQ(ParseConfig("[Video]\nVSync = on\n").Value().vsync, VSyncMode::On);
    EXPECT_EQ(ParseConfig("[Video]\nVSync = adaptive\n").Value().vsync, VSyncMode::Adaptive);
    EXPECT_EQ(ParseConfig("[Video]\nVSync = off\n").Value().vsync, VSyncMode::Off);
}

// ADR 0031: the bottom bar's dragons, auto unless the config says otherwise.
TEST(ConfigTest, ReadsEachBarDragonsValue)
{
    using Client::Ui::BarDragons;
    EXPECT_EQ(ParseConfig("[Video]\nWidth = 800\n").Value().barDragons, BarDragons::Auto);
    EXPECT_EQ(ParseConfig("[Video]\nBarDragons = auto\n").Value().barDragons, BarDragons::Auto);
    EXPECT_EQ(ParseConfig("[Video]\nBarDragons = Shown\n").Value().barDragons, BarDragons::Shown);
    EXPECT_EQ(ParseConfig("[Video]\nbardragons = HIDDEN\n").Value().barDragons, BarDragons::Hidden);

    const ConfigError error = ErrorOf("[Video]\nBarDragons = off\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Video] BarDragons: tiene que ser auto, shown o hidden");
}

TEST(ConfigTest, TextEncodingsDefaultToWindows1252)
{
    const auto config = ParseConfig("[Video]\nWidth = 800\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().serverText, Client::Core::TextEncoding::Windows1252);
    EXPECT_EQ(config.Value().dataText, Client::Core::TextEncoding::Windows1252);
}

TEST(ConfigTest, ReadsTheServerTextEncoding)
{
    const auto config = ParseConfig("[Server]\nTextEncoding = utf-8\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().serverText, Client::Core::TextEncoding::Utf8);
    EXPECT_EQ(config.Value().dataText, Client::Core::TextEncoding::Windows1252);
}

TEST(ConfigTest, ReadsTheDataTextEncodingWithoutMindingTheCase)
{
    const auto config = ParseConfig("[data]\ntextencoding = WINDOWS-1251\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().dataText, Client::Core::TextEncoding::Windows1251);
    EXPECT_EQ(config.Value().serverText, Client::Core::TextEncoding::Windows1252);
}

TEST(ConfigTest, RefusesAnUnknownTextEncodingNamingTheValidOnes)
{
    const ConfigError error = ErrorOf("[Server]\nHost = a\nTextEncoding = latin1\n");
    EXPECT_EQ(error.line, 3u);
    EXPECT_EQ(error.message,
              "[Server] TextEncoding: tiene que ser windows-1252, windows-1250, windows-1251, windows-1253, "
              "windows-1254, windows-1257 o utf-8");
}

TEST(ConfigTest, TheBuildDefaultsToTheOriginals)
{
    const auto config = ParseConfig("[Server]\nHost = 10.0.0.1\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().build.version, PaddedText<VersionSize>("10209"));
    EXPECT_EQ(config.Value().build.serial, PaddedText<SerialSize>("MULORDSVERSAO102"));
}

TEST(ConfigTest, ReadsTheServersVersionAndSerial)
{
    const auto config = ParseConfig("[Server]\nVersion = 09908\nSerial = 0123456789ABCDEF\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().build.version, PaddedText<VersionSize>("09908"));
    EXPECT_EQ(config.Value().build.serial, PaddedText<SerialSize>("0123456789ABCDEF"));
    // Neither is an address: Main goes on without network.
    EXPECT_FALSE(config.Value().server.has_value());
}

// The GameServer's ClientExeVersion is written with dots (GameMain.cpp of the server research, 0x48cbd2..0x48cc71).
TEST(ConfigTest, TheVersionMayBeWrittenAsTheGameServersConfigWritesIt)
{
    const auto config = ParseConfig("[Server]\nVersion = 0.99.08\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().build.version, PaddedText<VersionSize>("09908"));
}

TEST(ConfigTest, AShorterSerialIsPadded)
{
    const auto config = ParseConfig("[Server]\nSerial = \"ABC\"\n");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().build.serial, PaddedText<SerialSize>("ABC"));
}

TEST(ConfigTest, RejectsAVersionThatIsNotFiveCharacters)
{
    for (const std::string_view version : {"1020", "102091", "1.02i", "102 9", "1020\xC3\xB1"})
    {
        const ConfigError error = ErrorOf(std::string("[Server]\nVersion = ").append(version).append("\n"));
        EXPECT_EQ(error.line, 2u) << version;
        EXPECT_EQ(error.message, "[Server] Version: it has to be 5 ASCII characters, such as 10209 or 1.02.09")
            << version;
    }
}

TEST(ConfigTest, RejectsASerialThatDoesNotFitOrIsNotAscii)
{
    for (const std::string_view serial : {"\"\"", "0123456789ABCDEFG", "SERIAL CON", "SERIAL\tCON", "SERI\xC3\x91"})
    {
        const ConfigError error = ErrorOf(std::string("[Server]\nSerial = ").append(serial).append("\n"));
        EXPECT_EQ(error.line, 2u) << serial;
        EXPECT_EQ(error.message, "[Server] Serial: it has to be 1 to 16 ASCII characters without spaces") << serial;
    }
}

TEST(ConfigTest, ReadsTheCrashReportSettings)
{
    using Client::Diagnostics::CrashReportMode;
    const auto sent =
        ParseConfig("[Diagnostics]\nCrashReports = SEND\nCrashUploadUrl = https://muret.bugsplat.com/post\n");
    ASSERT_TRUE(sent.HasValue());
    EXPECT_EQ(sent.Value().crashReports, CrashReportMode::Send);
    EXPECT_EQ(sent.Value().crashUploadUrl, "https://muret.bugsplat.com/post");

    const auto defaults = ParseConfig("[Video]\nWidth = 800\n");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().crashReports, CrashReportMode::Local);
    EXPECT_TRUE(defaults.Value().crashUploadUrl.empty());

    const ConfigError badMode = ErrorOf("[Diagnostics]\nCrashReports = maybe\n");
    EXPECT_EQ(badMode.line, 2u);
    EXPECT_EQ(badMode.message, "[Diagnostics] CrashReports: it has to be off, local or send");
    const ConfigError badUrl = ErrorOf("[Diagnostics]\nCrashUploadUrl = http://muret.bugsplat.com/post\n");
    EXPECT_EQ(badUrl.line, 2u);
    EXPECT_EQ(badUrl.message, "[Diagnostics] CrashUploadUrl: it has to start with https://");
}

TEST(ConfigTest, ReadsTheLastLineWithoutANewline)
{
    const auto config = ParseConfig("[Video]\nWidth = 800");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().width, 800);
}

TEST(ConfigTest, TabsAreBlankAndSpacesInsideTheBracketsAreTrimmed)
{
    const auto config = ParseConfig("[ Server ]\n\tPort\t=\t1\t;\tc\n");

    ASSERT_TRUE(config.HasValue());
    ASSERT_TRUE(config.Value().server.has_value());
    EXPECT_EQ(config.Value().server->port, 1);
}

TEST(ConfigTest, RemovesTheQuotesAroundAPathOrTheHost)
{
    const auto config = ParseConfig("[Data]\nPath = \"C:\\Program Files\\MU\"\n[Server]\nHost = \"10.0.0.1\"\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().dataPath, std::filesystem::path("C:\\Program Files\\MU"));
    EXPECT_EQ(config.Value().server->host, "10.0.0.1");

    const auto single = ParseConfig("[Log]\nPath = \"muret.log\n");
    ASSERT_TRUE(single.HasValue());
    EXPECT_EQ(single.Value().logPath, std::filesystem::path("\"muret.log"));
}

TEST(ConfigTest, ReadsAPathWithSpaces)
{
    const auto config = ParseConfig("[Data]\nPath = C:\\Program Files\\MU\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().dataPath, std::filesystem::path("C:\\Program Files\\MU"));
}

// An ini saved as ANSI: 0xDA is Windows-1252's "Ú", and alone it is not UTF-8.
TEST(ConfigTest, RejectsAPathOrHostThatIsNotUtf8)
{
    const ConfigError path = ErrorOf("[Data]\nPath = C:\\M\xDA\n");
    EXPECT_EQ(path.line, 2u);
    EXPECT_EQ(path.message, "[Data] Path: no es UTF-8: guardalo como UTF-8");

    // The host is not checked as UTF-8: it must be ASCII (ParseHost, test_server_address.cpp).
    EXPECT_EQ(ErrorOf("[Server]\nHost = \xDA\n").message,
              "[Server] Host: the host must be ASCII (a name with accents goes in punycode)");
    // An overlong form ("/" in two bytes) and a UTF-16 half (U+D800).
    EXPECT_EQ(ErrorOf("[Log]\nPath = \xC0\xAF\n").message, "[Log] Path: no es UTF-8: guardalo como UTF-8");
    EXPECT_EQ(ErrorOf("[Log]\nPath = \xED\xA0\x80\n").message, "[Log] Path: no es UTF-8: guardalo como UTF-8");
}

// Notepad's "Unicode" and PowerShell 5.1's `>` save UTF-16 with a BOM.
TEST(ConfigTest, RejectsUtf16LittleEndianWithAHint)
{
    const ConfigError error = ErrorOf("\xFF\xFE[\0V\0i\0d\0e\0o\0]\0"sv);

    EXPECT_EQ(error.line, 1u);
    EXPECT_EQ(error.message, "el archivo está en UTF-16: guardalo como UTF-8");
}

TEST(ConfigTest, RejectsUtf16BigEndianWithAHint)
{
    const ConfigError error = ErrorOf("\xFE\xFF\0[\0V\0i\0d\0e\0o\0]"sv);

    EXPECT_EQ(error.line, 1u);
    EXPECT_EQ(error.message, "el archivo está en UTF-16: guardalo como UTF-8");
}

// Windows 7's Notepad saves as ANSI: 0xF1 is Windows-1252's "ñ".
TEST(ConfigTest, AnAnsiPathSaysToSaveAsUtf8)
{
    const ConfigError error = ErrorOf("[Log]\nPath = C:\\Juegos\\Ca\xF1"
                                      "ada\\mu.log\n");

    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Log] Path: no es UTF-8: guardalo como UTF-8");
}

TEST(ConfigTest, RejectsControlCharacters)
{
    const ConfigError host = ErrorOf("[Server]\nHost = 10.0.0.1\0evil.com\n"sv);
    EXPECT_EQ(host.line, 2u);
    EXPECT_EQ(host.message, "[Server] Host: the host cannot have control characters");
    EXPECT_EQ(ErrorOf("[Server]\nHost = a\x7F\n").message, "[Server] Host: the host cannot have control characters");
    EXPECT_EQ(ErrorOf("[Log]\nPath = a\x7F\n").message, "[Log] Path: la ruta no puede tener caracteres de control");

    const ConfigError path = ErrorOf("[Data]\nPath = C:\\MU\0X\n"sv);
    EXPECT_EQ(path.line, 2u);
    EXPECT_EQ(path.message, "[Data] Path: la ruta no puede tener caracteres de control");
}

TEST(ConfigTest, RejectsACarriageReturnWithoutANewline)
{
    const ConfigError error = ErrorOf("[Server]\nPort = 1\n; x\r[Video]\rWidth = 0\r\n");

    EXPECT_EQ(error.line, 3u);
    EXPECT_EQ(error.message, "hay un \\r sin \\n: el fin de línea es \\n o \\r\\n");
}

TEST(ConfigTest, SaysWhatIsWrongWithALine)
{
    EXPECT_EQ(ErrorOf("[Server]\n= 5\n").message, "falta el nombre de la clave");
    EXPECT_EQ(ErrorOf("[Server\n").message, "a la sección le falta el ]");
    EXPECT_EQ(ErrorOf("[Server] x\n").message, "hay texto después del ] de la sección");
    // `#` is not a comment (inih accepts it; Config.h).
    const ConfigError hash = ErrorOf("# comentario\n");
    EXPECT_EQ(hash.line, 1u);
    EXPECT_EQ(hash.message, "se esperaba [Sección] o Clave = valor");
}

// The name carries a random number: the tests run in parallel, and other builds can run the same ones.
class TempFolder
{
public:
    TempFolder()
        : m_path(std::filesystem::temp_directory_path() / ("muret-config-" + std::to_string(std::random_device{}())))
    {
        std::filesystem::create_directories(m_path);
    }
    ~TempFolder()
    {
        std::error_code error;
        std::filesystem::remove_all(m_path, error);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& Path() const
    {
        return m_path;
    }

    std::filesystem::path Write(std::string_view text, std::string_view name = "muret-client.ini") const
    {
        const std::filesystem::path file = m_path / name;
        std::ofstream(file, std::ios::binary) << text;
        return file;
    }

private:
    std::filesystem::path m_path;
};

// Changes the current folder while it lives. It goes after the TempFolder it enters, so it leaves before that one is
// deleted (on Windows the current folder is not deleted).
class CurrentFolder
{
public:
    explicit CurrentFolder(const std::filesystem::path& folder) : m_previous(std::filesystem::current_path())
    {
        std::filesystem::current_path(folder);
    }
    ~CurrentFolder()
    {
        std::error_code error;
        std::filesystem::current_path(m_previous, error);
    }
    CurrentFolder(const CurrentFolder&) = delete;
    CurrentFolder& operator=(const CurrentFolder&) = delete;

private:
    std::filesystem::path m_previous;
};

TEST(ConfigTest, AMissingDefaultFileMeansDefaults)
{
    const TempFolder exeFolder;
    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_FALSE(config.Value().server.has_value());
    EXPECT_FALSE(config.Value().dataPath.has_value());
    EXPECT_EQ(config.Value().vsync, VSyncMode::On);
}

// Without a VSync from the file or the command line, it stays on; given, it is kept, with a cap too.
TEST(ConfigTest, ResolveTurnsVSyncOnWhenNotGiven)
{
    const TempFolder exeFolder;
    const auto notGiven = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(notGiven.HasValue()) << notGiven.Error();
    EXPECT_EQ(notGiven.Value().vsync, VSyncMode::On);

    exeFolder.Write("[Video]\nVSync = off\nMaxFps = 30\n");
    const auto given = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(given.HasValue()) << given.Error();
    EXPECT_EQ(given.Value().vsync, VSyncMode::Off);
    EXPECT_EQ(given.Value().maxFps, 30);
}

TEST(ConfigTest, ResolutionOverridesTheConfig)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nWidth = 800\nHeight = 600\nDisplayMode = windowed\n");
    CommandLine commandLine;
    commandLine.resolution = Client::Platform::Resolution{1920, 1080};
    commandLine.displayMode = DisplayMode::Fullscreen;

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().width, 1920);
    EXPECT_EQ(config.Value().height, 1080);
    EXPECT_EQ(config.Value().displayMode, DisplayMode::Fullscreen);
}

// [Math] Trigonometry: the CPU's x87 where the build has it, unless the config or --trigonometry ask for the model.
TEST(ConfigTest, ReadsTheTrigonometrySource)
{
    using Client::Math::TrigonometrySource;
    const TrigonometrySource byDefault =
        Client::Math::HasX87Trigonometry() ? TrigonometrySource::X87 : TrigonometrySource::Model;
    EXPECT_EQ(ParseConfig("[Video]\nWidth = 800\n").Value().trigonometry, byDefault);
    EXPECT_EQ(ParseConfig("[Math]\nTrigonometry = model\n").Value().trigonometry, TrigonometrySource::Model);
    EXPECT_EQ(ParseConfig("[math]\ntrigonometry = X87\n").Value().trigonometry, TrigonometrySource::X87);
    const ConfigError error = ErrorOf("[Math]\nTrigonometry = fsin\n");
    EXPECT_EQ(error.line, 2u);
    EXPECT_EQ(error.message, "[Math] Trigonometry: tiene que ser model o x87");
}

TEST(ConfigTest, TrigonometryOverridesTheConfig)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Math]\nTrigonometry = x87\n");
    CommandLine commandLine;
    commandLine.trigonometry = Client::Math::TrigonometrySource::Model;

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().trigonometry, Client::Math::TrigonometrySource::Model);
}

TEST(ConfigTest, RendererOverridesTheConfig)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nRenderer = opengl\n");
    CommandLine commandLine;
    commandLine.renderer = RendererKind::Auto;

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().renderer, RendererKind::Auto);
}

TEST(ConfigTest, AMissingConfigPathIsAnError)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.configPath = exeFolder.Path() / "no-esta.ini";

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_FALSE(config.HasValue());
    EXPECT_NE(config.Error().find("no existe la config"), std::string::npos) << config.Error();
    EXPECT_NE(config.Error().find("no-esta.ini"), std::string::npos) << config.Error();
}

TEST(ConfigTest, ReadsTheConfigPath)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.configPath = exeFolder.Write("[Video]\nWidth = 800\n", "otra.ini");

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().width, 800);
}

TEST(ConfigTest, AParseErrorNamesTheFileAndTheLine)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nWidth 800\n");

    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_FALSE(config.HasValue());
    EXPECT_NE(config.Error().find("muret-client.ini, línea 2: "), std::string::npos) << config.Error();
}

TEST(ConfigTest, TheCommandLineWins)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Server]\nHost = 10.0.0.1\nPort = 44405\n[Video]\nVSync = on\n");
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"192.168.0.2", 55901};

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    ASSERT_TRUE(config.Value().server.has_value());
    EXPECT_EQ(config.Value().server->host, "192.168.0.2");
    EXPECT_EQ(config.Value().server->port, 55901);

    // --vsync off overrides a VSync = on of the config.
    exeFolder.Write("[Video]\nVSync = on\n");
    CommandLine vsyncOff;
    vsyncOff.vsync = VSyncMode::Off;
    const auto fixed = Resolve(exeFolder.Path(), vsyncOff);
    ASSERT_TRUE(fixed.HasValue()) << fixed.Error();
    EXPECT_EQ(fixed.Value().vsync, VSyncMode::Off);
}

// The launcher gives only the address: the config's build stays.
TEST(ConfigTest, TheCommandLinesServerKeepsTheConfigsBuild)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Server]\nHost = 10.0.0.1\nVersion = 09908\nSerial = ABC\n");
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"192.168.0.2", 55901};

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().build.version, PaddedText<VersionSize>("09908"));
    EXPECT_EQ(config.Value().build.serial, PaddedText<SerialSize>("ABC"));
}

// --config and --data are taken from the current folder, like any argument.
TEST(ConfigTest, ACommandLinePathIsFromTheCurrentFolder)
{
    const TempFolder exeFolder;
    const TempFolder other;
    std::filesystem::create_directories(other.Path() / "Data");
    other.Write("[Video]\nWidth = 800\n", "otra.ini");
    // It enters the temp folder instead of computing the path with relative(): on Windows the temp folder can be on
    // another drive than the current folder, and there relative() gives an empty path.
    const CurrentFolder current(other.Path());
    CommandLine commandLine;
    commandLine.configPath = std::filesystem::path("otra.ini");
    commandLine.dataPath = std::filesystem::path("Data");

    const auto resolved = Resolve(exeFolder.Path(), commandLine);

    ASSERT_TRUE(resolved.HasValue()) << resolved.Error();
    EXPECT_EQ(resolved.Value().width, 800);
    EXPECT_EQ(resolved.Value().dataPath, commandLine.dataPath);
}

TEST(ConfigTest, AConfigPathThatIsAFolderIsAnError)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.configPath = exeFolder.Path();
    const auto folder = Resolve(exeFolder.Path(), commandLine);
    ASSERT_FALSE(folder.HasValue());
    EXPECT_NE(folder.Error().find("no es un archivo"), std::string::npos) << folder.Error();

    // A muret-client.ini folder next to the executable, too.
    std::filesystem::create_directories(exeFolder.Path() / "muret-client.ini");
    const auto byDefault = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_FALSE(byDefault.HasValue());
    EXPECT_NE(byDefault.Error().find("no es un archivo"), std::string::npos) << byDefault.Error();
}

TEST(ConfigTest, AConfigLongerThanTheCapIsAnError)
{
    const TempFolder exeFolder;
    exeFolder.Write(std::string(Client::App::MaxConfigBytes, ';'));
    ASSERT_TRUE(Resolve(exeFolder.Path(), CommandLine{}).HasValue());

    exeFolder.Write(std::string(Client::App::MaxConfigBytes + 1, ';'));
    const auto config = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_FALSE(config.HasValue());
    EXPECT_NE(config.Error().find("pasa de 65536 bytes"), std::string::npos) << config.Error();
}

// Resolve's order: the file, ParseConfig and only then the folder.
TEST(ConfigTest, ResolveStopsAtTheFirstErrorInOrder)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.dataPath = exeFolder.Path() / "Data-que-no-esta";

    exeFolder.Write("[Video]\nWidth 800\n");
    const auto parse = Resolve(exeFolder.Path(), commandLine);
    ASSERT_FALSE(parse.HasValue());
    EXPECT_NE(parse.Error().find("línea 2"), std::string::npos) << parse.Error();

    exeFolder.Write("[Video]\nPacing = original\n");
    const auto removed = Resolve(exeFolder.Path(), commandLine);
    ASSERT_FALSE(removed.HasValue());
    EXPECT_NE(removed.Error().find("línea 2"), std::string::npos) << removed.Error();
    EXPECT_NE(removed.Error().find("Pacing"), std::string::npos) << removed.Error();
}

// The 02 test and Q-C35: the original exited without a warning if it did not find its files.
TEST(ConfigTest, AMissingDataFolderNamesIt)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.dataPath = exeFolder.Path() / "Data-que-no-esta";

    const auto config = Resolve(exeFolder.Path(), commandLine);

    ASSERT_FALSE(config.HasValue());
    EXPECT_NE(config.Error().find("no existe la carpeta de datos"), std::string::npos) << config.Error();
    EXPECT_NE(config.Error().find("Data-que-no-esta"), std::string::npos) << config.Error();

    // A file is not a folder, and it says so.
    commandLine.dataPath = exeFolder.Write("[Video]\n");
    const auto file = Resolve(exeFolder.Path(), commandLine);
    ASSERT_FALSE(file.HasValue());
    EXPECT_NE(file.Error().find("no es una carpeta"), std::string::npos) << file.Error();
}

TEST(ConfigTest, ARelativePathIsFromTheExeFolder)
{
    const TempFolder exeFolder;
    std::filesystem::create_directories(exeFolder.Path() / "Data");
    exeFolder.Write("[Data]\nPath = Data\n[Log]\nPath = muret.log\n");

    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().dataPath, exeFolder.Path() / "Data");
    EXPECT_EQ(config.Value().logPath, exeFolder.Path() / "muret.log");
}

TEST(ConfigTest, NoDataFolderIsNotAnError)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nWidth = 800\n");

    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_FALSE(config.Value().dataPath.has_value());
}

// [Video] FontFile and BoldFontFile (question 8 of the CL5 plan): FreeType's fonts, paths like [Data]'s. Without them
// they stay empty; what the client does without FontFile is CL5.3's search in Platform, not the config's.
TEST(ConfigTest, ReadsTheFontFiles)
{
    const auto config = ParseConfig("[Video]\nFontFile = \"fuentes/letra.ttf\"\nBoldFontFile = negrita.ttf\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().fontFile, std::filesystem::path("fuentes/letra.ttf"));
    EXPECT_EQ(config.Value().boldFontFile, std::filesystem::path("negrita.ttf"));

    const auto empty = ParseConfig("");
    ASSERT_TRUE(empty.HasValue());
    EXPECT_FALSE(empty.Value().fontFile.has_value());
    EXPECT_FALSE(empty.Value().boldFontFile.has_value());

    const auto onlyRegular = ParseConfig("[Video]\nFontFile = letra.ttf\n");
    ASSERT_TRUE(onlyRegular.HasValue());
    EXPECT_TRUE(onlyRegular.Value().fontFile.has_value());
    EXPECT_FALSE(onlyRegular.Value().boldFontFile.has_value());

    EXPECT_EQ(ErrorOf("[Video]\nFontFile = \"\"\n").message, "[Video] FontFile: la ruta está vacía");
}

// Like [Data] and [Log]: from the executable's folder. Resolve does not check that they exist: FreeTypeRasterizer::Open
// gives the error of a missing file, with the path.
TEST(ConfigTest, ARelativeFontFileIsFromTheExeFolder)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nFontFile = letra.ttf\nBoldFontFile = negrita.ttf\n");

    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_TRUE(config.HasValue()) << config.Error();
    EXPECT_EQ(config.Value().fontFile, exeFolder.Path() / "letra.ttf");
    EXPECT_EQ(config.Value().boldFontFile, exeFolder.Path() / "negrita.ttf");
}

// CL4 asks for it, when connecting.
TEST(ConfigTest, NoHostIsNotAnError)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Server]\nPort = 55901\n");

    const auto config = Resolve(exeFolder.Path(), CommandLine{});

    ASSERT_TRUE(config.HasValue()) << config.Error();
    ASSERT_TRUE(config.Value().server.has_value());
    EXPECT_TRUE(config.Value().server->host.empty());
}

// Main connects only with a host (the CL4 plan, CL4.4): a [Server] with only the port is not enough.
TEST(ConfigTest, OnlyThePortIsNotAServerHost)
{
    const auto config = ParseConfig("[Server]\nPort = 55901\n");

    ASSERT_TRUE(config.HasValue());
    ASSERT_TRUE(config.Value().server.has_value());
    EXPECT_FALSE(HasServerHost(config.Value()));
}

// Without [Server], or with an empty host, neither.
TEST(ConfigTest, AnEmptyHostIsNotAServerHost)
{
    ClientConfig config;
    EXPECT_FALSE(HasServerHost(config));

    config.server = ServerAddress{"", DefaultConnectPort};
    EXPECT_FALSE(HasServerHost(config));
}

TEST(ConfigTest, AHostIsAServerHost)
{
    const auto config = ParseConfig("[Server]\nHost = 10.0.0.1\n");

    ASSERT_TRUE(config.HasValue());
    EXPECT_TRUE(HasServerHost(config.Value()));
}

// --auto-login (CL5.5) is for entering a server: without a host, from the config or from /u /p, there is nothing to
// enter, and Resolve says so before opening the window.
TEST(ConfigTest, AutoLoginNeedsAServer)
{
    const TempFolder exeFolder;
    CommandLine commandLine;
    commandLine.autoLogin = true;

    const auto withoutHost = Resolve(exeFolder.Path(), commandLine);
    ASSERT_FALSE(withoutHost.HasValue());
    EXPECT_NE(withoutHost.Error().find("--auto-login needs a server"), std::string::npos) << withoutHost.Error();

    exeFolder.Write("[Server]\nHost = 10.0.0.1\n");
    EXPECT_TRUE(Resolve(exeFolder.Path(), commandLine).HasValue());

    const TempFolder empty;
    commandLine.connect = ServerAddress{"10.0.0.2", 44405};
    EXPECT_TRUE(Resolve(empty.Path(), commandLine).HasValue());
}

// [Video] MaxFps, the normal mode's FPS cap: 0 (no cap, the default), or 25 to 1000.
TEST(ConfigTest, ReadsMaxFps)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().maxFps, 0);
    for (const int maxFps : {0, MinFpsLimit, 144, MaxFpsLimit})
    {
        const auto config = ParseConfig("[Video]\nMaxFps = " + std::to_string(maxFps) + "\n");
        ASSERT_TRUE(config.HasValue()) << maxFps;
        EXPECT_EQ(config.Value().maxFps, maxFps);
    }
}

// 1 would last MaxFrameTime and always be clamped: the lowest is MinFpsLimit.
TEST(ConfigTest, RejectsAMaxFpsOutOfRange)
{
    for (const std::string_view maxFps : {"1001", "99999999999", "1", "24"})
    {
        EXPECT_EQ(ErrorOf("[Video]\nMaxFps = " + std::string(maxFps) + "\n").message,
                  "[Video] MaxFps: va de 25 a 1000, o 0 (sin tope)")
            << maxFps;
    }
    EXPECT_EQ(ErrorOf("[Video]\nMaxFps = -1\n").message, "[Video] MaxFps: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Video]\nMaxFps = 60fps\n").message, "[Video] MaxFps: tiene que ser un número");
}

// --max-fps overrides the config, also with 0 (no cap).
TEST(ConfigTest, TheCommandLineMaxFpsWins)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nMaxFps = 144\n");
    const auto fromConfig = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(fromConfig.HasValue()) << fromConfig.Error();
    EXPECT_EQ(fromConfig.Value().maxFps, 144);

    for (const int maxFps : {60, 0})
    {
        CommandLine commandLine;
        commandLine.maxFps = maxFps;
        const auto resolved = Resolve(exeFolder.Path(), commandLine);
        ASSERT_TRUE(resolved.HasValue()) << resolved.Error();
        EXPECT_EQ(resolved.Value().maxFps, maxFps);
    }
}

// [Video] RenderScale, the share of the window the 3D is drawn at: 50 to 100, 100 by default (MuMain's RenderScale).
TEST(ConfigTest, ReadsRenderScale)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().renderScale, 100);
    for (const int renderScale : {50, 75, 100})
    {
        const auto config = ParseConfig("[Video]\nRenderScale = " + std::to_string(renderScale) + "\n");
        ASSERT_TRUE(config.HasValue()) << renderScale;
        EXPECT_EQ(config.Value().renderScale, renderScale);
    }
}

TEST(ConfigTest, RejectsARenderScaleOutOfRange)
{
    for (const std::string_view renderScale : {"49", "101", "0", "99999999999"})
    {
        EXPECT_EQ(ErrorOf("[Video]\nRenderScale = " + std::string(renderScale) + "\n").message,
                  "[Video] RenderScale: va de 50 a 100")
            << renderScale;
    }
    EXPECT_EQ(ErrorOf("[Video]\nRenderScale = -1\n").message, "[Video] RenderScale: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Video]\nRenderScale = 75%\n").message, "[Video] RenderScale: tiene que ser un número");
}

// --render-scale overrides the config.
TEST(ConfigTest, TheCommandLineRenderScaleWins)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nRenderScale = 75\n");
    const auto fromConfig = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(fromConfig.HasValue()) << fromConfig.Error();
    EXPECT_EQ(fromConfig.Value().renderScale, 75);

    CommandLine commandLine;
    commandLine.renderScale = 50;
    const auto resolved = Resolve(exeFolder.Path(), commandLine);
    ASSERT_TRUE(resolved.HasValue()) << resolved.Error();
    EXPECT_EQ(resolved.Value().renderScale, 50);
}

// [Video] Sharpness, how much RCAS sharpens the 3D: 0 to 100, 0 by default (MuMain's Sharpness).
TEST(ConfigTest, ReadsSharpness)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().sharpness, 0);
    for (const int sharpness : {0, 50, 100})
    {
        const auto config = ParseConfig("[Video]\nSharpness = " + std::to_string(sharpness) + "\n");
        ASSERT_TRUE(config.HasValue()) << sharpness;
        EXPECT_EQ(config.Value().sharpness, sharpness);
    }
}

TEST(ConfigTest, RejectsASharpnessOutOfRange)
{
    for (const std::string_view sharpness : {"101", "99999999999"})
    {
        EXPECT_EQ(ErrorOf("[Video]\nSharpness = " + std::string(sharpness) + "\n").message,
                  "[Video] Sharpness: va de 0 a 100")
            << sharpness;
    }
    EXPECT_EQ(ErrorOf("[Video]\nSharpness = -1\n").message, "[Video] Sharpness: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Video]\nSharpness = 50%\n").message, "[Video] Sharpness: tiene que ser un número");
}

// [Experimental]: off until the player turns them on, and then with every effect not turned off.
TEST(ConfigTest, TheModernGraphicsAreOffByDefault)
{
    const auto config = ParseConfig("");
    ASSERT_TRUE(config.HasValue());
    EXPECT_EQ(config.Value().modernGraphics, ModernGraphics{});
    EXPECT_FALSE(config.Value().modernGraphics.Drawn().Any());
}

TEST(ConfigTest, ReadsTheModernGraphicsAndTheEffectsLeftOut)
{
    const auto config = ParseConfig("[Experimental]\nModernGraphics = 1\nRealShadows = 0\nMapColors = 0\n");
    ASSERT_TRUE(config.HasValue());
    SceneEffects expected = EverySceneEffect;
    expected.shadows = false;
    expected.grading = false;
    EXPECT_EQ(config.Value().modernGraphics.Drawn(), expected);
}

TEST(ConfigTest, RejectsAModernGraphicsSwitchThatIsNot0Or1)
{
    EXPECT_EQ(ErrorOf("[Experimental]\nModernGraphics = si\n").message,
              "[Experimental] ModernGraphics: tiene que ser 0 o 1");
    EXPECT_EQ(ErrorOf("[Experimental]\nLightGlow = 2\n").message, "[Experimental] LightGlow: tiene que ser 0 o 1");
}

// They need SDL GPU: on, they take OpenGL's place as auto does, and --renderer still wins.
TEST(ConfigTest, TheModernGraphicsTryTheGpuFirst)
{
    using enum RendererKind;
    const TempFolder exeFolder;
    const auto rendererOf = [&exeFolder](std::string_view text, std::optional<RendererKind> asked)
    {
        exeFolder.Write(std::string(text));
        CommandLine commandLine;
        commandLine.renderer = asked;
        const auto config = Resolve(exeFolder.Path(), commandLine);
        EXPECT_TRUE(config.HasValue());
        return config.Value().renderer;
    };
    EXPECT_EQ(rendererOf("[Experimental]\nModernGraphics = 1\n", std::nullopt), Auto);
    EXPECT_EQ(rendererOf("[Video]\nRenderer = opengl\n[Experimental]\nModernGraphics = 1\n", std::nullopt), Auto);
    EXPECT_EQ(rendererOf("[Video]\nRenderer = gpu\n[Experimental]\nModernGraphics = 1\n", std::nullopt), Gpu);
    EXPECT_EQ(rendererOf("[Experimental]\nModernGraphics = 1\n", OpenGl), OpenGl);
    EXPECT_EQ(rendererOf("[Experimental]\nModernGraphics = 0\n", std::nullopt), OpenGl);
}

// --sharpness overrides the config.
TEST(ConfigTest, TheCommandLineSharpnessWins)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nSharpness = 75\n");
    const auto fromConfig = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(fromConfig.HasValue()) << fromConfig.Error();
    EXPECT_EQ(fromConfig.Value().sharpness, 75);

    CommandLine commandLine;
    commandLine.sharpness = 25;
    const auto resolved = Resolve(exeFolder.Path(), commandLine);
    ASSERT_TRUE(resolved.HasValue()) << resolved.Error();
    EXPECT_EQ(resolved.Value().sharpness, 25);
}

// [Video] InterfaceScale, how much the player grows or shrinks the interface: 75 to 150, 100 by default (MuMain's
// [UI] UIScalePercent, ADR 0031 decision 10).
TEST(ConfigTest, TheInterfaceScaleDefaultsTo100)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().interfaceScale, 100);
}

TEST(ConfigTest, ReadsTheInterfaceScale)
{
    for (const int interfaceScale : {75, 115, 150})
    {
        const auto config = ParseConfig("[Video]\nInterfaceScale = " + std::to_string(interfaceScale) + "\n");
        ASSERT_TRUE(config.HasValue()) << interfaceScale;
        EXPECT_EQ(config.Value().interfaceScale, interfaceScale);
    }
}

TEST(ConfigTest, RejectsAnInterfaceScaleOutOfRange)
{
    for (const std::string_view interfaceScale : {"74", "151", "0", "99999999999"})
    {
        EXPECT_EQ(ErrorOf("[Video]\nInterfaceScale = " + std::string(interfaceScale) + "\n").message,
                  "[Video] InterfaceScale: va de 75 a 150")
            << interfaceScale;
    }
    EXPECT_EQ(ErrorOf("[Video]\nInterfaceScale = -1\n").message, "[Video] InterfaceScale: tiene que ser un número");
    EXPECT_EQ(ErrorOf("[Video]\nInterfaceScale = 90%\n").message, "[Video] InterfaceScale: tiene que ser un número");
}

// --interface-scale overrides the config.
TEST(ConfigTest, TheCommandLineInterfaceScaleWins)
{
    const TempFolder exeFolder;
    exeFolder.Write("[Video]\nInterfaceScale = 125\n");
    const auto fromConfig = Resolve(exeFolder.Path(), CommandLine{});
    ASSERT_TRUE(fromConfig.HasValue()) << fromConfig.Error();
    EXPECT_EQ(fromConfig.Value().interfaceScale, 125);

    CommandLine commandLine;
    commandLine.interfaceScale = 90;
    const auto resolved = Resolve(exeFolder.Path(), commandLine);
    ASSERT_TRUE(resolved.HasValue()) << resolved.Error();
    EXPECT_EQ(resolved.Value().interfaceScale, 90);
}

// [Audio] Volume and [Video] ItemGlow, which the options panel saves: without them the game starts as the original,
// with the volume at 5 (0x7d3a118 when the registry has none) and the glow at 4 (0x6c9dcc).
TEST(ConfigTest, TheVolumeDefaultsTo5)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().volume, 5);
}

TEST(ConfigTest, TheItemGlowDefaultsTo4)
{
    const auto defaults = ParseConfig("");
    ASSERT_TRUE(defaults.HasValue());
    EXPECT_EQ(defaults.Value().itemGlow, 4);
}

TEST(ConfigTest, ReadsTheVolume)
{
    for (const int volume : {0, 7, 9})
    {
        const auto config = ParseConfig("[Audio]\nVolume = " + std::to_string(volume) + "\n");
        ASSERT_TRUE(config.HasValue()) << volume;
        EXPECT_EQ(config.Value().volume, volume);
    }
}

TEST(ConfigTest, ReadsTheItemGlow)
{
    for (const int glow : {0, 2, 4})
    {
        const auto config = ParseConfig("[Video]\nItemGlow = " + std::to_string(glow) + "\n");
        ASSERT_TRUE(config.HasValue()) << glow;
        EXPECT_EQ(config.Value().itemGlow, glow);
    }
}

TEST(ConfigTest, RejectsAVolumeOutOfRange)
{
    for (const std::string_view volume : {"10", "99999999999"})
    {
        EXPECT_EQ(ErrorOf("[Audio]\nVolume = " + std::string(volume) + "\n").message, "[Audio] Volume: va de 0 a 9")
            << volume;
    }
    EXPECT_EQ(ErrorOf("[Audio]\nVolume = -1\n").message, "[Audio] Volume: tiene que ser un número");
}

TEST(ConfigTest, RejectsAnItemGlowOutOfRange)
{
    EXPECT_EQ(ErrorOf("[Video]\nItemGlow = 5\n").message, "[Video] ItemGlow: va de 0 a 4");
    EXPECT_EQ(ErrorOf("[Video]\nItemGlow = alto\n").message, "[Video] ItemGlow: tiene que ser un número");
}

TEST(ConfigTest, ReadsTheLanguage)
{
    const auto config = ParseConfig("[Interface]\nLanguage = es\n");

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_EQ(config.Value().language, "es");
    EXPECT_TRUE(config.Value().warnings.empty());
}

// The code names the catalog's file, so it is kept as the client writes it.
TEST(ConfigTest, TheLanguageIsReadInAnyCase)
{
    const auto config = ParseConfig("[interface]\nlanguage = ES\n");

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_EQ(config.Value().language, "es");
}

TEST(ConfigTest, TheLanguageDefaultsToEnglish)
{
    const auto config = ParseConfig("");

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_EQ(config.Value().language, "en");
    EXPECT_TRUE(config.Value().warnings.empty());
}

TEST(ConfigTest, ALanguageTheClientDoesNotHaveIsAWarningAndEnglish)
{
    const auto config = ParseConfig("[Interface]\nLanguage = fr\n");

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_EQ(config.Value().language, "en");
    ASSERT_EQ(config.Value().warnings.size(), 1u);
    EXPECT_NE(config.Value().warnings.front().find("[Interface] Language"), std::string::npos);
    EXPECT_NE(config.Value().warnings.front().find("\"fr\""), std::string::npos);
    EXPECT_NE(config.Value().warnings.front().find("en, es"), std::string::npos);
}

// Like MuMain's FpsCap: with VSync the swap already paces to the refresh.
TEST(ConfigTest, TheFpsCapIsOnlyForVSyncOff)
{
    EXPECT_EQ(EffectiveMaxFps(60, VSyncMode::Off), 60);
    EXPECT_EQ(EffectiveMaxFps(60, VSyncMode::On), 0);
    EXPECT_EQ(EffectiveMaxFps(60, VSyncMode::Adaptive), 0);
    EXPECT_EQ(EffectiveMaxFps(0, VSyncMode::Off), 0);
}
} // namespace
