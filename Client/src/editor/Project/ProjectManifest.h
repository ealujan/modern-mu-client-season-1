#pragma once

#include "Core/Expected.h"
#include "Document/DocumentFile.h"
#include "Project/ProjectError.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// <project>/project.json: where the originals are and which files the project holds, with each original's SHA-256
// when it entered (Task 6 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Project
{
struct Origins
{
    std::filesystem::path clientData;
    std::filesystem::path serverData;

    friend bool operator==(const Origins&, const Origins&) = default;
};

struct ProjectFile
{
    Document::DocumentFile file;
    // Inside its side's folder, as found in the originals, with '/': "world1/EncTerrain1.att".
    std::string relative;
    std::string originalSha256;

    friend bool operator==(const ProjectFile&, const ProjectFile&) = default;
};

struct ProjectManifest
{
    Origins origins;
    // In DocumentFile's order.
    std::vector<ProjectFile> files;

    friend bool operator==(const ProjectManifest&, const ProjectManifest&) = default;
};

inline constexpr int ManifestSchema = 1;

[[nodiscard]] std::string WriteManifest(const ProjectManifest& manifest);

// Corrupt for text that is not JSON, another schema, a missing member or one of another type, or a file name that is
// no file of the install.
Core::Expected<ProjectManifest, ProjectError> ReadManifest(std::string_view text);
} // namespace Client::Project
