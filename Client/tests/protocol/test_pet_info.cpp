#include "Network/Xor32Packet.h"
#include "Protocol/Pets/PetInfo.h"

#include "Network/Delivery.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

// Client::Protocol::Pets, the request for a pet's information (A9), C to S.
namespace
{
using Client::Network::Delivery;
using Client::Network::Xor32Decode;
using Client::Protocol::Outgoing;
using Client::Protocol::Pets::DarkHorsePet;
using Client::Protocol::Pets::InventoryPlace;
using Client::Protocol::Pets::LoginScenePetInfoRequest;
using Client::Protocol::Pets::PetSlot;
using Client::Protocol::Pets::WritePetInfoRequest;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;

// The ConnectServer's (04 § El flujo de conexión): C1 06 A9 00 00 01, which with the XOR32 reaches the wire as C1 06 A9
// 20 9C 2F, in clear.
TEST(PetInfoTest, WritesTheBytesOfTheWire)
{
    const Outgoing request = WritePetInfoRequest(LoginScenePetInfoRequest);

    EXPECT_EQ(request.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(request.packet.Bytes(), Bytes({0xC1, 0x06, 0xA9, 0x20, 0x9C, 0x2F})));
    EXPECT_TRUE(SameBytes(Xor32Decode(request.packet).Bytes(), Bytes({0xC1, 0x06, 0xA9, 0x00, 0x00, 0x01})));
}

// The pet, the place and the slot, in that order: with three different values, one swapped is seen. The other is the
// GameServer's (0x424230), the dark horse in the pet's slot, which comes in CL8.
TEST(PetInfoTest, PutsEachFieldAtItsOffset)
{
    const Outgoing distinct = WritePetInfoRequest({0x11, 0x22, 0x33});
    const Outgoing horse = WritePetInfoRequest({DarkHorsePet, InventoryPlace, PetSlot});

    EXPECT_TRUE(SameBytes(Xor32Decode(distinct.packet).Bytes(), Bytes({0xC1, 0x06, 0xA9, 0x11, 0x22, 0x33})));
    EXPECT_TRUE(SameBytes(Xor32Decode(horse.packet).Bytes(), Bytes({0xC1, 0x06, 0xA9, 0x01, 0x00, 0x08})));
}

// 0x4e4ca1..0x4e4cb8: the reply, with the pet, the class, the slot and the level from pkt[3] to pkt[6] and the
// experience in the DWORD at pkt[8], little endian; nobody reads pkt[7] (CL9 milestone 4).
TEST(PetInfoTest, TheReplyReadsEachFieldAndTheExperienceInLittleEndian)
{
    const auto reply = Client::Protocol::Pets::ReadPetInfoReply(
        Client::Tests::PacketOf(Bytes({0xc1, 12, 0xa9, 1, 0xfe, 8, 42, 0xee, 0x78, 0x56, 0x34, 0x12})));
    ASSERT_TRUE(reply.HasValue());
    EXPECT_EQ(reply.Value().pet, 1);
    EXPECT_EQ(reply.Value().kind, 0xfe);
    EXPECT_EQ(reply.Value().slot, 8);
    EXPECT_EQ(reply.Value().level, 42);
    EXPECT_EQ(reply.Value().experience, 0x12345678u);
    using Client::Network::ProtocolError;
    using Client::Tests::ErrorOf;
    EXPECT_EQ(ErrorOf(Client::Protocol::Pets::ReadPetInfoReply(
                  Client::Tests::PacketOf(Bytes({0xc1, 11, 0xa9, 1, 0xfe, 8, 42, 0xee, 0x78, 0x56, 0x34})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Client::Protocol::Pets::ReadPetInfoReply(
                  Client::Tests::PacketOf(Bytes({0xc1, 12, 0xa8, 1, 0xfe, 8, 42, 0xee, 0x78, 0x56, 0x34, 0x12})))),
              ProtocolError::WrongPacket);
}

TEST(PetInfoTest, TheReplyReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Client::Protocol::Pets::ReadPetInfoReply,
                                     Bytes({0xc1, 0x0c, 0xa9, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00}));
}
} // namespace
