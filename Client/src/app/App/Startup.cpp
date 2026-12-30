#include "App/Startup.h"

#include "App/CommandLine.h"
#include "App/CommandLineSystem.h"
#include "App/Config.h"
#include "Core/ConsoleText.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/Languages.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ServerAddress.h"
#include "Math/X87Trigonometry.h"
#include "Protocol/Session/MainCheck.h"
#include "Render/InterfaceScale.h"
#include "Session/ConnectionKeyFiles.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::App
{
Core::Expected<CommandLine, CommandLineExit> ParseArguments(std::span<char* const> argv, std::string_view version)
{
    std::vector<std::string_view> arguments;
    for (const char* argument : argv.subspan(argv.empty() ? 0 : 1))
    {
        arguments.emplace_back(argument);
    }
    return ParseCommandLine(arguments, version);
}

int PrintTheEarlyExit(const CommandLineExit& exit, std::FILE* output, std::FILE* errors)
{
    Core::WriteText(exit.exitCode == EXIT_SUCCESS ? output : errors, exit.text);
    return exit.exitCode;
}

std::string RawCommandLineOf(std::span<char* const> argv)
{
    std::string rawCommandLine;
    for (std::size_t i = 0; i < argv.size(); ++i)
    {
        if (i > 0)
        {
            rawCommandLine += ' ';
        }
        rawCommandLine += argv[i];
    }
    return rawCommandLine;
}

std::optional<ServerStartup> ReadServerStartup(const ClientConfig& config, bool autoLogin,
                                               const FrontEnd::EnvironmentLookup& environment, Core::Log& log)
{
    std::optional<FrontEnd::Credentials> credentials;
    if (autoLogin)
    {
        auto read = FrontEnd::ReadCredentials(environment, config.serverText);
        if (!read.HasValue())
        {
            log.Error("{}", read.Error());
            return std::nullopt;
        }
        credentials = std::move(read).Value();
    }
    const auto keys = Session::LoadConnectionKeys(config.dataPath);
    if (!keys.HasValue())
    {
        log.Error("{}", keys.Error());
        return std::nullopt;
    }
    return ServerStartup{.connectServer = config.server.value_or(FrontEnd::ServerAddress{}),
                         .credentials = std::move(credentials),
                         .keys = keys.Value(),
                         .mainCheckFile = {},
                         .build = config.build};
}

std::optional<Startup> ReadStartup(CommandLine commandLine,
                                   const Core::Expected<std::filesystem::path, std::string>& exeFolder,
                                   std::string_view rawCommandLine, const FrontEnd::EnvironmentLookup& environment,
                                   std::span<const std::string> systemLanguages, Core::Log& log)
{
    if (!exeFolder.HasValue())
    {
        log.Warning("{}; busco la config y el log en la carpeta actual", exeFolder.Error());
    }
    const std::filesystem::path folder = exeFolder.HasValue() ? exeFolder.Value() : std::filesystem::path();
    auto config = Resolve(folder, commandLine);
    if (!config.HasValue())
    {
        log.Error("{}", config.Error());
        return std::nullopt;
    }
    if (!config.Value().languageGiven)
        config.Value().language = GameGui::LanguageOfTheSystem(systemLanguages);
    Math::UseTrigonometrySource(config.Value().trigonometry);
    // Before the window: its first layout and every one after read it (ADR 0031 decision 10).
    Render::SetInterfaceScalePercent(config.Value().interfaceScale);
    std::optional<ServerStartup> server;
    if (HasServerHost(config.Value()))
    {
        server = ReadServerStartup(config.Value(), commandLine.autoLogin, environment, log);
        if (!server)
        {
            return std::nullopt;
        }
        // A name the system cannot take leaves the path empty: the session answers the sum 0 with its warning.
        server->mainCheckFile =
            PathFromArgument(Protocol::Session::MainCheckFileName(rawCommandLine)).value_or(std::filesystem::path());
    }
    return Startup{.folder = folder,
                   .commandLine = std::move(commandLine),
                   .config = std::move(config).Value(),
                   .server = std::move(server)};
}

void LogConfigWarnings(const Startup& startup, Core::Log& log)
{
    for (const std::string& warning : startup.config.warnings)
        log.Warning("{}", warning);
}

std::filesystem::path LogPathOf(const Startup& startup)
{
    return startup.config.logPath.value_or(startup.folder / LogFileName);
}
} // namespace Client::App
