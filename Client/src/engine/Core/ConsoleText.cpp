#include "Core/ConsoleText.h"

#include <cstdio>
#include <string_view>

#ifdef _WIN32
#include "Core/WideText.h"

#include <cstddef>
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
    const intptr_t raw = _get_osfhandle(descriptor);
    if (raw == -1)
    {
        return nullptr;
    }
    const auto handle = reinterpret_cast<HANDLE>(raw);
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode) != 0 ? handle : nullptr;
}

bool WriteToConsole(HANDLE console, const std::wstring& text)
{
    std::size_t done = 0;
    while (done < text.size())
    {
        const auto left = static_cast<DWORD>(text.size() - done);
        DWORD written = 0;
        if (WriteConsoleW(console, text.data() + done, left, &written, nullptr) == 0 || written == 0)
        {
            return false;
        }
        done += written;
    }
    return true;
}
} // namespace
#endif

void WriteText(std::FILE* stream, std::string_view utf8)
{
#ifdef _WIN32
    if (const HANDLE console = ConsoleOf(stream); console != nullptr)
    {
        if (const std::optional<std::wstring> wide = Utf16FromUtf8(utf8); wide.has_value())
        {
            // What the CRT buffered goes first, so the order of the lines holds.
            std::fflush(stream);
            if (WriteToConsole(console, *wide))
            {
                return;
            }
        }
    }
#endif
    std::fwrite(utf8.data(), 1, utf8.size(), stream);
}
} // namespace Client::Core
