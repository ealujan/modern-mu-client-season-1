#include "Cli/Run.h"

#include "Cli/Commands.h"
#include "Cli/Describe.h"
#include "Cli/Envelope.h"
#include "Cli/ErrorCode.h"

#include <CLI/App.hpp>
#include <CLI/Error.hpp>
#include <CLI/Option.hpp>
// CLI11 is header only: CLI::App needs the definitions of its help and config formatters.
#include <CLI/Config.hpp>    // IWYU pragma: keep
#include <CLI/Formatter.hpp> // IWYU pragma: keep

#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <exception>
#include <istream>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Cli
{
namespace
{
using nlohmann::json;

constexpr std::string_view HelpFlag = "--help";

struct Options
{
    std::string data;
    std::string server;
    std::optional<std::string> roundTripServer;
    std::string project;
    std::string pointer;
    std::string out;
    std::string patch;
    int limit = DefaultLimit;
    int offset = 0;
    bool dryRun = false;
    bool all = false;
};

struct Commands
{
    CLI::App* create = nullptr;
    CLI::App* info = nullptr;
    CLI::App* get = nullptr;
    CLI::App* check = nullptr;
    CLI::App* apply = nullptr;
    CLI::App* exportCommand = nullptr;
    CLI::App* roundTrip = nullptr;
};

CLI::Option* AddProject(CLI::App& command, Options& options)
{
    return command.add_option("project", options.project, "The project's folder")->required()->type_name("path");
}

Commands Build(CLI::App& app, Options& options)
{
    app.set_help_flag();
    app.require_subcommand(1);
    app.option_defaults()->multi_option_policy(CLI::MultiOptionPolicy::Throw);
    Commands commands;

    CLI::App* project = app.add_subcommand("project", "Projects, the working copies of an install");
    project->require_subcommand(1);
    commands.create = project->add_subcommand(
        "create", "Make a project over the originals, which stay read-only; it holds only project.json until a save");
    commands.create->add_option("--data", options.data, "The client's Data folder")->required()->type_name("path");
    commands.create->add_option("--server", options.server, "The server's data folder (Terrain1.att, gate.txt)")
        ->required()
        ->type_name("path");
    AddProject(*commands.create, options);
    commands.create->add_flag("--dry-run", options.dryRun, "Check the originals and the folder, write nothing");

    commands.info = app.add_subcommand("info", "The project's originals, held files and worlds");
    AddProject(*commands.info, options);

    commands.get = app.add_subcommand("get", "The value at a JSON Pointer of the project's view, an array by pages");
    AddProject(*commands.get, options);
    commands.get->add_option("pointer", options.pointer, "/worlds/1/objects/17, /spawns/2, /gates/18/server")
        ->required()
        ->type_name("pointer");
    commands.get->add_option("--limit", options.limit, "Items of an array, 1 to 1000 (100)")->type_name("integer");
    commands.get->add_option("--offset", options.offset, "The first item of an array (0)")->type_name("integer");

    commands.check = app.add_subcommand("check", "The findings the originals do not have; exit 1 when there is one");
    AddProject(*commands.check, options);
    commands.check->add_flag("--all", options.all, "Also the originals' own findings, marked \"original\": true");
    commands.check->add_option("--limit", options.limit, "Findings, 1 to 1000 (100)")->type_name("integer");
    commands.check->add_option("--offset", options.offset, "The first finding (0)")->type_name("integer");

    commands.apply = app.add_subcommand(
        "apply", "Change the objects, spawns and gates with a JSON Patch (test, replace, add, remove), all or nothing");
    AddProject(*commands.apply, options);
    commands.apply->add_option("patch", options.patch, "A patch file, or - to read it from stdin")
        ->required()
        ->type_name("path");
    commands.apply->add_flag("--dry-run", options.dryRun, "Apply it and list the changes, save nothing");

    commands.exportCommand = app.add_subcommand(
        "export", "Write the project's files to a new folder, out/client and out/server, unless a new error stops it");
    AddProject(*commands.exportCommand, options);
    commands.exportCommand
        ->add_option("out", options.out,
                     "A folder that does not exist, is empty or holds this "
                     "project's export")
        ->required()
        ->type_name("path");
    commands.exportCommand->add_flag("--dry-run", options.dryRun, "List what it would write, write nothing");

    commands.roundTrip = app.add_subcommand(
        "roundtrip", "Read and write back every world file of a Data folder; exit 1 when one does not come back");
    commands.roundTrip->add_option("data", options.data, "The client's Data folder")->required()->type_name("path");
    commands.roundTrip->add_option("--server", options.roundTripServer, "The server's data folder")->type_name("path");
    return commands;
}

// The command the arguments name: "project create", "get", or the first argument when none.
std::string CommandNameOf(std::span<const std::string> arguments)
{
    if (arguments.size() >= 2 && arguments[0] == "project" && arguments[1] == "create")
    {
        return "project create";
    }
    return arguments.empty() ? std::string() : arguments[0];
}

json InputOf(std::span<const std::string> arguments)
{
    return {{"command", CommandNameOf(arguments)},
            {"arguments", std::vector<std::string>(arguments.begin(), arguments.end())}};
}

int Fail(const CliError& error, std::span<const std::string> arguments, std::ostream& err)
{
    err << Line(Failure(error, InputOf(arguments)));
    return ExitCodeOf(error.code);
}

int Succeed(std::string_view command, CommandResult result, std::ostream& out)
{
    out << Line(Success(command, std::move(result.data), std::move(result.warnings)));
    return result.exit;
}

// muworld alone, --help anywhere, --brief and --version, before CLI11 reads the line.
std::optional<int> RunDescription(const CLI::App& app, std::span<const std::string> arguments, std::ostream& out,
                                  std::ostream& err)
{
    const bool help = std::ranges::find(arguments, HelpFlag) != arguments.end();
    if (arguments.empty() || (help && arguments.front() == HelpFlag))
    {
        return Succeed("help", {Describe(app)}, out);
    }
    if (help)
    {
        const std::optional<json> entry = DescribeCommand(app, CommandNameOf(arguments));
        if (!entry)
        {
            return Fail({ErrorCode::Usage, "no command " + CommandNameOf(arguments), "muworld --help lists them", {}},
                        arguments, err);
        }
        return Succeed("help", {*entry}, out);
    }
    if (arguments.size() == 1 && arguments.front() == "--brief")
    {
        return Succeed("brief", {{{"brief", Brief()}}}, out);
    }
    if (arguments.size() == 1 && arguments.front() == "--version")
    {
        return Succeed("version", {{{"version", Version}}}, out);
    }
    return std::nullopt;
}

CommandOutcome Dispatch(const Commands& commands, const Options& options, std::istream& in)
{
    if (commands.create->parsed())
    {
        return CreateProject(options.data, options.server, options.project, options.dryRun);
    }
    if (commands.info->parsed())
    {
        return Info(options.project);
    }
    if (commands.get->parsed())
    {
        return Get(options.project, options.pointer, options.limit, options.offset);
    }
    if (commands.check->parsed())
    {
        return Check(options.project, options.all, options.limit, options.offset);
    }
    if (commands.apply->parsed())
    {
        return Apply(options.project, options.patch, in, options.dryRun);
    }
    if (commands.exportCommand->parsed())
    {
        return ExportProject(options.project, options.out, options.dryRun);
    }
    return RoundTrip(options.data, options.roundTripServer);
}
} // namespace

int Run(std::span<const std::string> arguments, std::istream& in, std::ostream& out, std::ostream& err)
{
    try
    {
        CLI::App app("Edit MU Online 1.02 worlds byte-exact, from a CLI built for agents", "muworld");
        // On Windows CLI11 reads "/x" as an option, and JSON Pointers start with '/'. Subcommands copy it when added.
        app.allow_windows_style_options(false);
        Options options;
        const Commands commands = Build(app, options);
        if (const std::optional<int> described = RunDescription(app, arguments, out, err))
        {
            return *described;
        }
        try
        {
            app.parse(std::vector<std::string>(arguments.rbegin(), arguments.rend()));
        }
        catch (const CLI::ParseError& error)
        {
            return Fail({ErrorCode::Usage, error.what(), "muworld --help describes every command as JSON", {}},
                        arguments, err);
        }
        CommandOutcome outcome = Dispatch(commands, options, in);
        if (!outcome.HasValue())
        {
            return Fail(outcome.Error(), arguments, err);
        }
        return Succeed(CommandNameOf(arguments), std::move(outcome).Value(), out);
    }
    catch (const std::exception& error)
    {
        return Fail({ErrorCode::InternalError, error.what(), "report the command", {}}, arguments, err);
    }
}
} // namespace Client::Cli
