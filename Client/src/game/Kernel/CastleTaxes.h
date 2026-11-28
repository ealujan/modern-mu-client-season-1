#pragma once

#include <cstdint>

namespace Client::Kernel
{
// The two taxes of the B2 1A, in percent, which the castle writes and the shops, the chaos box, the trainer and the
// tooltips read. Until the B2 1A, the .bss 0.
struct CastleTaxes
{
    // 0x78aba30: the B2 1A with +4 at 2 writes it (0x4e5521, the byte at +5; CL9.5). The shop title (0x5f4813) and the
    // tooltip price (0x5b1203) read it.
    std::int32_t shop = 0;
    // 0x78aba34: the B2 1A with +4 at 1 writes it (0x4e5507 and 0x4dfbb0, the byte at +5; CL9.5). The box title
    // (0x5fed3e), the price with tax (0x5b12f0) and the trainer (0x44d89e) read it.
    std::int32_t chaosBox = 0;
};
} // namespace Client::Kernel
