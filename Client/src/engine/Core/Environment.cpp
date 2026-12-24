#include "Core/Environment.h"

#include <cstdlib>
#include <optional>
#include <string>

#ifdef _WIN32
#include "Core/WideText.h"

#include <memory>
#endif

namespace Client::Core
{
namespace
{
// A type and not &std::free: taking the address of a standard library function is not guaranteed ([namespace.std]).
struct FreeDeleter
{
    void operator()(void* value) const
    {
        std::free(value);
    }
};
} // namespace

std::optional<std::string> ReadEnvironmentVariable(const char* name)
{
#ifdef _WIN32
    const std::optional<std::wstring> wideName = Utf16FromUtf8(name);
    if (!wideName.has_value())
    {
        return std::nullopt;
    }
    wchar_t* copy = nullptr;
    std::size_t size = 0;
    const errno_t error = _wdupenv_s(&copy, &size, wideName->c_str());
    // Owns the copy from here, also on error.
    const std::unique_ptr<wchar_t, FreeDeleter> value(copy);
    if (error != 0 || value == nullptr)
    {
        return std::nullopt;
    }
    return Utf8FromUtf16(value.get());
#else
    const char* value = std::getenv(name);
    if (value == nullptr)
    {
        return std::nullopt;
    }
    return std::string(value);
#endif
}
} // namespace Client::Core
