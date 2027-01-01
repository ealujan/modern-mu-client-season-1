#pragma once

#include "Checks/Finding.h"
#include "Data/DataError.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Why a project could not be created, opened, loaded, saved or exported.
namespace Client::Project
{
enum class ProjectErrorKind : std::uint8_t
{
    NotFound,
    NotAProject,
    NotEmpty,
    Corrupt,
    StaleOriginal,
    ChecksFailed,
    Io,
    // A project or an export folder in, or over, --data or --server: the originals are never written.
    InsideTheOriginals,
};

struct ProjectError
{
    ProjectErrorKind kind = ProjectErrorKind::Io;
    std::string message;
    std::filesystem::path path;
    // ChecksFailed: the new errors.
    std::vector<Checks::Finding> findings;
};

// Without findings.
[[nodiscard]] ProjectError MakeError(ProjectErrorKind kind, const std::filesystem::path& path, std::string message);

// "InvalidData", as muworld prints it.
[[nodiscard]] std::string_view DataErrorName(Data::DataError error);
} // namespace Client::Project
