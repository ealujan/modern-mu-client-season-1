#pragma once

#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Network/PacketWriter.h"

// A protocol packet ready to go out, and how (04-protocolo.md, "Qué capa toca cada paquete"; CL2.5). Protocol builds
// the C1 with its XOR32 applied if it takes one and says whether it goes to the wire as is or encrypted as C3/C4 with
// EncryptPacket (Network::Delivery). Network::Connection, which holds the key and serials, sends it.
namespace Client::Protocol
{
struct Outgoing
{
    Network::Packet packet; // with its XOR32 applied, if it takes one
    Network::Delivery delivery;
};

// Finish a C1 a protocol writer builds and wrap it in an Outgoing. For fixed-length packets, which always fit a C1
// (Network::MaxC1Size): Finish does not fail, and if it did the writer would be wrong and Value() stops the program.

// In clear, without the XOR32, like the F4s to the ConnectServer.
[[nodiscard]] Outgoing ClearC1(const Network::PacketWriter& writer);

// With the XOR32 and in clear, like the request for a pet's information (A9) to the ConnectServer.
[[nodiscard]] Outgoing Xor32C1(const Network::PacketWriter& writer);

// With the XOR32, to encrypt as C3, like the login and the keepalive.
[[nodiscard]] Outgoing EncryptedC1(const Network::PacketWriter& writer);

// A C2 with the XOR32 from byte 4, which the Connection encrypts as a C4.
[[nodiscard]] Outgoing EncryptedC2(const Network::PacketWriter& writer);
} // namespace Client::Protocol
