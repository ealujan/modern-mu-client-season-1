#include "Gui/Languages.h"
#include "App/Startup.h"

#include "App/CommandLine.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"
#include "Core/PathText.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ServerAddress.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Protocol/Session/MainCheck.h"
#include "Render/InterfaceScale.h"

#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFile.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Client::App's startup phase: the command line, the config next to the executable and, with a host, the keys and the
// environment's account. The environment is a fake that records what it is asked.
namespace
{
using Client::App::CommandLine;
using Client::App::LogConfigWarnings;
using Client::App::LogPathOf;
using Client::App::ParseArguments;
using Client::App::PrintTheEarlyExit;
using Client::App::RawCommandLineOf;
using Client::App::ReadStartup;
using Client::App::Startup;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::Unexpected;
using Client::FrontEnd::EnvironmentLookup;
using Client::FrontEnd::ServerAddress;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Tests::RecordingSink;
using Client::Tests::ScopedInterfaceScale;
using Client::Tests::TemporaryFolder;

constexpr std::string_view Version = "9.9.9";

// An environment without variables, which records the names it is asked.
EnvironmentLookup EmptyEnvironment(std::vector<std::string>& asked)
{
    return [&asked](std::string_view name) -> std::optional<std::string>
    {
        asked.emplace_back(name);
        return std::nullopt;
    };
}

bool Contains(const std::vector<std::string>& lines, std::string_view part)
{
    for (const std::string& line : lines)
    {
        if (line.find(part) != std::string::npos)
            return true;
    }
    return false;
}

TEST(StartupTest, TheArgumentsStartAfterTheProgramsName)
{
    char program[] = "Main";
    char frames[] = "--frames";
    char five[] = "5";
    const std::array<char*, 3> argv{program, frames, five};

    const auto parsed = ParseArguments(argv, Version);

    ASSERT_TRUE(parsed.HasValue());
    EXPECT_EQ(parsed.Value().maxFrames, 5u);
}

TEST(StartupTest, TheVersionEndsTheStartWithItsText)
{
    char program[] = "Main";
    char version[] = "--version";
    const std::array<char*, 2> argv{program, version};

    const auto parsed = ParseArguments(argv, Version);

    ASSERT_FALSE(parsed.HasValue());
    EXPECT_EQ(parsed.Error().exitCode, EXIT_SUCCESS);
    EXPECT_NE(parsed.Error().text.find(Version), std::string::npos) << parsed.Error().text;
}

TEST(StartupTest, TheEarlyExitGoesToStdoutOnSuccessAndToStderrOtherwise)
{
    const Client::Tests::TemporaryFile output = Client::Tests::OpenTemporaryFile();
    const Client::Tests::TemporaryFile errors = Client::Tests::OpenTemporaryFile();
    ASSERT_NE(output, nullptr);
    ASSERT_NE(errors, nullptr);

    EXPECT_EQ(PrintTheEarlyExit({.text = "la ayuda\n", .exitCode = EXIT_SUCCESS}, output.get(), errors.get()),
              EXIT_SUCCESS);
    EXPECT_EQ(PrintTheEarlyExit({.text = "mal uso\n", .exitCode = 2}, output.get(), errors.get()), 2);

    EXPECT_EQ(Client::Tests::ReadAll(output.get()), "la ayuda\n");
    EXPECT_EQ(Client::Tests::ReadAll(errors.get()), "mal uso\n");
}

// 0x4ad4a0's GetCommandLineA: the program and its arguments, one space apart.
TEST(StartupTest, TheRawCommandLineJoinsTheArgumentsWithSpaces)
{
    char program[] = "main.exe";
    char connect[] = "connect";
    char host[] = "/u127.0.0.1";
    const std::array<char*, 3> argv{program, connect, host};

    EXPECT_EQ(RawCommandLineOf(argv), "main.exe connect /u127.0.0.1");
    EXPECT_EQ(RawCommandLineOf(std::span<char* const>(argv).first(1)), "main.exe");
}

TEST(StartupTest, WithoutAHostItReadsOnlyTheConfig)
{
    const TemporaryFolder folder("startup-sin-host");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;

    const auto startup = ReadStartup(CommandLine{}, folder.Path(), "main.exe", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value());
    EXPECT_EQ(startup->folder, folder.Path());
    EXPECT_FALSE(startup->server.has_value());
    EXPECT_TRUE(asked.empty());
    EXPECT_TRUE(sink.lines.empty());
}

// Without [Interface] Language, the first of the system's languages that the client has; English with none.
TEST(StartupTest, TheFirstLanguageIsTheFirstOfTheSystemsThatTheClientHas)
{
    const auto first = [](std::initializer_list<std::string> preferred)
    { return std::string(Client::GameGui::LanguageOfTheSystem(std::vector<std::string>(preferred))); };

    EXPECT_EQ(first({}), "en");
    EXPECT_EQ(first({"de", "fr"}), "en");
    EXPECT_EQ(first({"de", "es", "en"}), "es");
    EXPECT_EQ(first({"en", "es"}), "en");
    EXPECT_EQ(first({"ES"}), "es");
    // With its country, as some systems write it.
    EXPECT_EQ(first({"es_AR"}), "es");
    EXPECT_EQ(first({"es-419"}), "es");
    EXPECT_EQ(first({"", "es"}), "es");
}

// The language ReadStartup leaves, with `ini` next to the executable ("" for none) and a system in Spanish.
std::string StartLanguage(const std::string& ini, std::vector<std::string>& warnings)
{
    const TemporaryFolder folder("startup-language");
    if (!ini.empty())
        std::ofstream(folder.Path() / "muret-client.ini") << ini;
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    const std::vector<std::string> system{"es"};

    const auto startup = ReadStartup(CommandLine{}, folder.Path(), "main.exe", EmptyEnvironment(asked), system, log);

    EXPECT_TRUE(startup.has_value());
    if (!startup)
        return {};
    warnings = startup->config.warnings;
    return startup->config.language;
}

TEST(StartupTest, TheInisLanguageWinsOverTheSystems)
{
    std::vector<std::string> warnings;

    EXPECT_EQ(StartLanguage("", warnings), "es");
    EXPECT_EQ(StartLanguage("[Audio]\nSoundOnOff = 0\n", warnings), "es");
    EXPECT_EQ(StartLanguage("[Interface]\nLanguage = en\n", warnings), "en");
    EXPECT_TRUE(warnings.empty());
    // A wrong one too: English and its warning.
    EXPECT_EQ(StartLanguage("[Interface]\nLanguage = fr\n", warnings), "en");
    EXPECT_EQ(warnings.size(), 1u);
}

// [Video] InterfaceScale reaches the engine before the window is laid out (ADR 0031 decision 10).
TEST(StartupTest, TheInterfaceScaleIsSetForTheLayouts)
{
    const TemporaryFolder folder("startup-interface-scale");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    const ScopedInterfaceScale restored(Client::Render::DefaultInterfaceScalePercent);
    CommandLine commandLine;
    commandLine.interfaceScale = 125;

    const auto startup = ReadStartup(commandLine, folder.Path(), "main.exe", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value());
    EXPECT_EQ(Client::Render::InterfaceScalePercent(), 125);
}

// SDL could not give the executable's folder: a warning, and the config is looked up from the current one.
TEST(StartupTest, WithoutTheExecutablesFolderItWarnsFirst)
{
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    const TemporaryFolder folder("startup-config");
    commandLine.configPath = folder.Path() / "no-hay.ini";

    const auto startup = ReadStartup(commandLine, Unexpected(std::string("SDL no sabe la carpeta")), "main.exe",
                                     EmptyEnvironment(asked), {}, log);

    EXPECT_FALSE(startup.has_value());
    ASSERT_EQ(sink.lines.size(), 2u);
    EXPECT_EQ(sink.levels[0], LogLevel::Warning);
    EXPECT_EQ(sink.lines[0], "[warning] SDL no sabe la carpeta; busco la config y el log en la carpeta actual");
    EXPECT_EQ(sink.levels[1], LogLevel::Error);
    EXPECT_NE(sink.lines[1].find("no-hay.ini"), std::string::npos) << sink.lines[1];
}

// --auto-login reads the account first: without the variables, both are named and the keys are not read.
TEST(StartupTest, AutoLoginWithoutTheVariablesNamesBoth)
{
    const TemporaryFolder folder("startup-auto-login");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.autoLogin = true;

    const auto startup = ReadStartup(commandLine, folder.Path(), "main.exe", EmptyEnvironment(asked), {}, log);

    EXPECT_FALSE(startup.has_value());
    EXPECT_FALSE(asked.empty());
    EXPECT_TRUE(Contains(sink.lines, "falta MU_CLIENT_ACCOUNT; falta MU_CLIENT_PASSWORD"));
}

class StartupWithDataTest : public Client::Tests::GoldenDataTest
{
};

// With a host and without --auto-login: the keys of the data folder, the main check file from the command line, and
// the environment untouched.
TEST_F(StartupWithDataTest, AHostReadsTheKeysAndTheMainCheckFile)
{
    const TemporaryFolder folder("startup-con-host");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = m_dataRoot;

    const auto startup =
        ReadStartup(commandLine, folder.Path(), "C:\\MU\\main.exe connect", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value()) << (sink.lines.empty() ? "" : sink.lines.back());
    ASSERT_TRUE(startup->server.has_value());
    EXPECT_EQ(startup->server->connectServer.host, "127.0.0.1");
    EXPECT_EQ(startup->server->connectServer.port, 44405);
    EXPECT_FALSE(startup->server->credentials.has_value());
    EXPECT_EQ(startup->server->mainCheckFile,
              Client::Core::PathFromUtf8(Client::Protocol::Session::MainCheckFileName("C:\\MU\\main.exe connect")));
    EXPECT_TRUE(asked.empty());
}

TEST_F(StartupWithDataTest, TheServersBuildComesFromTheConfig)
{
    const TemporaryFolder folder("startup-build");
    std::ofstream(folder.Path() / "muret-client.ini") << "[Server]\nVersion = 0.99.08\nSerial = ABC\n";
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = m_dataRoot;

    const auto startup = ReadStartup(commandLine, folder.Path(), "main.exe", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value()) << (sink.lines.empty() ? "" : sink.lines.back());
    ASSERT_TRUE(startup->server.has_value());
    EXPECT_EQ(startup->server->build.version, PaddedText<VersionSize>("09908"));
    EXPECT_EQ(startup->server->build.serial, PaddedText<SerialSize>("ABC"));
}

TEST_F(StartupWithDataTest, AMainCheckFileNameWithALetterOutsideAsciiStaysUtf8)
{
    const TemporaryFolder folder("startup-nombre-utf8");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = m_dataRoot;

    const auto startup =
        ReadStartup(commandLine, folder.Path(), "C:\\MU\\m\xC3\xBC.exe connect", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value());
    ASSERT_TRUE(startup->server.has_value());
    EXPECT_EQ(startup->server->mainCheckFile, Client::Core::PathFromUtf8("m\xC3\xBC.exe"));
}

#ifdef _WIN32
// The arguments are UTF-8 on Windows (PathFromArgument), so a stray byte has no path.
TEST_F(StartupWithDataTest, AMainCheckFileNameThatIsNotUtf8LeavesThePathEmpty)
{
    const TemporaryFolder folder("startup-nombre-roto");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = m_dataRoot;

    const auto startup =
        ReadStartup(commandLine, folder.Path(), "C:\\MU\\m\xFF.exe connect", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value());
    ASSERT_TRUE(startup->server.has_value());
    EXPECT_TRUE(startup->server->mainCheckFile.empty());
}
#else
// Elsewhere the argument is the file system's bytes and the path keeps them.
TEST_F(StartupWithDataTest, AMainCheckFileNameThatIsNotUtf8KeepsItsBytes)
{
    const TemporaryFolder folder("startup-nombre-bytes");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = m_dataRoot;

    const auto startup =
        ReadStartup(commandLine, folder.Path(), "C:\\MU\\m\xFF.exe connect", EmptyEnvironment(asked), {}, log);

    ASSERT_TRUE(startup.has_value());
    ASSERT_TRUE(startup->server.has_value());
    EXPECT_EQ(startup->server->mainCheckFile, std::filesystem::path("m\xFF.exe"));
}
#endif

TEST(StartupTest, AHostWithoutTheKeysSaysWhichAreMissing)
{
    const TemporaryFolder folder("startup-sin-claves");
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> asked;
    CommandLine commandLine;
    commandLine.connect = ServerAddress{"127.0.0.1", 44405};
    commandLine.dataPath = folder.Path();

    const auto startup = ReadStartup(commandLine, folder.Path(), "main.exe", EmptyEnvironment(asked), {}, log);

    EXPECT_FALSE(startup.has_value());
    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_EQ(sink.levels[0], LogLevel::Error);
    EXPECT_NE(sink.lines[0].find("Enc1.dat"), std::string::npos) << sink.lines[0];
}

// The config is read before the log's file is open, so what it warns about waits for it.
TEST(StartupTest, TheConfigsWarningsAreForTheLog)
{
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    Startup startup;
    startup.config.warnings = {"[Interface] Language", "another"};

    LogConfigWarnings(startup, log);

    EXPECT_EQ(sink.lines, (std::vector<std::string>{"[warning] [Interface] Language", "[warning] another"}));
}

TEST(StartupTest, TheLogGoesNextToTheExecutableUnlessTheConfigSaysWhere)
{
    Startup startup;
    startup.folder = "carpeta";
    EXPECT_EQ(LogPathOf(startup), std::filesystem::path("carpeta") / "muret-client.log");

    startup.config.logPath = "otro/log.txt";
    EXPECT_EQ(LogPathOf(startup), std::filesystem::path("otro/log.txt"));
}
} // namespace
