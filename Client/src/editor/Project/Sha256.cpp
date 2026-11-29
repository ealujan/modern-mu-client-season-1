#include "Project/Sha256.h"

#include <picosha2.h>

#include <cstddef>
#include <span>
#include <string>

namespace Client::Project
{
std::string Sha256Hex(std::span<const std::byte> bytes)
{
    const auto* first = reinterpret_cast<const unsigned char*>(bytes.data());
    return picosha2::hash256_hex_string(first, first + bytes.size());
}
} // namespace Client::Project
