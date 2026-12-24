#include "Gui/SkinFiles.h"

#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Data/DataFile.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// More than any document, style sheet or font a skin brings: a larger file is not one of them and is not read.
constexpr std::uintmax_t MaxSkinFileBytes = 16u * 1024u * 1024u;
} // namespace

FolderSkinFiles::FolderSkinFiles(std::filesystem::path root) : m_root(std::move(root)) {}

std::optional<std::string> FolderSkinFiles::Read(std::string_view path) const
{
    const std::optional<std::filesystem::path> file = Inside(path);
    if (!file.has_value())
    {
        return std::nullopt;
    }
    const Core::Expected<std::vector<char>, std::error_code> bytes = Data::ReadDataFile(*file, MaxSkinFileBytes);
    if (!bytes.HasValue())
    {
        return std::nullopt;
    }
    return std::string(bytes.Value().begin(), bytes.Value().end());
}

std::optional<std::int64_t> FolderSkinFiles::Stamp(std::string_view path) const
{
    const std::optional<std::filesystem::path> file = Inside(path);
    if (!file.has_value())
    {
        return std::nullopt;
    }
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(*file, error);
    if (error)
    {
        return std::nullopt;
    }
    // The clock's own ticks: a conversion to nanoseconds overflows on MSVC, whose file clock counts from 1601.
    return written.time_since_epoch().count();
}

bool FolderSkinFiles::HasFolder(std::string_view path) const
{
    const std::optional<std::filesystem::path> folder = Inside(path);
    std::error_code error;
    return folder.has_value() && std::filesystem::is_directory(*folder, error);
}

std::optional<std::filesystem::path> FolderSkinFiles::Inside(std::string_view path) const
{
    // A name that is not UTF-8 is a file that is not there, like any other the caller cannot find.
    const std::optional<std::filesystem::path> text = Core::PathFromUtf8(path);
    if (!text)
    {
        return std::nullopt;
    }
    const std::filesystem::path relative = text->lexically_normal();
    if (relative.empty() || relative.has_root_path() || *relative.begin() == "..")
    {
        return std::nullopt;
    }
    return m_root / relative;
}

EmbeddedSkinFiles::EmbeddedSkinFiles(std::span<const EmbeddedFile> files) : m_files(files) {}

std::optional<std::string> EmbeddedSkinFiles::Read(std::string_view path) const
{
    const EmbeddedFile* file = Find(path);
    if (file == nullptr)
    {
        return std::nullopt;
    }
    std::string bytes;
    bytes.reserve(file->bytes.size());
    for (const std::byte value : file->bytes)
    {
        bytes.push_back(std::to_integer<char>(value));
    }
    return bytes;
}

std::optional<std::int64_t> EmbeddedSkinFiles::Stamp(std::string_view path) const
{
    // The executable's files never change.
    return Find(path) == nullptr ? std::nullopt : std::optional<std::int64_t>(0);
}

bool EmbeddedSkinFiles::HasFolder(std::string_view path) const
{
    // The table has files only: a folder is the start of their paths.
    const std::string start = std::format("{}/", path);
    return std::ranges::any_of(m_files, [&start](const EmbeddedFile& file) { return file.path.starts_with(start); });
}

const EmbeddedFile* EmbeddedSkinFiles::Find(std::string_view path) const
{
    const auto found = std::ranges::find(m_files, path, &EmbeddedFile::path);
    return found == m_files.end() ? nullptr : &*found;
}

bool HasSkin(const ISkinFiles& skins, std::string_view skin)
{
    return skins.HasFolder(std::format("skins/{}", skin));
}

std::string DocumentPath(const ISkinFiles& skins, std::string_view skin, std::string_view window)
{
    std::string path = std::format("skins/{}/{}.rml", skin, window);
    if (skins.Stamp(path).has_value())
    {
        return path;
    }
    return std::format("skins/{}/{}.rml", Season1Skin, window);
}
} // namespace Client::Gui
