#include "FrontEnd/In/CharacterReplies.h"
#include "Core/ILogSink.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Items/InventoryList.h"
#include "FrontEnd/SessionState.h"

#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/RecordingSessionLink.h"
#include "support/SameBytes.h"
#include "support/WorldEntryPackets.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// What FrontEnd's handlers of the selection's replies (FrontEnd/In/CharacterReplies.cpp) hand to the world, in order
// and with the state each application saw. The bytes are those of test_server_session.cpp, as the session hands them
// over: decrypted, or in clear.
namespace
{
using Client::FrontEnd::LoginFlow;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionHandler;
using Client::FrontEnd::SessionState;
using Client::FrontEnd::WorldStep;
using Client::FrontEnd::In::OnCharacterList;
using Client::FrontEnd::In::OnCreateResult;
using Client::FrontEnd::In::OnDeleteResult;
using Client::FrontEnd::In::OnInventoryReply;
using Client::FrontEnd::In::OnWorldEntryReply;
using Client::Network::Packet;
using Client::Network::Xor32Decode;
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Protocol::FrontEnd::CharacterList;
using Client::Protocol::FrontEnd::EquipmentSize;
using Client::Protocol::Items::InventoryEntry;
using Client::Protocol::Items::InventoryList;
using Client::Tests::Bytes;
using Client::Tests::CharacterEntryFields;
using Client::Tests::CharacterListBytes;
using Client::Tests::CreatedReply;
using Client::Tests::EmptyInventoryReply;
using Client::Tests::ExpectInventory;
using Client::Tests::ExpectOtherWorldEntry;
using Client::Tests::ExpectWorldEntry;
using Client::Tests::InventoryReply;
using Client::Tests::NameBytes;
using Client::Tests::OtherWorldEntryReply;
using Client::Tests::RecordingSessionLink;
using Client::Tests::SameBytes;
using Client::Tests::WorldEntryReply;

using Lines = std::vector<std::string>;

// The report of a world reply that did not arrive encrypted (0x4c396a, 0x4c56ed).
const std::vector<std::byte> ClearWorldReport = Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF3});

// The inventory the world receives owns its entries and their seven opaque bytes, not views into the Packet. The
// runtime tests below check the values; alone they do not prove there are no views.
static_assert(std::is_same_v<decltype(InventoryList::items), std::vector<InventoryEntry>>);
static_assert(std::is_same_v<decltype(InventoryEntry::item), std::array<std::byte, 7>>);

struct Replies
{
    void Receive(SessionHandler handle, std::vector<std::byte> bytes, bool encrypted)
    {
        auto packet = Packet::FromBytes(std::move(bytes), encrypted);
        ASSERT_TRUE(packet.HasValue());
        handle(packet.Value(), flow, session);
    }

    // The selection of TwoCharacters (slots 0 and 3), with nothing applied yet.
    void Choosing()
    {
        session.state = SessionState::WaitingCharacterList;
        ASSERT_NO_FATAL_FAILURE(
            Receive(OnCharacterList, CharacterListBytes({{0, "char0001"}, {3, "char0002"}}), false));
        ASSERT_EQ(session.state, SessionState::ChoosingCharacter);
        session.trace.clear();
        session.appliedStates.clear();
        session.characterLists.clear();
    }

    [[nodiscard]] std::size_t Warnings(std::string_view part) const
    {
        std::size_t count = 0;
        for (std::size_t index = 0; index < session.sink.lines.size(); ++index)
            if (session.sink.levels[index] == Client::Core::LogLevel::Warning &&
                session.sink.lines[index].find(part) != std::string::npos)
                ++count;
        return count;
    }

    LoginFlow flow;
    RecordingSessionLink session;
};

// The application owns every field, including the order and the repeated slots the reader accepts; the view keeps
// only the last build of each slot (0x4c20a0).
TEST(CharacterRepliesTest, TheListKeepsEveryBuildAndTheViewTheLastOfEachSlot)
{
    Replies replies;
    replies.session.state = SessionState::WaitingCharacterList;
    const std::vector<CharacterEntryFields> entries{
        {3, "char0002", 513, 0x81, 0x21, {0x12, 0x34, 0x56}, 0x72}, {0, "char0001"}, {3, "char0003"}};

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnCharacterList, CharacterListBytes(entries, 3, 5, 7), false));

    ASSERT_EQ(replies.session.characterLists.size(), 1u);
    const CharacterList& received = replies.session.characterLists[0];
    EXPECT_EQ(received.creatableClasses, 5);
    EXPECT_EQ(received.notice, 7);
    ASSERT_EQ(received.characters.size(), 3u);
    const CharacterEntry& entry = received.characters[0];
    EXPECT_EQ(entry.slot, 3);
    EXPECT_EQ(entry.name, NameBytes("char0002"));
    EXPECT_EQ(entry.level, 513);
    EXPECT_EQ(entry.flags, 0x81);
    EXPECT_EQ(entry.classByte, 0x21);
    const std::array<std::byte, EquipmentSize> equipment{std::byte{0x12}, std::byte{0x34}, std::byte{0x56}};
    EXPECT_EQ(entry.equipment, equipment);
    EXPECT_EQ(entry.guildStatus, 0x72);
    EXPECT_FALSE(entry.withoutEquipment);
    EXPECT_EQ(received.characters[1].slot, 0);
    EXPECT_EQ(received.characters[2].slot, 3);
    EXPECT_EQ(received.characters[2].name, NameBytes("char0003"));
    EXPECT_EQ(replies.session.trace, (Lines{"list", "state"}));
    EXPECT_EQ(replies.session.appliedStates, (std::vector<SessionState>{SessionState::WaitingCharacterList}));
    EXPECT_EQ(replies.session.state, SessionState::ChoosingCharacter);
    ASSERT_TRUE(replies.flow.characters.has_value());
    const auto& visible = replies.flow.characters->characters;
    ASSERT_EQ(visible.size(), 2u);
    EXPECT_EQ(visible[0].slot, 0);
    EXPECT_EQ(visible[0].name, NameBytes("char0001"));
    EXPECT_EQ(visible[1].slot, 3);
    EXPECT_EQ(visible[1].name, NameBytes("char0003"));
}

TEST(CharacterRepliesTest, ADuplicatedSlotKeepsBothBuildsAndTheViewTheLast)
{
    Replies replies;
    replies.session.state = SessionState::WaitingCharacterList;

    ASSERT_NO_FATAL_FAILURE(
        replies.Receive(OnCharacterList, CharacterListBytes({{0, "char0001"}, {0, "char0002"}}), false));

    ASSERT_EQ(replies.session.characterLists.size(), 1u);
    const auto& raw = replies.session.characterLists[0].characters;
    ASSERT_EQ(raw.size(), 2u);
    EXPECT_EQ(raw[0].name, NameBytes("char0001"));
    EXPECT_EQ(raw[1].name, NameBytes("char0002"));
    ASSERT_EQ(replies.flow.characters->characters.size(), 1u);
    EXPECT_EQ(replies.flow.characters->characters[0].name, NameBytes("char0002"));
}

// With the count at 0 the original still moves to 0x33: the selection, with nobody to choose.
TEST(CharacterRepliesTest, AnEmptyListIsAppliedAndChooses)
{
    Replies replies;
    replies.session.state = SessionState::WaitingCharacterList;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnCharacterList, CharacterListBytes({}), false));

    ASSERT_EQ(replies.session.characterLists.size(), 1u);
    EXPECT_TRUE(replies.session.characterLists[0].characters.empty());
    ASSERT_TRUE(replies.flow.characters.has_value());
    EXPECT_TRUE(replies.flow.characters->characters.empty());
    EXPECT_EQ(replies.session.state, SessionState::ChoosingCharacter);
}

// The view is kept before the application, and a failed one leaves it without a choice and without the selection.
TEST(CharacterRepliesTest, AListThatFailsToApplyKeepsTheViewWithoutChoosing)
{
    Replies replies;
    replies.session.state = SessionState::WaitingCharacterList;
    replies.flow.chosenSlot = std::uint8_t{0};
    replies.session.nextFailure = "falló la lista";

    ASSERT_NO_FATAL_FAILURE(
        replies.Receive(OnCharacterList, CharacterListBytes({{0, "char0001"}, {0, "char0002"}}), false));

    EXPECT_EQ(replies.session.applicationFailure, "falló la lista");
    EXPECT_EQ(replies.session.failure, SessionFailure::ApplicationFailed);
    EXPECT_EQ(replies.session.state, SessionState::Failed);
    EXPECT_EQ(replies.session.trace, (Lines{"list", "fail"}));
    ASSERT_EQ(replies.session.characterLists.size(), 1u);
    EXPECT_EQ(replies.session.characterLists[0].characters.size(), 2u);
    ASSERT_EQ(replies.flow.characters->characters.size(), 1u);
    EXPECT_EQ(replies.flow.characters->characters.back().name, NameBytes("char0002"));
    EXPECT_EQ(replies.flow.chosenSlot, std::nullopt);
}

// 0x4c2290 with 1: the new one, with its name, level and class and without equipment (0x517270), and without a guild
// (0x511ca6 sets +0x368 to 0xff).
TEST(CharacterRepliesTest, TheCreatedOneIsAppliedWithoutEquipmentAndJoinsTheView)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    replies.session.state = SessionState::WaitingCreateResult;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnCreateResult, CreatedReply(1), false));

    ASSERT_EQ(replies.session.createdCharacters.size(), 1u);
    const CharacterEntry& created = replies.session.createdCharacters[0];
    EXPECT_EQ(created.slot, 1);
    EXPECT_EQ(created.name, NameBytes("char0003"));
    EXPECT_EQ(created.level, 1);
    EXPECT_EQ(created.flags, 0);
    EXPECT_EQ(created.classByte, 0x20);
    EXPECT_EQ(created.equipment, (std::array<std::byte, EquipmentSize>{}));
    EXPECT_TRUE(created.withoutEquipment);
    EXPECT_EQ(created.guildStatus, 0xff);
    EXPECT_EQ(replies.session.trace, (Lines{"create", "state"}));
    EXPECT_EQ(replies.session.appliedStates, (std::vector<SessionState>{SessionState::WaitingCreateResult}));
    EXPECT_EQ(replies.session.state, SessionState::ChoosingCharacter);
    EXPECT_EQ(replies.flow.createResult, std::optional<std::uint8_t>{std::uint8_t{1}});
    const auto& characters = replies.flow.characters->characters;
    ASSERT_EQ(characters.size(), 3u);
    EXPECT_EQ(characters[2].name, NameBytes("char0003"));
    EXPECT_TRUE(characters[2].withoutEquipment);
}

TEST(CharacterRepliesTest, TwoIdenticalCreationsAreAppliedTwice)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        replies.session.state = SessionState::WaitingCreateResult;
        ASSERT_NO_FATAL_FAILURE(replies.Receive(OnCreateResult, CreatedReply(1), false));
        ASSERT_EQ(replies.session.state, SessionState::ChoosingCharacter);
    }

    ASSERT_EQ(replies.session.createdCharacters.size(), 2u);
    for (const CharacterEntry& created : replies.session.createdCharacters)
    {
        EXPECT_EQ(created.slot, 1);
        EXPECT_EQ(created.name, NameBytes("char0003"));
        EXPECT_TRUE(created.withoutEquipment);
    }
    EXPECT_EQ(replies.flow.characters->characters.size(), 3u);
}

// The error stops the suffix; it does not revert what was stored before the application.
TEST(CharacterRepliesTest, ACreationThatFailsToApplyKeepsItsResultWithoutChoosing)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    replies.flow.chosenSlot = std::uint8_t{0};
    replies.session.state = SessionState::WaitingCreateResult;
    replies.session.nextFailure = "falló el personaje";

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnCreateResult, CreatedReply(1), false));

    EXPECT_EQ(replies.session.applicationFailure, "falló el personaje");
    EXPECT_EQ(replies.session.state, SessionState::Failed);
    EXPECT_EQ(replies.session.trace, (Lines{"create", "fail"}));
    EXPECT_EQ(replies.session.appliedStates, (std::vector<SessionState>{SessionState::WaitingCreateResult}));
    EXPECT_EQ(replies.flow.createResult, std::optional<std::uint8_t>{std::uint8_t{1}});
    const auto& characters = replies.flow.characters->characters;
    ASSERT_EQ(characters.size(), 3u);
    EXPECT_EQ(characters[0].name, NameBytes("char0001"));
    EXPECT_EQ(characters[1].slot, 3);
    EXPECT_EQ(characters[2].slot, 1);
    EXPECT_EQ(characters[2].name, NameBytes("char0003"));
    ASSERT_NE(Client::FrontEnd::ChosenCharacter(replies.flow), nullptr);
    EXPECT_EQ(Client::FrontEnd::ChosenCharacter(replies.flow)->name, NameBytes("char0001"));
}

// With 1 the one sent goes, and none stays chosen (Q-C104).
TEST(CharacterRepliesTest, TheDeletedOneIsAppliedAndLeavesNoChoice)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    replies.flow.chosenSlot = std::uint8_t{3};
    replies.flow.deletingSlot = std::uint8_t{3};
    replies.session.state = SessionState::WaitingDeleteResult;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnDeleteResult, Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01}), false));

    EXPECT_EQ(replies.session.deletedCharacters, (std::vector<std::uint8_t>{3}));
    EXPECT_EQ(replies.session.trace, (Lines{"delete", "state"}));
    EXPECT_EQ(replies.session.appliedStates, (std::vector<SessionState>{SessionState::WaitingDeleteResult}));
    EXPECT_EQ(replies.session.state, SessionState::ChoosingCharacter);
    EXPECT_EQ(replies.flow.deleteResult, std::optional<std::uint8_t>{std::uint8_t{1}});
    ASSERT_EQ(replies.flow.characters->characters.size(), 1u);
    EXPECT_EQ(replies.flow.characters->characters[0].slot, 0);
    EXPECT_EQ(replies.flow.chosenSlot, std::nullopt);
    EXPECT_EQ(replies.flow.deletingSlot, std::nullopt);
}

TEST(CharacterRepliesTest, ADeletionThatFailsToApplyKeepsTheRemovalWithoutChoosing)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    replies.flow.chosenSlot = std::uint8_t{0};
    replies.flow.deletingSlot = std::uint8_t{0};
    replies.session.state = SessionState::WaitingDeleteResult;
    replies.session.nextFailure = "falló el personaje";

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnDeleteResult, Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01}), false));

    EXPECT_EQ(replies.session.applicationFailure, "falló el personaje");
    EXPECT_EQ(replies.session.state, SessionState::Failed);
    EXPECT_EQ(replies.session.trace, (Lines{"delete", "fail"}));
    EXPECT_EQ(replies.flow.deleteResult, std::optional<std::uint8_t>{std::uint8_t{1}});
    ASSERT_EQ(replies.flow.characters->characters.size(), 1u);
    EXPECT_EQ(replies.flow.characters->characters[0].slot, 3);
    EXPECT_EQ(replies.flow.characters->characters[0].name, NameBytes("char0002"));
    EXPECT_EQ(Client::FrontEnd::ChosenCharacter(replies.flow), nullptr); // Its entry no longer exists.
}

// The entry is applied as it arrives, without touching the selection or the session's state.
TEST(CharacterRepliesTest, TheEncryptedEntryKeepsEveryWireField)
{
    Replies replies;
    ASSERT_NO_FATAL_FAILURE(replies.Choosing());
    replies.flow.chosenSlot = std::uint8_t{3};
    replies.session.state = SessionState::EnteringWorld;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnWorldEntryReply, WorldEntryReply(), true));
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnWorldEntryReply, OtherWorldEntryReply(), true));

    ASSERT_EQ(replies.session.worldEntries.size(), 2u);
    ASSERT_NO_FATAL_FAILURE(ExpectWorldEntry(replies.session.worldEntries[0]));
    ASSERT_NO_FATAL_FAILURE(ExpectOtherWorldEntry(replies.session.worldEntries[1]));
    EXPECT_EQ(replies.session.trace, (Lines{"entry", "entry"}));
    EXPECT_EQ(replies.session.appliedStates,
              (std::vector<SessionState>{SessionState::EnteringWorld, SessionState::EnteringWorld}));
    EXPECT_EQ(replies.session.state, SessionState::EnteringWorld);
    EXPECT_EQ(replies.flow.chosenSlot, std::optional<std::uint8_t>{std::uint8_t{3}});
    EXPECT_TRUE(replies.session.sent.empty());
}

// 0x4c396a: the unencrypted F3 03 does not enter the world and reports to the GS with the F1 03 00 F3.
TEST(CharacterRepliesTest, AClearEntryIsReportedWithF103WithoutApplying)
{
    Replies replies;
    replies.session.state = SessionState::LoggedIn;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnWorldEntryReply, WorldEntryReply(), false));

    EXPECT_TRUE(replies.session.worldEntries.empty());
    ASSERT_EQ(replies.session.sent.size(), 1u);
    EXPECT_TRUE(SameBytes(Xor32Decode(replies.session.sent[0].packet).Bytes(), ClearWorldReport));
    EXPECT_EQ(replies.Warnings("(F3 03) no llegó cifrada"), 1u);
    EXPECT_EQ(replies.session.state, SessionState::LoggedIn);
}

// A short body is a warning, and nothing is applied or sent.
TEST(CharacterRepliesTest, ShortEntriesAndInventoriesAreIgnored)
{
    Replies replies;
    replies.session.state = SessionState::LoggedIn;
    std::size_t rejectedEntries = 0;
    std::size_t rejectedInventories = 0;
    for (const std::vector<std::byte>& valid : {WorldEntryReply(), InventoryReply()})
    {
        const bool wide = valid[0] == std::byte{0xC2};
        const std::size_t minimum = wide ? 5u : 4u;
        for (std::size_t size = minimum; size < valid.size(); ++size)
        {
            SCOPED_TRACE(size);
            std::vector<std::byte> shortReply(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(size));
            shortReply[wide ? 2u : 1u] = static_cast<std::byte>(size);
            ASSERT_NO_FATAL_FAILURE(replies.Receive(wide ? OnInventoryReply : OnWorldEntryReply, shortReply, true));
            ++(wide ? rejectedInventories : rejectedEntries);
        }
    }
    std::vector<std::byte> badCount = InventoryReply();
    badCount[5] = std::byte{0xFF};
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnInventoryReply, badCount, true));
    ++rejectedInventories;

    EXPECT_TRUE(replies.session.trace.empty());
    EXPECT_EQ(replies.Warnings("(F3 03): no se puede leer"), rejectedEntries);
    EXPECT_EQ(replies.Warnings("(F3 10): no se puede leer"), rejectedInventories);
}

TEST(CharacterRepliesTest, AnEntryThatFailsToApplyEndsTheSession)
{
    Replies replies;
    replies.session.state = SessionState::WaitingGameHello;
    replies.session.nextFailure = "falta aplicador World";

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnWorldEntryReply, WorldEntryReply(), true));

    EXPECT_EQ(replies.session.applicationFailure, "falta aplicador World");
    EXPECT_EQ(replies.session.failure, SessionFailure::ApplicationFailed);
    EXPECT_EQ(replies.session.trace, (Lines{"entry", "fail"}));
}

// It keeps repeated slots and a zero count, without filtering entries.
TEST(CharacterRepliesTest, TheEncryptedInventoryKeepsEveryEntryAndAnEmptyListIsApplied)
{
    Replies replies;
    replies.session.state = SessionState::WaitingGameHello;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnInventoryReply, InventoryReply(), true));
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnInventoryReply, EmptyInventoryReply(), true));

    ASSERT_EQ(replies.session.inventories.size(), 2u);
    ASSERT_NO_FATAL_FAILURE(ExpectInventory(replies.session.inventories[0]));
    EXPECT_TRUE(replies.session.inventories[1].items.empty());
    EXPECT_EQ(replies.session.trace, (Lines{"inventory", "inventory"}));
    EXPECT_TRUE(replies.session.steps.empty());
    EXPECT_EQ(replies.session.state, SessionState::WaitingGameHello);
}

// A valid clear body does not prove the encrypted origin: of each F3 10 only 0x4c55a0's common initialization, without
// the body, and then the F1 03 00 F3.
TEST(CharacterRepliesTest, AClearInventoryIsEmptiedAndReported)
{
    for (const std::vector<std::byte>& reply : {InventoryReply(), EmptyInventoryReply()})
    {
        Replies replies;
        replies.session.state = SessionState::LoggedIn;

        ASSERT_NO_FATAL_FAILURE(replies.Receive(OnInventoryReply, reply, false));

        EXPECT_TRUE(replies.session.inventories.empty());
        EXPECT_EQ(replies.session.steps, (std::vector<WorldStep>{WorldStep::ClearInventory}));
        EXPECT_EQ(replies.session.trace, (Lines{"step", "send"}));
        ASSERT_EQ(replies.session.sent.size(), 1u);
        EXPECT_TRUE(SameBytes(Xor32Decode(replies.session.sent[0].packet).Bytes(), ClearWorldReport));
        EXPECT_EQ(replies.session.state, SessionState::LoggedIn);
    }
}

// 0x4c55a0 unencrypted: if the world cannot empty, the session fails and does not send the report.
TEST(CharacterRepliesTest, AClearInventoryThatFailsToApplyIsNotReported)
{
    Replies replies;
    replies.session.state = SessionState::LoggedIn;
    replies.session.nextFailure = "sin inventario";

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnInventoryReply, EmptyInventoryReply(), false));

    EXPECT_EQ(replies.session.state, SessionState::Failed);
    EXPECT_TRUE(replies.session.sent.empty());
}
} // namespace
