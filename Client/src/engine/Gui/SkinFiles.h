#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// Where the skins' documents, style sheets and fonts come from: a folder in development builds, the executable's own
// data otherwise (spec § 5 and § 6). Paths are relative to the skins' root, with '/' ("skins/season1/opciones.rml").
namespace Client::Gui
{
class ISkinFiles
{
public:
    virtual ~ISkinFiles() = default;

    // The file's bytes; none if it is missing, unreadable or outside the root.
    [[nodiscard]] virtual std::optional<std::string> Read(std::string_view path) const = 0;
    // A number that changes when the file does (its last write, in the file clock's own ticks); none if it is missing.
    [[nodiscard]] virtual std::optional<std::int64_t> Stamp(std::string_view path) const = 0;
};

// A folder on disk. An absolute path or one with ".." is outside it.
class ENGINE_API FolderSkinFiles final : public ISkinFiles
{
public:
    explicit FolderSkinFiles(std::filesystem::path root);

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override;
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override;

private:
    [[nodiscard]] std::optional<std::filesystem::path> Inside(std::string_view path) const;

    std::filesystem::path m_root;
};
} // namespace Client::Gui
