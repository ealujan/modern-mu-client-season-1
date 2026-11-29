#include "Cli/Commands.h"

#include "Checks/Finding.h"
#include "Checks/RunChecks.h"
#include "Cli/Envelope.h"
#include "Cli/ErrorCode.h"
#include "Cli/JsonView.h"
#include "Cli/PatchApply.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Project/Export.h"
#include "Project/InstallReader.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Project/RoundTrip.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <istream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Cli
{
namespace
{
using nlohmann::json;

constexpr std::size_t FindingsInAMessage = 3;

template <typename... Visitors> struct Overloaded : Visitors...
{
    using Visitors::operator()...;
};

Core::Expected<std::filesystem::path, CliError> PathArgument(const std::string& text, std::string_view name)
{
    const std::optional<std::filesystem::path> path = Core::PathFromUtf8(text);
    if (!path || text.empty())
    {
        return Core::Unexpected(CliError{ErrorCode::InvalidValue, std::string(name) + " is not a path", {}, {}});
    }
    return *path;
}

std::string Absolute(const std::filesystem::path& path)
{
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::absolute(path, error);
    return Core::PathText(error ? path : absolute.lexically_normal());
}

std::string_view SideName(Document::Side side)
{
    return side == Document::Side::Client ? "client" : "server";
}

std::string Slashed(std::string name)
{
    std::ranges::replace(name, '\\', '/');
    return name;
}

Core::Expected<Project::Project, CliError> OpenProject(const std::string& text)
{
    auto folder = PathArgument(text, "the project");
    if (!folder.HasValue())
    {
        return Core::Unexpected(folder.Error());
    }
    auto project = Project::Project::Open(folder.Value());
    if (!project.HasValue())
    {
        return Core::Unexpected(ErrorOf(project.Error()));
    }
    return std::move(project).Value();
}

Core::Expected<Document::Document, CliError> Loaded(Core::Expected<Document::Document, Project::ProjectError> loaded)
{
    if (!loaded.HasValue())
    {
        return Core::Unexpected(ErrorOf(loaded.Error()));
    }
    return std::move(loaded).Value();
}

bool IsAPage(int limit, int offset)
{
    return limit >= 1 && limit <= LargestLimit && offset >= 0;
}

CliError PageError()
{
    return {ErrorCode::InvalidValue,
            "--limit goes from 1 to " + std::to_string(LargestLimit) + " and --offset from 0",
            {},
            {}};
}

json PageOf(const json& all, int limit, int offset)
{
    const auto first = std::min(all.size(), static_cast<std::size_t>(offset));
    const auto last = std::min(all.size(), first + static_cast<std::size_t>(limit));
    json page = json::array();
    for (std::size_t index = first; index < last; ++index)
    {
        page.push_back(all[index]);
    }
    return page;
}

std::string_view SuggestionOf(Project::ProjectErrorKind kind)
{
    switch (kind)
    {
    case Project::ProjectErrorKind::NotFound:
        return "check the path; Gate.bmd, MonsterSetBase.txt, gate.txt and Monster.txt are required";
    case Project::ProjectErrorKind::NotAProject:
        return "create one with muworld project create";
    case Project::ProjectErrorKind::NotEmpty:
        return "use a folder that does not exist or is empty";
    case Project::ProjectErrorKind::Corrupt:
        return "the file does not read as the game reads it: restore it from the originals";
    case Project::ProjectErrorKind::StaleOriginal:
        return "an original changed after the project copied it: create the project again over the new originals";
    case Project::ProjectErrorKind::ChecksFailed:
        return "muworld check lists the new findings; fix them and export again";
    case Project::ProjectErrorKind::InsideTheOriginals:
        return "put the project and the export outside the --data and --server folders";
    case Project::ProjectErrorKind::Io:
        break;
    }
    return "check the disk and the folder's permissions";
}

Core::Expected<std::string, CliError> PatchText(const std::string& patch, std::istream& in)
{
    if (patch == "-")
    {
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    auto file = PathArgument(patch, "the patch");
    if (!file.HasValue())
    {
        return Core::Unexpected(file.Error());
    }
    auto bytes = Project::ReadBytes(file.Value());
    if (!bytes.HasValue())
    {
        return Core::Unexpected(ErrorOf(bytes.Error()));
    }
    return std::string(reinterpret_cast<const char*>(bytes.Value().data()), bytes.Value().size());
}

std::string_view SuggestionOf(ErrorCode code)
{
    if (code == ErrorCode::TestFailed)
    {
        return "muworld get <project> <pointer> shows the value now";
    }
    if (code == ErrorCode::PointerNotFound)
    {
        return "muworld get <project> /worlds lists the worlds, /spawns and /gates the rest";
    }
    if (code == ErrorCode::NotEditable)
    {
        return "a patch changes /worlds/<N>/objects, /spawns/<s>/spawns and /gates";
    }
    if (code == ErrorCode::InternalError)
    {
        return "report the patch";
    }
    return "muworld get shows a row with the fields apply takes";
}
} // namespace

std::string PointerOfPlace(const Checks::Place& place)
{
    return std::visit(
        Overloaded{
            [](const Checks::ObjectPlace& object)
            { return PointerOf({"worlds", std::to_string(object.world), "objects", std::to_string(object.index)}); },
            [](const Checks::SpawnPlace& spawn)
            { return PointerOf({"spawns", std::to_string(spawn.section), "spawns", std::to_string(spawn.index)}); },
            [](const Checks::GatePlace& gate)
            { return PointerOf({"gates", std::to_string(gate.number), SideName(gate.side)}); },
            [](const Checks::CellPlace& cell) {
                return PointerOf(
                    {"worlds", std::to_string(cell.world), "cells", std::to_string(cell.x), std::to_string(cell.y)});
            },
            [](const Checks::FilePlace& file)
            { return PointerOf({"files", Slashed(Document::OriginalName(file.file))}); },
        },
        place);
}

json FindingView(const Checks::Finding& finding, bool original)
{
    return {{"code", finding.code},
            {"severity", finding.severity == Checks::Severity::Error ? "error" : "warning"},
            {"pointer", PointerOfPlace(finding.place)},
            {"message", finding.message},
            {"original", original}};
}

CliError ErrorOf(const Project::ProjectError& error)
{
    CliError failed{ErrorCodeOf(error.kind), error.message, std::string(SuggestionOf(error.kind)), {}};
    for (std::size_t index = 0; index < error.findings.size() && index < FindingsInAMessage; ++index)
    {
        const Checks::Finding& finding = error.findings[index];
        failed.message +=
            (index == 0 ? ": " : "; ") + std::string(finding.code) + " at " + PointerOfPlace(finding.place);
    }
    if (!error.findings.empty())
    {
        failed.pointer = PointerOfPlace(error.findings.front().place);
    }
    return failed;
}

CommandOutcome CreateProject(const std::string& data, const std::string& server, const std::string& project,
                             bool dryRun)
{
    auto client = PathArgument(data, "--data");
    auto serverData = PathArgument(server, "--server");
    auto folder = PathArgument(project, "the project");
    for (const auto* argument : {&client, &serverData, &folder})
    {
        if (!argument->HasValue())
        {
            return Core::Unexpected(argument->Error());
        }
    }
    const Project::Origins origins{client.Value(), serverData.Value()};
    if (dryRun)
    {
        auto checked = Project::Project::CanCreate(folder.Value(), origins);
        if (!checked.HasValue())
        {
            return Core::Unexpected(ErrorOf(checked.Error()));
        }
        return CommandResult{{{"project", Absolute(folder.Value())},
                              {"client", Absolute(origins.clientData)},
                              {"server", Absolute(origins.serverData)},
                              {"dry_run", true}}};
    }
    auto created = Project::Project::Create(folder.Value(), origins);
    if (!created.HasValue())
    {
        return Core::Unexpected(ErrorOf(created.Error()));
    }
    const Project::Project& made = created.Value();
    return CommandResult{{{"project", Core::PathText(made.Folder())},
                          {"client", Core::PathText(made.GetOrigins().clientData)},
                          {"server", Core::PathText(made.GetOrigins().serverData)},
                          {"dry_run", false}}};
}

CommandOutcome Info(const std::string& project)
{
    auto opened = OpenProject(project);
    if (!opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    const Project::Project& made = opened.Value();
    auto document = Loaded(made.Load());
    auto stale = made.StaleOriginals();
    if (!document.HasValue())
    {
        return Core::Unexpected(document.Error());
    }
    if (!stale.HasValue())
    {
        return Core::Unexpected(ErrorOf(stale.Error()));
    }
    json files = json::array();
    for (const Project::ProjectFile& file : made.Files())
    {
        const bool changed = std::ranges::find(stale.Value(), file) != stale.Value().end();
        files.push_back({{"side", SideName(Document::SideOf(file.file.kind))},
                         {"path", file.relative},
                         {"original_sha256", file.originalSha256},
                         {"original_changed", changed}});
    }
    json worlds = json::array();
    for (const auto& [number, world] : document.Value().State().worlds)
    {
        json view = WorldView(world);
        view["world"] = number;
        worlds.push_back(std::move(view));
    }
    return CommandResult{{{"project", Core::PathText(made.Folder())},
                          {"client", Core::PathText(made.GetOrigins().clientData)},
                          {"server", Core::PathText(made.GetOrigins().serverData)},
                          {"files", std::move(files)},
                          {"worlds", std::move(worlds)}}};
}

CommandOutcome Get(const std::string& project, const std::string& pointer, int limit, int offset)
{
    if (!IsAPage(limit, offset))
    {
        return Core::Unexpected(PageError());
    }
    auto opened = OpenProject(project);
    if (!opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    auto document = Loaded(opened.Value().Load());
    if (!document.HasValue())
    {
        return Core::Unexpected(document.Error());
    }
    auto value = Resolve(document.Value().State(), pointer);
    if (!value.HasValue())
    {
        return Core::Unexpected(CliError{value.Error(), pointer + " is not in the project's view",
                                         "muworld get <project> /worlds lists the worlds", pointer});
    }
    if (!value.Value().is_array())
    {
        return CommandResult{{{"pointer", pointer}, {"value", std::move(value).Value()}}};
    }
    const json& all = value.Value();
    return CommandResult{{{"pointer", pointer},
                          {"value", PageOf(all, limit, offset)},
                          {"total", all.size()},
                          {"offset", offset},
                          {"limit", limit}}};
}

CommandOutcome Check(const std::string& project, bool all, int limit, int offset)
{
    if (!IsAPage(limit, offset))
    {
        return Core::Unexpected(PageError());
    }
    auto opened = OpenProject(project);
    if (!opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    auto current = Loaded(opened.Value().Load());
    auto originals = Loaded(opened.Value().LoadOriginals());
    if (!current.HasValue() || !originals.HasValue())
    {
        return Core::Unexpected(!current.HasValue() ? current.Error() : originals.Error());
    }
    const std::vector<Checks::Finding> found = Checks::RunChecks(current.Value().State());
    const std::vector<bool> marks = Checks::NewMarks(found, Checks::RunChecks(originals.Value().State()));
    json findings = json::array();
    int errors = 0;
    int warnings = 0;
    for (std::size_t index = 0; index < found.size(); ++index)
    {
        if (marks[index])
        {
            ++(found[index].severity == Checks::Severity::Error ? errors : warnings);
        }
        if (marks[index] || all)
        {
            findings.push_back(FindingView(found[index], !marks[index]));
        }
    }
    const int exit = errors + warnings > 0 ? ExitFindings : ExitDone;
    return CommandResult{{{"findings", PageOf(findings, limit, offset)},
                          {"total", findings.size()},
                          {"offset", offset},
                          {"limit", limit},
                          {"errors", errors},
                          {"warnings", warnings}},
                         json::array(),
                         exit};
}

CommandOutcome Apply(const std::string& project, const std::string& patch, std::istream& in, bool dryRun)
{
    auto opened = OpenProject(project);
    if (!opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    auto text = PatchText(patch, in);
    if (!text.HasValue())
    {
        return Core::Unexpected(text.Error());
    }
    const json parsed = json::parse(text.Value(), nullptr, false);
    if (parsed.is_discarded())
    {
        return Core::Unexpected(
            CliError{ErrorCode::InvalidValue,
                     "the patch is not JSON",
                     R"(a patch is [{"op": "replace", "path": "/spawns/0/spawns/3/x", "value": 130}])",
                     {}});
    }
    auto document = Loaded(opened.Value().Load());
    if (!document.HasValue())
    {
        return Core::Unexpected(document.Error());
    }
    auto changes = ApplyPatch(document.Value(), parsed);
    if (!changes.HasValue())
    {
        const PatchError& error = changes.Error();
        return Core::Unexpected(
            CliError{error.code, error.message, std::string(SuggestionOf(error.code)), error.pointer});
    }
    if (!dryRun && !changes.Value().empty())
    {
        auto saved = opened.Value().Save(document.Value());
        if (!saved.HasValue())
        {
            return Core::Unexpected(ErrorOf(saved.Error()));
        }
    }
    json listed = json::array();
    for (const PatchChange& change : changes.Value())
    {
        listed.push_back(
            {{"op", change.op}, {"pointer", change.pointer}, {"old", change.before}, {"new", change.after}});
    }
    return CommandResult{{{"changed", !changes.Value().empty()}, {"changes", std::move(listed)}, {"dry_run", dryRun}}};
}

CommandOutcome ExportProject(const std::string& project, const std::string& out, bool dryRun)
{
    auto opened = OpenProject(project);
    auto folder = PathArgument(out, "the export folder");
    if (!opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    if (!folder.HasValue())
    {
        return Core::Unexpected(folder.Error());
    }
    auto exported = Project::Export(opened.Value(), folder.Value(), dryRun);
    if (!exported.HasValue())
    {
        return Core::Unexpected(ErrorOf(exported.Error()));
    }
    json written = json::array();
    for (const Project::ExportedFile& file : exported.Value().written)
    {
        written.push_back({{"side", SideName(file.side)}, {"path", file.relative}});
    }
    json warnings = json::array();
    for (const Checks::Finding& finding : exported.Value().warnings)
    {
        warnings.push_back(FindingView(finding, false));
    }
    return CommandResult{{{"out", Absolute(folder.Value())}, {"written", std::move(written)}, {"dry_run", dryRun}},
                         std::move(warnings)};
}

CommandOutcome RoundTrip(const std::string& data, const std::optional<std::string>& server)
{
    auto client = PathArgument(data, "the Data folder");
    if (!client.HasValue())
    {
        return Core::Unexpected(client.Error());
    }
    std::optional<std::filesystem::path> serverData;
    if (server)
    {
        auto path = PathArgument(*server, "--server");
        if (!path.HasValue())
        {
            return Core::Unexpected(path.Error());
        }
        serverData = std::move(path).Value();
    }
    auto report = Project::RoundTripFolders(client.Value(), serverData);
    if (!report.HasValue())
    {
        return Core::Unexpected(ErrorOf(report.Error()));
    }
    json different = json::array();
    for (const auto& [path, offset] : report.Value().different)
    {
        different.push_back({{"path", path}, {"offset", offset}});
    }
    json unreadable = json::array();
    for (const auto& [path, error] : report.Value().unreadable)
    {
        unreadable.push_back({{"path", path}, {"error", Project::DataErrorName(error)}});
    }
    const int exit = different.empty() && unreadable.empty() ? ExitDone : ExitFindings;
    return CommandResult{{{"same", report.Value().same.size()},
                          {"different", std::move(different)},
                          {"unreadable", std::move(unreadable)}},
                         json::array(),
                         exit};
}
} // namespace Client::Cli
