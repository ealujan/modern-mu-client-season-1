#include "Protocol/Session/Keepalive.h"

#include "Core/Expected.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/PacketWriter.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Opcodes.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Protocol::Session
{
namespace
{
// Lo que resta cada bit (04 § El flujo de conexión).
constexpr std::uint16_t Adjustment20 = 20;
constexpr std::uint16_t Adjustment25 = 25;

// El byte que sigue al opcode, siempre en 0: en el struct del GameServer (PMSG_CLIENTTIME) es el
// relleno que deja el tick, de 4 bytes, alineado a 4.
constexpr std::uint8_t KeepalivePadding = 0x00;

constexpr std::size_t PingSize = 3;
constexpr Network::PacketLayout PingLayout{{Network::PacketType::C1, PingOpcode, std::nullopt}, PingSize, 0x4e465b};

std::uint16_t AdjustmentFor(std::uint8_t characterFlags)
{
    if ((characterFlags & KeepaliveAdjust20) != 0)
    {
        return Adjustment20;
    }
    if ((characterFlags & KeepaliveAdjust25) != 0)
    {
        return Adjustment25;
    }
    return 0;
}
} // namespace

std::uint16_t KeepaliveSpeed(std::uint16_t speed, std::uint8_t characterFlags)
{
    // La resta se hace en int y vuelve a 16 bits: da la vuelta, como el WORD del original.
    return static_cast<std::uint16_t>(speed - AdjustmentFor(characterFlags));
}

Outgoing WriteKeepalive(const Keepalive& keepalive)
{
    Network::PacketWriter writer = Network::PacketWriter::C1(KeepaliveOpcode);
    writer.PutU8(KeepalivePadding)
        .PutU32Le(keepalive.tick)
        .PutU16Le(keepalive.attackSpeed)
        .PutU16Le(keepalive.magicSpeed);
    return EncryptedC1(writer);
}
Core::Expected<Ping, Network::ProtocolError> ReadPing(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, PingLayout, [](Network::LayoutReader&) { return Ping{}; });
}

Outgoing WritePingReply()
{
    return ClearC1(Network::PacketWriter::C1(PingOpcode));
}
} // namespace Client::Protocol::Session
