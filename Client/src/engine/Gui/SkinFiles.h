#pragma once

#include "EngineApi.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// Where the skins' documents, style sheets and fonts come from: a folder in development builds, the executable's own
// data otherwise (spec § 5 and § 6). Paths are relative to the skins' root, with '/' ("skins/season1/opciones.rml").
namespace Client::Gui
{
// The skin every window falls back to: the original's look.
inline constexpr std::string_view Season1Skin = "season1";

class ISkinFiles
{
public:
    virtual ~ISkinFiles() = default;

    // The file's bytes; none if it is missing, unreadable or outside the root.
    [[nodiscard]] virtual std::optional<std::string> Read(std::string_view path) const = 0;
    // A number that changes when the file does (its last write, in the file clock's own ticks); none if it is missing.
    [[nodiscard]] virtual std::optional<std::int64_t> Stamp(std::string_view path) const = 0;
    // Whether the path is a folder of them ("skins/mia"); not a file, nor one outside the root.
    [[nodiscard]] virtual bool HasFolder(std::string_view path) const = 0;
};

// A folder on disk. An absolute path or one with ".." is outside it.
class ENGINE_API FolderSkinFiles final : public ISkinFiles
{
public:
    explicit FolderSkinFiles(std::filesystem::path root);

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override;
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override;
    [[nodiscard]] bool HasFolder(std::string_view path) const override;

private:
    [[nodiscard]] std::optional<std::filesystem::path> Inside(std::string_view path) const;

    std::filesystem::path m_root;
};

struct EmbeddedFile
{
    std::string_view path;
    std::span<const std::byte> bytes;
};

// A table of files compiled into the executable (cmake/EmbedSkins.cmake): they never change.
class ENGINE_API EmbeddedSkinFiles final : public ISkinFiles
{
public:
    explicit EmbeddedSkinFiles(std::span<const EmbeddedFile> files);

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override;
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override;
    [[nodiscard]] bool HasFolder(std::string_view path) const override;

private:
    [[nodiscard]] const EmbeddedFile* Find(std::string_view path) const;

    std::span<const EmbeddedFile> m_files;
};

// Whether "skins/<skin>" is a folder of the skin files.
[[nodiscard]] ENGINE_API bool HasSkin(const ISkinFiles& skins, std::string_view skin);

// "skins/<skin>/<window>.rml" when that skin has it, else season1's: a skin may bring only some windows.
[[nodiscard]] ENGINE_API std::string DocumentPath(const ISkinFiles& skins, std::string_view skin,
                                                  std::string_view window);
} // namespace Client::Gui
