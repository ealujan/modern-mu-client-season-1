#include "Core/ErrorText.h"

#include <string>
#include <system_error>

#ifdef _WIN32
#include "Core/WideText.h"

#include <array>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

#include <windows.h>
#endif

namespace Client::Core
{
#ifdef _WIN32
namespace
{
constexpr DWORD BufferChars = 1024;

// FormatMessageW with a LANGID returns that language only, so each one is a separate try.
std::optional<std::string> SystemTextIn(DWORD code, DWORD languageId)
{
    std::array<wchar_t, BufferChars> buffer{};
    // MAX_WIDTH_MASK drops the message's own line breaks, so a text with several lines arrives as one.
    constexpr DWORD flags = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK;
    const DWORD length = FormatMessageW(flags, nullptr, code, languageId, buffer.data(), BufferChars, nullptr);
    if (length == 0 || length >= BufferChars)
    {
        return std::nullopt;
    }
    std::wstring_view wide(buffer.data(), length);
    const std::size_t end = wide.find_last_not_of(L" \t\r\n");
    if (end == std::wstring_view::npos)
    {
        return std::nullopt;
    }
    wide = wide.substr(0, end + 1);
    auto utf8 = Utf8FromUtf16(wide);
    if (!utf8 || utf8->empty())
    {
        return std::nullopt;
    }
    return utf8;
}

std::string SystemErrorText(const std::error_code& error)
{
    const auto code = static_cast<DWORD>(error.value());
    for (const DWORD languageId : {static_cast<DWORD>(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US)),
                                   static_cast<DWORD>(MAKELANGID(LANG_NEUTRAL, SUBLANG_SYS_DEFAULT)), DWORD{0}})
    {
        if (auto text = SystemTextIn(code, languageId))
        {
            return *std::move(text);
        }
    }
    return std::format("{} error {}", error.category().name(), error.value());
}
} // namespace
#endif

std::string ErrorText(const std::error_code& error)
{
#ifdef _WIN32
    if (error.category() == std::system_category())
    {
        return SystemErrorText(error);
    }
#endif
    return error.message();
}
} // namespace Client::Core
