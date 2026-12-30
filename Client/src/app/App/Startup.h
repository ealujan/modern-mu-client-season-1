#pragma once

#include "App/CommandLine.h"
#include "App/Config.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ServerAddress.h"
#include "Network/Connection.h"
#include "Protocol/Session/ClientBuild.h"

#include <cstdio>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// What Main reads before it opens anything: the command line, the config next to the executable and, with a host, the
// connection keys and, with --auto-login, the account and the password from the environment. The original reads no
// arguments; this is MuRet's own phase, before the texts of 0x61ee30 (App/SceneStartup.h). An error stops Main before
// the window, and goes only to the startup log: the config names the log file.
namespace Client::App
{
// Next to the executable, unless [Log] Path says otherwise.
inline constexpr std::string_view LogFileName = "muret-client.log";

// What the session with the servers needs (CL4.5), read if there is a host. No operator<< or log: the account and the
// password are not printed (question 7), nor are the keys.
struct ServerStartup
{
    FrontEnd::ServerAddress connectServer;
    // Only with --auto-login: without it, the player types them in the account window.
    std::optional<FrontEnd::Credentials> credentials;
    Network::ConnectionKeys keys;
    // The executable that the reply to the GS's 03 sums (FrontEnd::In::OnMainCheck).
    std::filesystem::path mainCheckFile;
    // [Server] Version and Serial.
    Protocol::Session::ClientBuild build{};
};

struct Startup
{
    // Empty (the current folder) if the platform does not give it.
    std::filesystem::path folder;
    CommandLine commandLine;
    ClientConfig config;
    // Empty without a host.
    std::optional<ServerStartup> server;
};

// argv[1..], in UTF-8 on Windows too (SDL_main.h).
[[nodiscard]] Core::Expected<CommandLine, CommandLineExit> ParseArguments(std::span<char* const> argv,
                                                                          std::string_view version);

// The help or the version to `output`, or a usage error and the usage to `errors`: Main's exit code.
int PrintTheEarlyExit(const CommandLineExit& exit, std::FILE* output, std::FILE* errors);

// The command line that 0x4ad4a0 gets with GetCommandLineA to sum its executable: argv[0] and the arguments separated
// by a space. 0x4ad270 cuts the name at the first space or quote, so the quotes GetCommandLineA keeps do not change the
// result.
[[nodiscard]] std::string RawCommandLineOf(std::span<char* const> argv);

// With a host: with --auto-login, first the account and the password from `environment`, then the keys from the data
// folder (the CL4 plan, CL4.4). Each error goes to the log, saying what is missing and how to give it, without a value.
// Without --auto-login the environment is not read.
[[nodiscard]] std::optional<ServerStartup> ReadServerStartup(const ClientConfig& config, bool autoLogin,
                                                             const FrontEnd::EnvironmentLookup& environment,
                                                             Core::Log& log);

// `exeFolder` holds the config and, unless it says otherwise, the log; without it, a warning and the current folder.
// Then the config (Resolve) and, with a host, ReadServerStartup, whose main check file comes from `rawCommandLine`.
// Without [Interface] Language, the language is the first of `systemLanguages` that the client has.
[[nodiscard]] std::optional<Startup> ReadStartup(CommandLine commandLine,
                                                 const Core::Expected<std::filesystem::path, std::string>& exeFolder,
                                                 std::string_view rawCommandLine,
                                                 const FrontEnd::EnvironmentLookup& environment,
                                                 std::span<const std::string> systemLanguages, Core::Log& log);

// What the config asks for and the client does without (ClientConfig::warnings), in the log that the config names.
void LogConfigWarnings(const Startup& startup, Core::Log& log);

// [Log] Path (Resolve already took it from the executable's folder), or LogFileName next to the executable.
[[nodiscard]] std::filesystem::path LogPathOf(const Startup& startup);
} // namespace Client::App
