#include "Models/ModelSerials.h"

#include <cstdint>

namespace Client::Models
{
std::uint64_t NextModelSerial()
{
    static std::uint64_t s_lastSerial = 0;
    return ++s_lastSerial;
}
} // namespace Client::Models
