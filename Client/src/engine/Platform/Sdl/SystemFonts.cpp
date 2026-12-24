#include "Platform/Sdl/SystemFonts.h"

#include "Core/Ascii.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#ifdef _WIN32
// No min and max macros from <windows.h>, which clobber std::min, and nothing the registry does not need.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "Core/WideText.h"

#include <vector>
#endif

namespace Client::Platform::Sdl
{
namespace
{
using namespace std::string_view_literals;

// The list's types that have outlines. .fon entries say something else, or nothing.
constexpr std::array OutlineSuffixes{" (TrueType)"sv, " (OpenType)"sv};
constexpr std::string_view FaceSeparator = " & ";
constexpr std::string_view BoldSuffix = " Bold";

bool EndsWithIgnoringAsciiCase(std::string_view text, std::string_view suffix)
{
    return text.size() >= suffix.size() &&
           Core::EqualsIgnoringAsciiCase(text.substr(text.size() - suffix.size()), suffix);
}
} // namespace

bool FontEntryNamesFace(std::string_view entryName, std::string_view face, bool bold)
{
    if (face.empty())
    {
        return false;
    }
    std::string_view names;
    bool outline = false;
    for (const std::string_view suffix : OutlineSuffixes)
    {
        if (EndsWithIgnoringAsciiCase(entryName, suffix))
        {
            names = entryName.substr(0, entryName.size() - suffix.size());
            outline = true;
            break;
        }
    }
    if (!outline)
    {
        return false;
    }
    std::string wanted(face);
    if (bold)
    {
        wanted += BoldSuffix;
    }
    while (true)
    {
        const std::size_t separator = names.find(FaceSeparator);
        if (Core::EqualsIgnoringAsciiCase(names.substr(0, separator), wanted))
        {
            return true;
        }
        if (separator == std::string_view::npos)
        {
            return false;
        }
        names.remove_prefix(separator + FaceSeparator.size());
    }
}

#ifdef _WIN32
namespace
{
constexpr const wchar_t* FontsKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";

class RegistryKey
{
public:
    explicit RegistryKey(HKEY root)
    {
        if (RegOpenKeyExW(root, FontsKey, 0, KEY_QUERY_VALUE, &m_key) != ERROR_SUCCESS)
        {
            m_key = nullptr;
        }
    }
    ~RegistryKey()
    {
        if (m_key != nullptr)
        {
            RegCloseKey(m_key);
        }
    }
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;
    RegistryKey(RegistryKey&&) = delete;
    RegistryKey& operator=(RegistryKey&&) = delete;

    [[nodiscard]] HKEY Get() const
    {
        return m_key;
    }

private:
    HKEY m_key = nullptr;
};

// Windows' Fonts folder, where the files the HKLM list names without a path are.
std::filesystem::path FontsFolder()
{
    std::array<wchar_t, MAX_PATH + 1> windows{};
    const UINT length = GetWindowsDirectoryW(windows.data(), static_cast<UINT>(windows.size()));
    if (length == 0 || length >= windows.size())
    {
        return std::filesystem::path(L"C:\\Windows\\Fonts");
    }
    return std::filesystem::path(std::wstring(windows.data(), length)) / L"Fonts";
}

// The file a list entry names: its data is UTF-16 and may or may not carry its trailing 0.
std::filesystem::path FontFilePath(const wchar_t* data, DWORD dataBytes)
{
    std::wstring file(data, dataBytes / sizeof(wchar_t));
    while (!file.empty() && file.back() == L'\0')
    {
        file.pop_back();
    }
    std::filesystem::path path(file);
    if (!file.empty() && path.is_relative())
    {
        path = FontsFolder() / path;
    }
    return path;
}

// Names and paths stay UTF-16 from the registry to the path; only the match runs on UTF-8.
std::optional<std::filesystem::path> SearchList(HKEY root, std::string_view face, bool bold)
{
    const RegistryKey key(root);
    if (key.Get() == nullptr)
    {
        return std::nullopt;
    }
    DWORD count = 0;
    DWORD maxNameChars = 0;
    DWORD maxDataBytes = 0;
    if (RegQueryInfoKeyW(key.Get(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &count, &maxNameChars,
                         &maxDataBytes, nullptr, nullptr) != ERROR_SUCCESS)
    {
        return std::nullopt;
    }
    // RegEnumValueW counts the name in characters and the data in bytes.
    std::vector<wchar_t> name(static_cast<std::size_t>(maxNameChars) + 1);
    std::vector<wchar_t> data(static_cast<std::size_t>(maxDataBytes) / sizeof(wchar_t) + 2);
    for (DWORD index = 0; index < count; ++index)
    {
        auto nameChars = static_cast<DWORD>(name.size());
        auto dataBytes = static_cast<DWORD>((data.size() - 1) * sizeof(wchar_t));
        DWORD type = 0;
        if (RegEnumValueW(key.Get(), index, name.data(), &nameChars, nullptr, &type,
                          reinterpret_cast<LPBYTE>(data.data()), &dataBytes) != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ))
        {
            continue;
        }
        const std::optional<std::string> entryName = Core::Utf8FromUtf16(std::wstring_view(name.data(), nameChars));
        if (!entryName || !FontEntryNamesFace(*entryName, face, bold))
        {
            continue;
        }
        std::filesystem::path path = FontFilePath(data.data(), dataBytes);
        if (path.empty())
        {
            continue;
        }
        return path;
    }
    return std::nullopt;
}
} // namespace

bool HasSystemFontList()
{
    return true;
}

std::optional<std::filesystem::path> FindSystemFontFile(std::string_view face, bool bold)
{
    if (face.empty())
    {
        return std::nullopt;
    }
    if (std::optional<std::filesystem::path> found = SearchList(HKEY_LOCAL_MACHINE, face, bold))
    {
        return found;
    }
    return SearchList(HKEY_CURRENT_USER, face, bold);
}
#else
bool HasSystemFontList()
{
    return false;
}

std::optional<std::filesystem::path> FindSystemFontFile(std::string_view /*face*/, bool /*bold*/)
{
    return std::nullopt;
}
#endif
} // namespace Client::Platform::Sdl
