#include "Core/WideText.h"

#ifdef _WIN32
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include <windows.h>

namespace Client::Core
{
std::optional<std::wstring> Utf16FromUtf8(std::string_view utf8)
{
    if (utf8.empty())
    {
        return std::wstring();
    }
    if (utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::nullopt;
    }
    const int inputSize = static_cast<int>(utf8.size());
    // The size query: a 0 result is the failure, since the input is not empty.
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), inputSize, nullptr, 0);
    if (size <= 0)
    {
        return std::nullopt;
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), inputSize, wide.data(), size) != size)
    {
        return std::nullopt;
    }
    return wide;
}

std::optional<std::string> Utf8FromUtf16(std::wstring_view utf16)
{
    if (utf16.empty())
    {
        return std::string();
    }
    if (utf16.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::nullopt;
    }
    const int inputSize = static_cast<int>(utf16.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, utf16.data(), inputSize, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
    {
        return std::nullopt;
    }
    std::string utf8(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, utf16.data(), inputSize, utf8.data(), size, nullptr,
                            nullptr) != size)
    {
        return std::nullopt;
    }
    return utf8;
}
} // namespace Client::Core
#endif
