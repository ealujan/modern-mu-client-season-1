#pragma once

#include <cstddef>
#include <string>

// Overwrites a secret's bytes before they are released. The writes go through a volatile pointer, so the compiler does
// not drop them as dead stores before the clear. Best effort: a copy made earlier is not reached.
namespace Client::Core
{
// Zeros the whole buffer, its spare capacity too, and leaves the string empty.
inline void Wipe(std::string& text)
{
    text.resize(text.capacity());
    volatile char* bytes = text.data();
    for (std::size_t index = 0; index < text.size(); ++index)
    {
        bytes[index] = '\0';
    }
    text.clear();
}
} // namespace Client::Core
