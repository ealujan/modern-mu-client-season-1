#include "Project/Export.h"

#include "Checks/Finding.h"
#include "Checks/RunChecks.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Document/DocumentFile.h"
#include "Project/InstallReader.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Project
{
namespace
{
using nlohmann::json;

constexpr std::string_view ExportManifestName = "muworld-export.json";
constexpr int ExportSchema = 1;
constexpr int IndentSpaces = 2;

ProjectError MakeError(ProjectErrorKind kind, const std::filesystem::path& path, std::string message)
{
    return {kind, std::move(message), path, {}};
}

std::string_view SideName(Document::Side side)
{
    return side == Document::Side::Client ? "client" : "server";
}

std::string TextOf(std::span<const std::byte> bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// Whether `out` holds the export of the project in `folder`.
bool IsExportOf(const std::filesystem::path& out, const std::filesystem::path& folder)
{
    auto bytes = ReadBytes(out / ExportManifestName);
    if (!bytes.HasValue())
    {
        return false;
    }
    const json manifest = json::parse(TextOf(bytes.Value()), nullptr, false);
    if (manifest.is_discarded() || !manifest.is_object())
    {
        return false;
    }
    const auto project = manifest.find("project");
    return project != manifest.end() && project->is_string() &&
           project->get_ref<const std::string&>() == Core::PathText(folder);
}

Core::Expected<void, ProjectError> CheckOut(const std::filesystem::path& out, const std::filesystem::path& folder)
{
    std::error_code error;
    if (!std::filesystem::exists(out, error) && !error)
    {
        return {};
    }
    if (std::filesystem::is_directory(out, error) &&
        (std::filesystem::is_empty(out, error) || IsExportOf(out, folder)) && !error)
    {
        return {};
    }
    return Core::Unexpected(MakeError(ProjectErrorKind::NotEmpty, out,
                                      Core::PathText(out) + " is neither empty nor this project's export"));
}

Core::Expected<void, ProjectError> WriteExport(const Project& project, const std::filesystem::path& out)
{
    json files = json::array();
    for (const ProjectFile& file : project.Files())
    {
        const std::optional<std::filesystem::path> copy = CopyPath(project.Folder(), file);
        const std::string_view side = SideName(Document::SideOf(file.file.kind));
        const std::optional<std::filesystem::path> target = PathInside(out / side, file.relative);
        if (!copy || !target)
        {
            return Core::Unexpected(
                MakeError(ProjectErrorKind::Corrupt, project.Folder(), file.relative + " is not UTF-8"));
        }
        auto bytes = ReadBytes(*copy);
        if (!bytes.HasValue())
        {
            return Core::Unexpected(bytes.Error());
        }
        auto copied = WriteBytes(*target, bytes.Value());
        if (!copied.HasValue())
        {
            return Core::Unexpected(copied.Error());
        }
        files.push_back(std::string(side) + "/" + file.relative);
    }
    const json manifest{
        {"schema", ExportSchema},
        {"project", Core::PathText(project.Folder())},
        {"files", std::move(files)},
    };
    const std::string text = manifest.dump(IndentSpaces, ' ', false, json::error_handler_t::replace) + "\n";
    return WriteBytes(out / ExportManifestName, std::as_bytes(std::span(text.data(), text.size())));
}
Core::Expected<std::vector<Checks::Finding>, ProjectError> NewWarningsOf(const Project& project)
{
    auto current = project.Load();
    if (!current.HasValue())
    {
        return Core::Unexpected(current.Error());
    }
    auto originals = project.LoadOriginals();
    if (!originals.HasValue())
    {
        return Core::Unexpected(originals.Error());
    }
    std::vector<Checks::Finding> warnings;
    std::vector<Checks::Finding> errors;
    for (Checks::Finding& finding :
         Checks::NewFindings(Checks::RunChecks(current.Value().State()), Checks::RunChecks(originals.Value().State())))
    {
        (finding.severity == Checks::Severity::Error ? errors : warnings).push_back(std::move(finding));
    }
    if (!errors.empty())
    {
        ProjectError failed = MakeError(ProjectErrorKind::ChecksFailed, project.Folder(),
                                        std::to_string(errors.size()) + " new errors stop the export");
        failed.findings = std::move(errors);
        return Core::Unexpected(std::move(failed));
    }
    return warnings;
}

Core::Expected<void, ProjectError> CheckNoStaleOriginal(const Project& project)
{
    auto stale = project.StaleOriginals();
    if (!stale.HasValue())
    {
        return Core::Unexpected(stale.Error());
    }
    if (stale.Value().empty())
    {
        return {};
    }
    const ProjectFile& file = stale.Value().front();
    const std::filesystem::path& side = SideFolder(project.GetOrigins(), Document::SideOf(file.file.kind));
    const std::filesystem::path path = PathInside(side, file.relative).value_or(side);
    return Core::Unexpected(MakeError(ProjectErrorKind::StaleOriginal, path,
                                      Core::PathText(path) + " changed since the project copied it"));
}
} // namespace

Core::Expected<ExportResult, ProjectError> Export(const Project& project, const std::filesystem::path& out, bool dryRun)
{
    auto warnings = NewWarningsOf(project);
    if (!warnings.HasValue())
    {
        return Core::Unexpected(warnings.Error());
    }
    ExportResult result;
    result.warnings = std::move(warnings).Value();
    auto fresh = CheckNoStaleOriginal(project);
    if (!fresh.HasValue())
    {
        return Core::Unexpected(fresh.Error());
    }
    auto outside = CheckOutsideTheOriginals(project.GetOrigins(), out);
    if (!outside.HasValue())
    {
        return Core::Unexpected(outside.Error());
    }
    auto usable = CheckOut(out, project.Folder());
    if (!usable.HasValue())
    {
        return Core::Unexpected(usable.Error());
    }
    for (const ProjectFile& file : project.Files())
    {
        result.written.push_back({Document::SideOf(file.file.kind), file.relative});
    }
    if (dryRun)
    {
        return result;
    }
    auto written = WriteExport(project, out);
    if (!written.HasValue())
    {
        return Core::Unexpected(written.Error());
    }
    return result;
}
} // namespace Client::Project
