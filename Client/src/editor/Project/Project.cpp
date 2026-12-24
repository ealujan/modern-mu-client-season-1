#include "Project/Project.h"

#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/LoadDocument.h"
#include "Project/InstallReader.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Project/Sha256.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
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
constexpr std::string_view ManifestName = "project.json";

ProjectError MakeError(ProjectErrorKind kind, const std::filesystem::path& path, std::string message)
{
    return {kind, std::move(message), path, {}};
}

std::span<const std::byte> BytesOf(std::string_view text)
{
    return std::as_bytes(std::span(text.data(), text.size()));
}

std::string TextOf(std::span<const std::byte> bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// Where the file that does not read is: the project's copy or the original.
std::filesystem::path PathOf(const std::filesystem::path& folder, const ProjectManifest& manifest,
                             Document::DocumentFile file)
{
    const auto held = std::ranges::find(manifest.files, file, &ProjectFile::file);
    if (held != manifest.files.end())
    {
        return CopyPath(folder, *held).value_or(folder);
    }
    const auto found = FindOriginal(manifest.origins, file);
    const std::filesystem::path& side = SideFolder(manifest.origins, Document::SideOf(file.kind));
    if (found.HasValue() && found.Value())
    {
        return PathInside(side, *found.Value()).value_or(side);
    }
    return side;
}

Core::Expected<Document::Document, ProjectError>
LoadFrom(const std::filesystem::path& folder, const ProjectManifest& manifest, std::span<const ProjectFile> held)
{
    auto bytes = ReadInstall(manifest.origins, folder, held);
    if (!bytes.HasValue())
    {
        return Core::Unexpected(bytes.Error());
    }
    auto state = Document::LoadDocumentState(bytes.Value());
    if (!state.HasValue())
    {
        const Document::LoadError& error = state.Error();
        const std::filesystem::path path = PathOf(folder, manifest, error.file);
        return Core::Unexpected(
            MakeError(ProjectErrorKind::Corrupt, path,
                      Core::PathText(path) + " does not read: " + std::string(DataErrorName(error.error))));
    }
    return Document::Document(std::move(state).Value());
}

Core::Expected<std::filesystem::path, ProjectError> Absolute(const std::filesystem::path& path)
{
    std::error_code error;
    std::filesystem::path absolute = std::filesystem::absolute(path, error);
    if (error)
    {
        return Core::Unexpected(MakeError(ProjectErrorKind::Io, path, Core::ErrorText(error)));
    }
    return absolute.lexically_normal();
}

bool IsAbsentOrEmpty(const std::filesystem::path& folder)
{
    std::error_code error;
    if (!std::filesystem::exists(folder, error) && !error)
    {
        return true;
    }
    return std::filesystem::is_directory(folder, error) && std::filesystem::is_empty(folder, error) && !error;
}

Core::Expected<std::string, ProjectError> HashOfOriginal(const Origins& origins, const ProjectFile& file)
{
    const std::filesystem::path& side = SideFolder(origins, Document::SideOf(file.file.kind));
    const std::optional<std::filesystem::path> path = PathInside(side, file.relative);
    if (!path)
    {
        return Core::Unexpected(MakeError(ProjectErrorKind::Corrupt, side, file.relative + " is not UTF-8"));
    }
    auto bytes = ReadBytes(*path);
    if (!bytes.HasValue())
    {
        return Core::Unexpected(bytes.Error());
    }
    return Sha256Hex(bytes.Value());
}

// The file's entry, added with its original's SHA-256 when it enters the project.
Core::Expected<ProjectFile, ProjectError> EntryOf(const ProjectManifest& manifest, Document::DocumentFile file)
{
    const auto held = std::ranges::find(manifest.files, file, &ProjectFile::file);
    if (held != manifest.files.end())
    {
        return *held;
    }
    auto found = FindOriginal(manifest.origins, file);
    if (!found.HasValue())
    {
        return Core::Unexpected(found.Error());
    }
    if (!found.Value())
    {
        return Core::Unexpected(MakeError(ProjectErrorKind::NotFound,
                                          SideFolder(manifest.origins, Document::SideOf(file.kind)),
                                          Document::OriginalName(file) + " is not in the originals"));
    }
    ProjectFile entry{file, *found.Value(), {}};
    auto hash = HashOfOriginal(manifest.origins, entry);
    if (!hash.HasValue())
    {
        return Core::Unexpected(hash.Error());
    }
    entry.originalSha256 = std::move(hash).Value();
    return entry;
}

Core::Expected<void, ProjectError> WriteManifestFile(const std::filesystem::path& folder,
                                                     const ProjectManifest& manifest)
{
    const std::string text = WriteManifest(manifest);
    return WriteBytes(folder / ManifestName, BytesOf(text));
}
} // namespace

Project::Project(std::filesystem::path folder, ProjectManifest manifest)
    : m_folder(std::move(folder)), m_manifest(std::move(manifest))
{
}

Core::Expected<void, ProjectError> Project::CanCreate(const std::filesystem::path& folder, const Origins& origins)
{
    auto created = Prepare(folder, origins);
    if (!created.HasValue())
    {
        return Core::Unexpected(created.Error());
    }
    return {};
}

Core::Expected<Project, ProjectError> Project::Create(const std::filesystem::path& folder, const Origins& origins)
{
    auto prepared = Prepare(folder, origins);
    if (!prepared.HasValue())
    {
        return Core::Unexpected(prepared.Error());
    }
    Project project = std::move(prepared).Value();
    auto written = WriteManifestFile(project.m_folder, project.m_manifest);
    if (!written.HasValue())
    {
        return Core::Unexpected(written.Error());
    }
    return project;
}

Core::Expected<Project, ProjectError> Project::Prepare(const std::filesystem::path& folder, const Origins& origins)
{
    if (!IsAbsentOrEmpty(folder))
    {
        return Core::Unexpected(
            MakeError(ProjectErrorKind::NotEmpty, folder, Core::PathText(folder) + " is not an empty folder"));
    }
    auto client = Absolute(origins.clientData);
    auto server = Absolute(origins.serverData);
    auto absolute = Absolute(folder);
    if (!client.HasValue() || !server.HasValue() || !absolute.HasValue())
    {
        return Core::Unexpected(!client.HasValue() ? client.Error()
                                                   : (!server.HasValue() ? server.Error() : absolute.Error()));
    }
    for (const std::filesystem::path& side : {client.Value(), server.Value()})
    {
        std::error_code error;
        if (!std::filesystem::is_directory(side, error))
        {
            return Core::Unexpected(
                MakeError(ProjectErrorKind::NotFound, side, Core::PathText(side) + " is not a folder"));
        }
    }
    ProjectManifest manifest{{std::move(client).Value(), std::move(server).Value()}, {}};
    auto outside = CheckOutsideTheOriginals(manifest.origins, absolute.Value());
    if (!outside.HasValue())
    {
        return Core::Unexpected(outside.Error());
    }
    auto loaded = LoadFrom(absolute.Value(), manifest, {});
    if (!loaded.HasValue())
    {
        return Core::Unexpected(loaded.Error());
    }
    return Project(std::move(absolute).Value(), std::move(manifest));
}

Core::Expected<Project, ProjectError> Project::Open(const std::filesystem::path& folder)
{
    auto absolute = Absolute(folder);
    if (!absolute.HasValue())
    {
        return Core::Unexpected(absolute.Error());
    }
    const std::filesystem::path manifestPath = absolute.Value() / ManifestName;
    std::error_code error;
    if (!std::filesystem::is_regular_file(manifestPath, error))
    {
        return Core::Unexpected(MakeError(ProjectErrorKind::NotAProject, absolute.Value(),
                                          Core::PathText(absolute.Value()) + " has no project.json"));
    }
    auto bytes = ReadBytes(manifestPath);
    if (!bytes.HasValue())
    {
        return Core::Unexpected(bytes.Error());
    }
    auto manifest = ReadManifest(TextOf(bytes.Value()));
    if (!manifest.HasValue())
    {
        ProjectError corrupt = manifest.Error();
        corrupt.path = manifestPath;
        return Core::Unexpected(std::move(corrupt));
    }
    auto outside = CheckOutsideTheOriginals(manifest.Value().origins, absolute.Value());
    if (!outside.HasValue())
    {
        return Core::Unexpected(outside.Error());
    }
    return Project(std::move(absolute).Value(), std::move(manifest).Value());
}

const std::filesystem::path& Project::Folder() const
{
    return m_folder;
}

const Origins& Project::GetOrigins() const
{
    return m_manifest.origins;
}

const std::vector<ProjectFile>& Project::Files() const
{
    return m_manifest.files;
}

Core::Expected<Document::Document, ProjectError> Project::Load() const
{
    return LoadFrom(m_folder, m_manifest, m_manifest.files);
}

Core::Expected<Document::Document, ProjectError> Project::LoadOriginals() const
{
    return LoadFrom(m_folder, m_manifest, {});
}

Core::Expected<void, ProjectError> Project::Save(Document::Document& document)
{
    ProjectManifest next = m_manifest;
    for (const Document::DocumentFile file : document.Changed())
    {
        auto bytes = Document::WriteDocumentFile(document.State(), file);
        if (!bytes.HasValue())
        {
            return Core::Unexpected(MakeError(ProjectErrorKind::Io, m_folder,
                                              Document::OriginalName(file) +
                                                  " cannot be written: " + std::string(DataErrorName(bytes.Error()))));
        }
        auto entry = EntryOf(next, file);
        if (!entry.HasValue())
        {
            return Core::Unexpected(entry.Error());
        }
        const std::optional<std::filesystem::path> copy = CopyPath(m_folder, entry.Value());
        if (!copy)
        {
            return Core::Unexpected(
                MakeError(ProjectErrorKind::Corrupt, m_folder, entry.Value().relative + " is not UTF-8"));
        }
        auto written = WriteBytes(*copy, bytes.Value());
        if (!written.HasValue())
        {
            return Core::Unexpected(written.Error());
        }
        if (std::ranges::find(next.files, file, &ProjectFile::file) == next.files.end())
        {
            next.files.insert(std::ranges::upper_bound(next.files, file, {}, &ProjectFile::file),
                              std::move(entry).Value());
        }
    }
    auto written = WriteManifestFile(m_folder, next);
    if (!written.HasValue())
    {
        return Core::Unexpected(written.Error());
    }
    m_manifest = std::move(next);
    document.MarkSaved();
    return {};
}

Core::Expected<std::vector<ProjectFile>, ProjectError> Project::StaleOriginals() const
{
    std::vector<ProjectFile> stale;
    for (const ProjectFile& file : m_manifest.files)
    {
        auto hash = HashOfOriginal(m_manifest.origins, file);
        if (!hash.HasValue() && hash.Error().kind != ProjectErrorKind::NotFound)
        {
            return Core::Unexpected(hash.Error());
        }
        if (!hash.HasValue() || hash.Value() != file.originalSha256)
        {
            stale.push_back(file);
        }
    }
    return stale;
}
} // namespace Client::Project
