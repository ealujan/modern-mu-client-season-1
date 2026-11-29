#pragma once

#include "Core/Expected.h"
#include "Document/DocumentFile.h"
#include "Document/LoadDocument.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The install's files on disk (decision 2 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md): the 18 world
// folders the server loads, MonsterSetBase.txt, gate.txt, Gate.bmd and Monster.txt, each found in its side's folder
// as the original asks for it (Data::ResolveDataPath). Gate.bmd and the three text files are required; a world file
// the originals lack is an absent layer.
namespace Client::Project
{
[[nodiscard]] std::span<const std::uint8_t> InstallWorlds();

// Every file of the install, Monster.txt too, in InstallBytes' order.
[[nodiscard]] std::vector<Document::DocumentFile> InstallFiles();

[[nodiscard]] const std::filesystem::path& SideFolder(const Origins& origins, Document::Side side);

// The install's file on `side` whose OriginalName, with '/', is `relative` ignoring ASCII case.
[[nodiscard]] std::optional<Document::DocumentFile> FileNamed(Document::Side side, std::string_view relative);

// `relative` inside `folder`, through Core::PathFromUtf8; std::nullopt for text that is not UTF-8.
[[nodiscard]] std::optional<std::filesystem::path> PathInside(const std::filesystem::path& folder,
                                                              std::string_view relative);

// Where `file` is in its side's folder, with '/' and the case found there, or std::nullopt when it is not there.
Core::Expected<std::optional<std::string>, ProjectError> FindOriginal(const Origins& origins,
                                                                      Document::DocumentFile file);

// InsideTheOriginals when `folder` is a side's folder or inside one, after symlinks: the originals are never written.
Core::Expected<void, ProjectError> CheckOutsideTheOriginals(const Origins& origins,
                                                            const std::filesystem::path& folder);

// Up to 64 MiB, more than any file of the install. NotFound when it is not a regular file.
Core::Expected<std::vector<std::byte>, ProjectError> ReadBytes(const std::filesystem::path& file);

// Writes a temporary file beside `file` and renames it over, creating the folders it needs.
Core::Expected<void, ProjectError> WriteBytes(const std::filesystem::path& file, std::span<const std::byte> bytes);

// Every file's bytes: from `copies`/client or `copies`/server when `held` names it, else from the originals.
Core::Expected<Document::InstallBytes, ProjectError>
ReadInstall(const Origins& origins, const std::filesystem::path& copies, std::span<const ProjectFile> held);

// `copies`/client/<relative> or `copies`/server/<relative>.
[[nodiscard]] std::optional<std::filesystem::path> CopyPath(const std::filesystem::path& copies,
                                                            const ProjectFile& file);
} // namespace Client::Project
