#pragma once

#include "Core/Expected.h"
#include "Document/Document.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"

#include <filesystem>
#include <vector>

// A project is a working copy of an install: project.json, and under client/ and server/ the files an edit changed,
// at their paths in the originals. The originals are only read (Task 6 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Project
{
class Project
{
public:
    // `folder` is absent or empty, else NotEmpty. The originals must load whole: NotFound for a required file, Corrupt
    // for one that does not read. Writes project.json and nothing else.
    static Core::Expected<Project, ProjectError> Create(const std::filesystem::path& folder, const Origins& origins);
    // What Create checks, without writing.
    static Core::Expected<void, ProjectError> CanCreate(const std::filesystem::path& folder, const Origins& origins);
    // NotAProject without project.json, Corrupt when it does not read.
    static Core::Expected<Project, ProjectError> Open(const std::filesystem::path& folder);

    [[nodiscard]] const std::filesystem::path& Folder() const;
    [[nodiscard]] const Origins& GetOrigins() const;
    [[nodiscard]] const std::vector<ProjectFile>& Files() const;

    // Each file from client/ or server/ when the project holds it, else from the originals.
    Core::Expected<Document::Document, ProjectError> Load() const;
    Core::Expected<Document::Document, ProjectError> LoadOriginals() const;

    // Writes the document's changed files, each over the old one through a temporary file; a file entering the
    // project records its original's SHA-256 first. Then project.json, then MarkSaved.
    Core::Expected<void, ProjectError> Save(Document::Document& document);

    // The held files whose original is no longer the one they came from.
    Core::Expected<std::vector<ProjectFile>, ProjectError> StaleOriginals() const;

private:
    Project(std::filesystem::path folder, ProjectManifest manifest);

    // The project Create writes, checked and not written.
    static Core::Expected<Project, ProjectError> Prepare(const std::filesystem::path& folder, const Origins& origins);

    std::filesystem::path m_folder;
    ProjectManifest m_manifest;
};
} // namespace Client::Project
