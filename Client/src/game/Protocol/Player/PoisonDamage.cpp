#include "Protocol/Player/PoisonDamage.h"

#include "Core/Expected.h"
#include "Network/Field.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/ProtocolError.h"
#include "Protocol/Opcodes.h"

#include <bit>
#include <cstdint>

namespace Client::Protocol::Player
{
namespace
{
using Damage = Network::Field<std::uint16_t, 4, std::endian::big>;
constexpr Network::PacketLayout PoisonDamageLayout{
    {Network::PacketType::C1, CharacterOpcode, Character::PoisonDamageSubcode}, Damage::End, 0x4e30e2};
} // namespace

Core::Expected<PoisonDamage, Network::ProtocolError> ReadPoisonDamage(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, PoisonDamageLayout, [](Network::LayoutReader& reader)
                               { return PoisonDamage{.damage = reader.Read<Damage>()}; });
}
} // namespace Client::Protocol::Player
