#include "Chat/WhisperSenders.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>

// 0x554d20 and 0x555030 (CL8 milestone 3; Q-C453): the list of those who whispered. The names are invented.
namespace
{
using Client::Chat::ClearTheWhisperSenders;
using Client::Chat::RememberTheWhisperSender;
using Client::Chat::WhisperSenderAt;
using Client::Chat::WhisperSenders;

TEST(WhisperSendersTest, RemembersEachSenderOnceBelowLevelTen)
{
    WhisperSenders senders;
    RememberTheWhisperSender(senders, 9, "Tordo");
    RememberTheWhisperSender(senders, 9, "Tordo");
    RememberTheWhisperSender(senders, 10, "Zorzal");

    EXPECT_EQ(WhisperSenderAt(senders, 0), "Tordo");
    EXPECT_EQ(WhisperSenderAt(senders, 1), "");
    EXPECT_EQ(senders.next, 1);
}

TEST(WhisperSendersTest, TheNextSlotWrapsAfterTen)
{
    WhisperSenders senders;
    for (char letter = 'a'; letter < 'a' + 11; ++letter)
        RememberTheWhisperSender(senders, 1, std::string(3, letter));

    EXPECT_EQ(WhisperSenderAt(senders, 0), "kkk");
    EXPECT_EQ(WhisperSenderAt(senders, 9), "jjj");
    EXPECT_EQ(senders.next, 1);
}

// A 10-byte name fills its slot and stays there: it neither empties the next one nor is read with it. The original's
// strcpy and strcmp ran from one slot into the next (Q-C512, fixed).
TEST(WhisperSendersTest, ATenByteNameStaysInItsSlot)
{
    WhisperSenders senders;
    senders.next = 1;
    RememberTheWhisperSender(senders, 1, "Tordo");
    senders.next = 0;
    RememberTheWhisperSender(senders, 1, "Calandrias");
    EXPECT_EQ(WhisperSenderAt(senders, 0), "Calandrias");
    EXPECT_EQ(WhisperSenderAt(senders, 1), "Tordo");

    // The last slot too, and a sender already in the list is not written again.
    senders.next = 9;
    RememberTheWhisperSender(senders, 1, "Golondrina");
    EXPECT_EQ(WhisperSenderAt(senders, 9), "Golondrina");
    RememberTheWhisperSender(senders, 1, "Calandrias");
    EXPECT_EQ(senders.next, 0);
}

// 0x555030: the 110 bytes at 0, the next one stays.
TEST(WhisperSendersTest, ClearingKeepsTheNextSlot)
{
    WhisperSenders senders;
    RememberTheWhisperSender(senders, 1, "Tordo");
    ClearTheWhisperSenders(senders);

    EXPECT_EQ(WhisperSenderAt(senders, 0), "");
    EXPECT_EQ(senders.next, 1);
}
} // namespace
