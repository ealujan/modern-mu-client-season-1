#pragma once

#include "Checks/Finding.h"
#include "Core/Expected.h"
#include "Document/DocumentFile.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"

#include <filesystem>
#include <string>
#include <vector>

// Export (decision 7 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md): `out`/client/ holds the project's
// client files at their paths inside Data, `out`/server/ the server's, and `out`/muworld-export.json names the project
// that wrote them.
namespace Client::Project
{
struct ExportedFile
{
    Document::Side side = Document::Side::Client;
    std::string relative;

    friend bool operator==(const ExportedFile&, const ExportedFile&) = default;
};

struct ExportResult
{
    std::vector<ExportedFile> written;
    // The new warnings.
    std::vector<Checks::Finding> warnings;
};

// In this order: new error findings are ChecksFailed with them, a stale original is StaleOriginal naming it, an `out`
// that is not empty and not this project's export is NotEmpty. A dry run writes nothing.
Core::Expected<ExportResult, ProjectError> Export(const Project& project, const std::filesystem::path& out,
                                                  bool dryRun);
} // namespace Client::Project
