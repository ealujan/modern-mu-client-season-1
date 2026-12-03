#include "support/ProtocolPrinters.h"

#include "Protocol/FrontEnd/CharacterList.h"

#include "support/CharacterPackets.h"

#include <gtest/gtest.h>

// support/ProtocolPrinters.h: what GoogleTest prints of an entry of the character list, which cannot be the name: it is
// the player's (CL6's plan, "El nombre del personaje").
namespace
{
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Tests::NameBytes;

TEST(ProtocolPrintersTest, ACharacterEntryShowsItsSlotAndTheLengthOfItsName)
{
    CharacterEntry entry;
    entry.slot = 3;
    entry.name = NameBytes("char0001");

    EXPECT_EQ(::testing::PrintToString(entry), "CharacterEntry{lugar 3, nombre de 8 bytes}");
    entry.name = NameBytes("abcdefghij");
    EXPECT_EQ(::testing::PrintToString(entry), "CharacterEntry{lugar 3, nombre de 10 bytes}");
}
} // namespace
