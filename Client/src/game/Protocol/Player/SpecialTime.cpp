#include "Protocol/Player/SpecialTime.h"

#include "Core/Expected.h"
#include "Network/Field.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/PacketWriter.h"
#include "Network/ProtocolError.h"
#include "Protocol/Opcodes.h"
#include "Protocol/Outgoing.h"

#include <cstdint>
#include <optional>

namespace Client::Protocol::Player
{
namespace
{
using SpecialTimer = Network::Field<std::uint8_t, 3>;
using SpecialTimeValue = Network::Field<std::uint16_t, 4>;
constexpr Network::PacketLayout ItemSpecialTimeLayout{
    {Network::PacketType::C1, ItemSpecialTimeOpcode, std::nullopt}, SpecialTimeValue::End, 0x4d4020};
} // namespace

Core::Expected<ItemSpecialTime, Network::ProtocolError> ReadItemSpecialTime(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, ItemSpecialTimeLayout,
                               [](Network::LayoutReader& reader) {
                                   return ItemSpecialTime{reader.Read<SpecialTimer>(), reader.Read<SpecialTimeValue>()};
                               });
}

Outgoing WriteClearItemSpecialTimeReport()
{
    return EncryptedC1(Network::PacketWriter::C1(JoinOpcode, Join::DecryptErrorSubcode)
                           .PutU8(0)
                           .PutU8(Network::ByteOf(ItemSpecialTimeOpcode)));
}
} // namespace Client::Protocol::Player
