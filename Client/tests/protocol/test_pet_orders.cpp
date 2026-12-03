#include "Protocol/Pets/PetOrders.h"

#include "Network/Delivery.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

// Client::Protocol::Pets, the raven's orders that arrive (A7 and A8, CL9 milestone 4) and the A7 that leaves, with
// made-up keys.
namespace
{
using Client::Network::ProtocolError;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
namespace Pet = Client::Protocol::Pets;

// 0x4e4c0a: the order at pkt[4] and the key at pkt[5..6], without looking at pkt[3].
TEST(PetOrdersTest, TheOrderReadsAfterTheUnreadByte)
{
    const auto order = Pet::ReadPetOrder(PacketOf(Bytes({0xc1, 7, 0xa7, 0xee, 3, 0x12, 0x34})));
    ASSERT_TRUE(order.HasValue());
    EXPECT_EQ(order.Value().order, 3);
    EXPECT_EQ(order.Value().key, 0x1234);
    EXPECT_EQ(ErrorOf(Pet::ReadPetOrder(PacketOf(Bytes({0xc1, 6, 0xa7, 0, 3, 0x12})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Pet::ReadPetOrder(PacketOf(Bytes({0xc1, 7, 0xa8, 0, 3, 0x12, 0x34})))),
              ProtocolError::WrongPacket);
}

// 0x4e4c42: the kind at pkt[4], the owner at pkt[5..6] and the target at pkt[7..8].
TEST(PetOrdersTest, TheAttackReadsTheOwnerAndTheTarget)
{
    const auto attack = Pet::ReadPetAttack(PacketOf(Bytes({0xc1, 9, 0xa8, 0xee, 1, 0x12, 0x34, 0x05, 0x67})));
    ASSERT_TRUE(attack.HasValue());
    EXPECT_EQ(attack.Value().kind, 1);
    EXPECT_EQ(attack.Value().owner, 0x1234);
    EXPECT_EQ(attack.Value().target, 0x0567);
    EXPECT_EQ(ErrorOf(Pet::ReadPetAttack(PacketOf(Bytes({0xc1, 8, 0xa8, 0, 1, 0x12, 0x34, 0x05})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Pet::ReadPetAttack(PacketOf(Bytes({0xc1, 3, 0xa8})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Pet::ReadPetAttack(PacketOf(Bytes({0xc2, 0, 10, 0xa8, 0, 1, 0x12, 0x34, 0x05, 0x67})))),
              ProtocolError::WrongPacket);
}

// 0x416b05..0x417095: C1 07 A7 00 78 FF FF with 0x416bce's XOR32 (the 32-byte key from e7 6d 3a 89, each byte from
// pkt[3] with the previous one already encrypted), in clear through send().
TEST(PetOrdersTest, TheStopCommandIsTheXoredA7OfTheStep)
{
    const auto command =
        Pet::WritePetCommand({.pet = Pet::RavenPet, .command = Pet::StopTheAttackCommand, .key = Pet::NoTargetKey});
    EXPECT_EQ(command.delivery, Client::Network::Delivery::Clear);
    EXPECT_TRUE(Client::Tests::SameBytes(command.packet.Bytes(), Bytes({0xc1, 7, 0xa7, 0x2e, 0xea, 0xa7, 0xc7})));
}

TEST(PetOrdersTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Pet::ReadPetOrder, Bytes({0xc1, 0x07, 0xa7, 0x00, 0x03, 0x00, 0x05}));
    Client::Tests::ExpectMinimumSize(Pet::ReadPetAttack, Bytes({0xc1, 0x09, 0xa8, 0x00, 0x01, 0x00, 0x02, 0x00, 0x03}));
}
} // namespace
