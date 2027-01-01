#pragma once

#include "Network/Packet.h"
#include "Network/PacketLayout.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Protocol
{
// A C1 (or a decrypted C3, which arrives as a C1) of `opcode` that the reader at `address` reads up to `minimumSize`.
[[nodiscard]] constexpr Network::PacketLayout C1Layout(Network::Opcode opcode, std::optional<Network::Subcode> subcode,
                                                       std::size_t minimumSize, std::uint32_t address)
{
    return {{Network::PacketType::C1, opcode, subcode}, minimumSize, address};
}

[[nodiscard]] constexpr Network::PacketLayout C1Layout(Network::Opcode opcode, std::size_t minimumSize,
                                                       std::uint32_t address)
{
    return C1Layout(opcode, std::nullopt, minimumSize, address);
}

// The same whatever the type of `packet`: its handler reads at fixed places, so in a C2 the subcode and pkt[4] are the
// same byte.
[[nodiscard]] inline Network::PacketLayout LayoutOf(const Network::Packet& packet, Network::Opcode opcode,
                                                    std::optional<Network::Subcode> subcode, std::size_t minimumSize,
                                                    std::uint32_t address)
{
    return {{packet.Type(), opcode, subcode}, minimumSize, address};
}

[[nodiscard]] inline Network::PacketLayout LayoutOf(const Network::Packet& packet, Network::Opcode opcode,
                                                    std::size_t minimumSize, std::uint32_t address)
{
    return LayoutOf(packet, opcode, std::nullopt, minimumSize, address);
}
} // namespace Client::Protocol
