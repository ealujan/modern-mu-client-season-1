#include "Core/ConsoleText.h"

#include <cstdio>
#include <string_view>

#ifdef _WIN32
#include "Core/WideText.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include <io.h>
#include <windows.h>
#endif

namespace Client::Core
{
#ifdef _WIN32
namespace
{
// The stream's console handle, or nullptr for a file, a pipe or a stream without a handle.
HANDLE ConsoleOf(std::FILE* stream)
{
    const int descriptor = _fileno(stream);
    if (descriptor < 0)
    {
        return nullptr;
    }
    const std::intptr_t raw = _get_osfhandle(descriptor);
    if (raw == -1)
    {
        return nullptr;
    }
    const auto handle = reinterpret_cast<HANDLE>(raw);
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode) != 0 ? handle : nullptr;
}

// How many UTF-16 units reached the console before it stopped taking them.
std::size_t WriteToConsole(HANDLE console, const std::wstring& text)
{
    std::size_t done = 0;
    while (done < text.size())
    {
        const auto left = static_cast<DWORD>(text.size() - done);
        DWORD written = 0;
        if (WriteConsoleW(console, text.data() + done, left, &written, nullptr) == 0 || written == 0)
        {
            break;
        }
        done += written;
    }
    return done;
}

// An allocation failure converting the text counts as "nothing reached the console".
std::optional<std::wstring> WideOrNothing(std::string_view utf8) noexcept
{
    try
    {
        return Utf16FromUtf8(utf8);
    }
    catch (...)
    {
        return std::nullopt;
    }
}

// True when anything reached the console: a repeat through the CRT would then show that part twice, so the rest of
// a failed write is lost instead. Empty text on a console counts as written.
bool TryConsole(std::FILE* stream, std::string_view utf8) noexcept
{
    const HANDLE console = ConsoleOf(stream);
    if (console == nullptr)
    {
        return false;
    }
    const std::optional<std::wstring> wide = WideOrNothing(utf8);
    if (!wide.has_value())
    {
        return false;
    }
    // What the CRT buffered goes first, so the order of the lines holds.
    std::fflush(stream);
    return WriteToConsole(console, *wide) > 0 || wide->empty();
}
} // namespace
#endif

void WriteText(std::FILE* stream, std::string_view utf8) noexcept
{
#ifdef _WIN32
    if (TryConsole(stream, utf8))
    {
        return;
    }
#endif
    std::fwrite(utf8.data(), 1, utf8.size(), stream);
}
} // namespace Client::Core
