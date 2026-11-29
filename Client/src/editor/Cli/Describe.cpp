#include "Cli/Describe.h"

#include "Cli/ErrorCode.h"

#include <CLI/App.hpp>
#include <CLI/Option.hpp>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Cli
{
namespace
{
using nlohmann::json;

constexpr std::string_view BriefText =
    "muworld reads MU Online 1.02 worlds (terrain, objects, spawns and gates) and edits their objects, spawns and "
    "gates byte-exact, from a CLI built for agents. Every command prints one JSON object on stdout, {ok: true, schema, "
    "command, data, warnings}, or one on "
    "stderr when it fails, {ok: false, schema, error: {code, message, suggestion, input, pointer}}, and exits 0, 1 "
    "(new findings or differences), 2 (usage), 20 (not found), 30 (precondition) or 70 (a bug in the tool). The "
    "originals are read-only: `muworld project create --data <Data> --server <server data> <project>` makes a "
    "working copy, `info`, `get` and `check` read it, `apply` changes it with a JSON Patch (test, replace, add, "
    "remove) from a file or from stdin (`-`), and `export` writes the changed files to a new folder once the checks "
    "find no new "
    "error. Places are JSON Pointers (/worlds/1/objects/17, /spawns/2/spawns/40, /gates/18/server, "
    "/worlds/1/cells/120/45). `muworld <command> --help` describes one command as JSON.";

struct Example
{
    std::string_view command;
    std::string_view example;
};

constexpr std::array<Example, 7> Examples{{
    {"project create", "muworld project create --data ~/mu/Data --server ~/mu/server/Data ~/mu/lorencia-edit"},
    {"info", "muworld info ~/mu/lorencia-edit"},
    {"get", "muworld get ~/mu/lorencia-edit /worlds/1/objects --limit 20 --offset 40"},
    {"check", "muworld check ~/mu/lorencia-edit --all"},
    {"apply", "muworld apply ~/mu/lorencia-edit - < patch.json"},
    {"export", "muworld export ~/mu/lorencia-edit ~/mu/export --dry-run"},
    {"roundtrip", "muworld roundtrip ~/mu/Data --server ~/mu/server/Data"},
}};

std::string TypeOf(const CLI::Option& option)
{
    if (option.get_expected_max() == 0)
    {
        return "boolean";
    }
    return option.get_type_name();
}

json ParametersOf(const CLI::App& command)
{
    json parameters = json::array();
    for (const CLI::Option* option : command.get_options())
    {
        parameters.push_back({{"name", option->get_name()},
                              {"type", TypeOf(*option)},
                              {"required", option->get_required()},
                              {"description", option->get_description()}});
    }
    return parameters;
}

json EntryOf(const std::string& name, const CLI::App& command)
{
    json examples = json::array();
    for (const Example& example : Examples)
    {
        if (example.command == name)
        {
            examples.push_back(example.example);
        }
    }
    return {{"name", name},
            {"description", command.get_description()},
            {"parameters", ParametersOf(command)},
            {"examples", std::move(examples)}};
}

// The commands that take no subcommand, "project create" for a nested one.
void CollectEntries(const CLI::App& app, const std::string& prefix, std::vector<std::pair<std::string, json>>& entries)
{
    for (const CLI::App* command : app.get_subcommands({}))
    {
        const std::string name = prefix + command->get_name();
        if (command->get_subcommands({}).empty())
        {
            entries.emplace_back(name, EntryOf(name, *command));
        }
        else
        {
            CollectEntries(*command, name + " ", entries);
        }
    }
}

std::vector<std::pair<std::string, json>> Entries(const CLI::App& app)
{
    std::vector<std::pair<std::string, json>> entries;
    CollectEntries(app, "", entries);
    return entries;
}
} // namespace

std::string_view Brief()
{
    return BriefText;
}

json Describe(const CLI::App& app)
{
    json commands = json::array();
    for (auto& [name, entry] : Entries(app))
    {
        commands.push_back(std::move(entry));
    }
    json exitCodes = json::object();
    for (const auto& [code, meaning] : ExitCodeMeanings)
    {
        exitCodes[std::to_string(code)] = meaning;
    }
    json errorCodes = json::array();
    for (const ErrorCode code : AllErrorCodes)
    {
        errorCodes.push_back(ErrorCodeName(code));
    }
    return {{"name", "muworld"},
            {"version", Version},
            {"brief", Brief()},
            {"commands", std::move(commands)},
            {"exit_codes", std::move(exitCodes)},
            {"error_codes", std::move(errorCodes)}};
}

std::optional<json> DescribeCommand(const CLI::App& app, std::string_view command)
{
    for (auto& [name, entry] : Entries(app))
    {
        if (name == command)
        {
            return std::optional<json>(std::in_place, std::move(entry));
        }
    }
    return std::nullopt;
}
} // namespace Client::Cli
