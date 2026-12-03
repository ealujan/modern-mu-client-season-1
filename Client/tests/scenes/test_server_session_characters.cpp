#include "Session/ServerSession.h"

#include "Session/Connection.h"
#include "Session/GamePanelSet.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Network/IdentityObfuscation.h"
#include "Network/LinkState.h"
#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/FrontEnd/CharacterCreate.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelect.h"

#include "support/AppPrinters.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/DataWorld.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"
#include "support/TestGameServer.h"
#include "support/WorldEntryPackets.h"
#include "support/ServerSessionHarness.h"
#include "Protocol/Opcodes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The selection through ServerSession (FrontEnd/In/CharacterReplies.cpp): the list, the creation, the deletion, the
// choice and the world entry with its inventory, over a real Connection and a FakeSocket. The bytes are 04's ("El flujo
// de conexión"), written by hand, and the characters synthetic.
namespace
{
using Client::App::ReplyTimeout;
using Client::Core::LogLevel;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Network::IdentityObfuscation;
using Client::Network::LinkState;
using Client::Network::Packet;
using Client::Network::Xor32Decode;
using Client::Protocol::Character::CreateSubcode;
using Client::Protocol::Character::DeleteSubcode;
using Client::Protocol::Character::ListSubcode;
using Client::Protocol::Character::SelectSubcode;
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Protocol::FrontEnd::DeleteCodeSize;
using Client::Protocol::FrontEnd::WriteCharacterCreate;
using Client::Protocol::FrontEnd::WriteCharacterDelete;
using Client::Protocol::FrontEnd::WriteCharacterSelect;
using Client::Tests::Bytes;
using Client::Tests::CharacterEntryFields;
using Client::Tests::CharacterListBytes;
using Client::Tests::CreatedReply;
using Client::Tests::DataWorld;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameServerReceived;
using Client::Tests::Join;
using Client::Tests::LogoutResult;
using Client::Tests::NameBytes;
using Client::Tests::SameBytes;
using Client::Tests::ServerSessionSupport::Applying;
using Client::Tests::ServerSessionSupport::EmptyInventoryReply;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::InventoryReply;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::LorenciaEntryReply;
using Client::Tests::ServerSessionSupport::Settings;
using Client::Tests::ServerSessionSupport::TheEmptyInventory;
using Client::Tests::ServerSessionSupport::TheLorenciaEntry;
using Client::Tests::ServerSessionSupport::TwoCharacters;
using Client::Tests::ServerSessionSupport::WorldEntryReply;

using std::chrono::milliseconds;
using std::chrono::seconds;

// 0x4c396a: the unencrypted F3 03 reply does not enter the world and reports to the GS with the F1 03 00 F3.
TEST(ServerSessionTest, AClearWorldEntryReplyIsReportedWithF103)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const std::size_t sentBefore = tested.GameServerReads().packets.size();

    tested.socket.reads = {WorldEntryReply()};
    static_cast<void>(tested.session.Poll());

    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), sentBefore + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF3})));
    EXPECT_TRUE(tested.Applied().empty());
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// The character list and the world entry (CL6.3). The names are synthetic (support/CharacterPackets.h).

// In LoggedIn the F3 00 leaves in clear with its XOR32, as 0x634e0e sends it, and the session waits for the list
// (state 0x32). The GS got two encrypted ones, the login and the first keepalive: the F3 00 was not one of them.
TEST(ServerSessionTest, RequestCharacterListSendsF300)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.session.RequestCharacterList();

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    const std::vector<Packet> requests = tested.CharacterPacketsSent(ListSubcode);
    ASSERT_EQ(requests.size(), 1u);
    EXPECT_TRUE(SameBytes(requests[0].Bytes(), Bytes({0xC1, 0x04, 0xF3, 0x00})));
    EXPECT_EQ(tested.GameServerReads().serials.size(), 2u);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se pide la lista de personajes"));
}

TEST(ServerSessionTest, RequestingTheCharacterListOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    const std::size_t sentBefore = tested.socket.sent.size();

    tested.session.RequestCharacterList();

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_TRUE(
        tested.Logged(LogLevel::Warning, "se ignora el pedido de la lista de personajes: la sesión no lo espera"));
}

// The list arrives in clear (04): the session keeps it in the packet's order and waits for the choice (the 0x33),
// with none chosen.
TEST(ServerSessionTest, ADuplicatedListSlotChoosesTheLastConstructedEntryAndKeepsBothEvents)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter({{0, "char0001"}, {0, "char0002"}}));
    tested.session.ChooseCharacter(std::uint8_t{0});
    ASSERT_NE(tested.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.session.ChosenCharacter()->name, NameBytes("char0002"));
    EXPECT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes"}));
}

TEST(ServerSessionTest, TheListMovesToChoosingCharacter)
{
    Harness tested(IdentityObfuscation::Shared());

    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    ASSERT_TRUE(tested.session.Characters().has_value());
    const std::vector<CharacterEntry>& characters = tested.session.Characters()->characters;
    ASSERT_EQ(characters.size(), 2u);
    EXPECT_EQ(characters[0].slot, 0);
    EXPECT_EQ(characters[1].slot, 3);
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "la lista trae 2 personajes: se espera la elección"));
}

TEST(ServerSessionTest, ApplicationsStartEmpty)
{
    Harness tested(IdentityObfuscation::Shared());

    EXPECT_TRUE(tested.TakeApplied().empty());
}

// The application owns every field (test_character_replies.cpp); the view keeps only the last build of each slot, and
// taking the applications consumes them once.
TEST(ServerSessionTest, TakingTheListApplicationPreservesItsPayloadAndConsumesItOnce)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    const std::vector<CharacterEntryFields> entries{
        {3, "char0002", 513, 0x81, 0x21, {0x12, 0x34, 0x56}, 0x72}, {0, "char0001"}, {3, "char0003"}};
    tested.socket.reads = {CharacterListBytes(entries, 3, 5, 7)};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{"la lista de 3 personajes"}));
    EXPECT_TRUE(tested.TakeApplied().empty());
    ASSERT_TRUE(tested.session.Characters().has_value());
    const auto& visible = tested.session.Characters()->characters;
    ASSERT_EQ(visible.size(), 2u);
    EXPECT_EQ(visible[0].slot, 0);
    EXPECT_EQ(visible[0].name, NameBytes("char0001"));
    EXPECT_EQ(visible[1].slot, 3);
    EXPECT_EQ(visible[1].name, NameBytes("char0003"));
}

// With the count at 0 the original still moves to 0x33: the selection, with nobody to choose.
TEST(ServerSessionTest, AnEmptyListAlsoChooses)
{
    Harness tested(IdentityObfuscation::Shared());

    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter({}));

    ASSERT_TRUE(tested.session.Characters().has_value());
    EXPECT_TRUE(tested.session.Characters()->characters.empty());
    EXPECT_EQ(tested.TakeApplied(), (Lines{"la lista de 0 personajes"}));
}

TEST(ServerSessionTest, ACharacterListOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.socket.reads = {CharacterListBytes(TwoCharacters())};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "se ignora la lista de personajes (F3 00): llegó fuera de turno"));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, ACharacterListThatDoesNotReadIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());

    tested.socket.reads = {CharacterListBytes({{}}, 2)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "se ignora la lista de personajes (F3 00): no se puede leer"));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// Choosing belongs to the click (0x6342c0): it keeps the chosen one and sends nothing.
TEST(ServerSessionTest, ChooseCharacterSendsNothing)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    const std::size_t sentBefore = tested.socket.sent.size();

    tested.session.ChooseCharacter(std::uint8_t{3});

    const CharacterEntry* chosen = tested.session.ChosenCharacter();
    ASSERT_NE(chosen, nullptr);
    EXPECT_EQ(chosen->slot, 3);
    EXPECT_EQ(chosen->name, NameBytes("char0002"));
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
}

// A click on nobody (std::nullopt, 0x6342c0's -1) or a slot not in the list leaves none chosen.
TEST(ServerSessionTest, ChoosingNothingForgetsTheChoice)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.session.ChooseCharacter(std::uint8_t{3});
    ASSERT_NE(tested.session.ChosenCharacter(), nullptr);
    tested.session.ChooseCharacter(std::nullopt);
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    tested.session.ChooseCharacter(std::uint8_t{0});
    ASSERT_NE(tested.session.ChosenCharacter(), nullptr);
    tested.session.ChooseCharacter(std::uint8_t{2});
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
}

TEST(ServerSessionTest, ChoosingACharacterOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());

    tested.session.ChooseCharacter(std::uint8_t{0});

    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "se ignora la elección de un personaje: la sesión no la espera"));
}

// With one chosen, the F3 03 leaves in clear with its name as it came in the list, and the session moves to 0x3c.
// The log says the slot and not the name.
TEST(ServerSessionTest, EnterWorldSendsF303WithTheChosenName)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{3});

    tested.session.EnterWorld();

    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
    const std::vector<Packet> selects = tested.CharacterPacketsSent(SelectSubcode);
    ASSERT_EQ(selects.size(), 1u);
    EXPECT_TRUE(SameBytes(selects[0].Bytes(), Xor32Decode(WriteCharacterSelect(NameBytes("char0002")).packet).Bytes()));
    EXPECT_EQ(tested.GameServerReads().serials.size(), 2u);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se entra al mundo con el personaje del lugar 3"));
}

TEST(ServerSessionTest, EnterWorldWithoutAChoiceWarns)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.session.EnterWorld();

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(tested.CharacterPacketsSent(SelectSubcode).empty());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "no se entra al mundo: no hay un personaje elegido"));
}

TEST(ServerSessionTest, EnteringTheWorldOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.session.EnterWorld();

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_TRUE(tested.CharacterPacketsSent(SelectSubcode).empty());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "se ignora la entrada al mundo: la sesión no la espera"));
}

// The keepalive goes on in the three new states with the global timer (at 20, 40 and 60 s): changing state does not
// restart it. If it started with the request, at 10 s, at 22 s there would be only one.
TEST(ServerSessionTest, TheKeepaliveRunsInTheThreeNewStates)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{1}));

    tested.PollEachFrameUntil(seconds{10});
    tested.session.RequestCharacterList();
    tested.PollEachFrameUntil(seconds{22});
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.socket.reads = {CharacterListBytes(TwoCharacters())};
    tested.PollEachFrameUntil(seconds{30});
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    tested.session.ChooseCharacter(std::uint8_t{0});
    tested.session.EnterWorld();
    tested.PollEachFrameUntil(seconds{42});
    EXPECT_EQ(tested.Keepalives().size(), 3u);
    tested.PollEachFrameUntil(seconds{62});

    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
    EXPECT_EQ(tested.Keepalives().size(), 4u);
}

std::array<std::byte, DeleteCodeSize> SyntheticDeleteCode()
{
    std::array<std::byte, DeleteCodeSize> code{};
    for (std::size_t k = 0; k < 4; ++k)
    {
        code[k] = static_cast<std::byte>('1' + k);
    }
    return code;
}

// The final snapshot no longer has the deleted one; the world got the list, the creation and the deletion, in that
// order (test_character_replies.cpp has their fields).
TEST(ServerSessionTest, CharacterApplicationsDeliverListCreationAndDeletionPayloadsInOrder)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {CreatedReply(3)};
    static_cast<void>(tested.session.Poll());
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.DeleteCharacter(SyntheticDeleteCode());
    tested.session.ChooseCharacter(std::uint8_t{0}); // out of turn: does not change the sent slot
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01})};
    static_cast<void>(tested.session.Poll());
    tested.session.ChooseCharacter(std::uint8_t{0});

    EXPECT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes", "el personaje creado del lugar 3",
                                           "el personaje borrado del lugar 3"}));
    EXPECT_EQ(tested.session.CreateResult(), std::optional<std::uint8_t>{std::uint8_t{1}});
    EXPECT_EQ(tested.session.DeleteResult(), std::optional<std::uint8_t>{std::uint8_t{1}});
    ASSERT_NE(tested.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.session.ChosenCharacter()->slot, 0);
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, TwoAcceptedIdenticalCreationsPublishTwoEvents)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    ASSERT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes"}));

    for (int attempt = 0; attempt < 2; ++attempt)
    {
        tested.session.CreateCharacter("char0003", 1);
        tested.socket.reads = {CreatedReply(1)};
        static_cast<void>(tested.session.Poll());
        ASSERT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    }

    EXPECT_EQ(tested.TakeApplied(), (Lines{"el personaje creado del lugar 1", "el personaje creado del lugar 1"}));
    EXPECT_EQ(tested.session.Characters()->characters.size(), 3u);
}

TEST(ServerSessionTest, AnAcceptedListSurvivesACloseInTheSamePoll)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    tested.socket.reads = {CharacterListBytes(TwoCharacters())};
    tested.socket.peerClosed = true;

    static_cast<void>(tested.session.Poll());

    ASSERT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes"}));
    ASSERT_TRUE(tested.session.Characters().has_value());
    EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
}

// F1/02 with 0 invalidates the rest of the batch; the creation accepted before stays applied.
TEST(ServerSessionTest, AcceptedApplicationsSurviveQuitAndLaterPacketsStayIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    ASSERT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes"}));
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {
        Join({CreatedReply(1), FromTheGameServer(LogoutResult(0), tested.gameServerSends), CreatedReply(2)})};

    static_cast<void>(tested.session.Poll());

    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.TakeApplied(), (Lines{"el personaje creado del lugar 1", "soltar el pedido de salida"}));
}

// In ChoosingCharacter, CreateCharacter sends the F3 01 with the name and the class and waits for its reply (0x34).
// The log says the class and not the name.
TEST(ServerSessionTest, CreateCharacterSendsF301WithTheNameAndTheClass)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.session.CreateCharacter("char0003", 1);

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCreateResult);
    const std::vector<Packet> creates = tested.CharacterPacketsSent(CreateSubcode);
    ASSERT_EQ(creates.size(), 1u);
    EXPECT_TRUE(
        SameBytes(creates[0].Bytes(), Xor32Decode(WriteCharacterCreate(NameBytes("char0003"), 1).packet).Bytes()));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se pide crear un personaje de la clase 1"));
    EXPECT_FALSE(tested.Logged(LogLevel::Info, "char0003"));
}

// A name that does not fit in the packet is not sent, nor is a creation outside ChoosingCharacter.
TEST(ServerSessionTest, CreatingOutOfTurnOrWithALongNameIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.session.CreateCharacter("char0003", 1);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "se ignora el pedido de crear un personaje: la sesión no lo espera"));

    Harness choosing(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(choosing.ReachChoosingCharacter());
    choosing.session.CreateCharacter("abcdefghijk", 1);
    EXPECT_EQ(choosing.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(choosing.CharacterPacketsSent(CreateSubcode).empty());
    EXPECT_TRUE(choosing.Logged(LogLevel::Warning, "no se crea el personaje: el nombre no entra en 10 bytes"));
}

// With 1 the new one goes to its slot, without equipment (0x517270, Q-C103), and the session goes back to the choice.
TEST(ServerSessionTest, TheNewOneGoesToItsSlotWithoutEquipment)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.CreateCharacter("char0003", 1);

    tested.socket.reads = {CreatedReply(1)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_EQ(tested.session.CreateResult(), std::optional<std::uint8_t>{std::uint8_t{1}});
    const std::vector<CharacterEntry>& characters = tested.session.Characters()->characters;
    ASSERT_EQ(characters.size(), 3u);
    EXPECT_EQ(characters[2].slot, 1);
    EXPECT_EQ(characters[2].name, NameBytes("char0003"));
    EXPECT_EQ(characters[2].level, 1);
    EXPECT_EQ(characters[2].classByte, 0x20);
    EXPECT_TRUE(characters[2].withoutEquipment);
    EXPECT_FALSE(characters[0].withoutEquipment);
    // Without a guild: 0x511290 sets +0x368 to 0xff (0x511ca6) and the reply does not touch it.
    EXPECT_EQ(characters[2].guildStatus, 0xff);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se creó el personaje del lugar 1"));
}

// One that arrives at an occupied slot overwrites it (0x4c2290 writes chars[slot]); one at a slot beyond 4 is not
// added: the original gives it no position.
TEST(ServerSessionTest, TheNewOneReplacesItsSlotAndOneBeyondFourIsDropped)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {CreatedReply(3)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.Characters()->characters.size(), 2u);
    EXPECT_EQ(tested.session.Characters()->characters[1].name, NameBytes("char0003"));
    ASSERT_EQ(tested.TakeApplied(), (Lines{"la lista de 2 personajes", "el personaje creado del lugar 3"}));

    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {CreatedReply(5)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el personaje creado no se suma: el lugar 5 no está en la selección"));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// With 0 or 2, only the result, for the window's notice; with another, the original does nothing and keeps waiting
// (Q-C114).
TEST(ServerSessionTest, ARefusedCreationKeepsItsResult)
{
    for (const int result : {0, 2})
    {
        Harness tested(IdentityObfuscation::Shared());
        ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
        static_cast<void>(tested.TakeApplied());
        tested.session.CreateCharacter("char0003", 1);
        tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x01, static_cast<unsigned char>(result)})};
        static_cast<void>(tested.session.Poll());
        EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter) << result;
        EXPECT_EQ(tested.session.CreateResult(), std::optional<std::uint8_t>{static_cast<std::uint8_t>(result)});
        EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
        EXPECT_TRUE(tested.TakeApplied().empty());
    }
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x01, 0x05})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCreateResult);
    EXPECT_EQ(tested.session.CreateResult(), std::nullopt);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el resultado 5 no lo atiende el original"));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, ACreateReplyOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());

    tested.socket.reads = {CreatedReply(1)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
    EXPECT_TRUE(
        tested.Logged(LogLevel::Warning, "se ignora la respuesta de crear un personaje (F3 01): llegó fuera de turno"));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, AMalformedCreationAppliesNoCharacter)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x01, 0x01})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCreateResult);
    EXPECT_EQ(tested.session.CreateResult(), std::nullopt);
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, ASecondCreateReplyWithoutANewRequestAppliesNothing)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {Join({CreatedReply(1), CreatedReply(1)})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{"el personaje creado del lugar 1"}));
}

// DeleteCharacter sends the F3 02 with the chosen one's name and the code, and waits (0x38). The log says the slot,
// and neither the name nor the code.
TEST(ServerSessionTest, DeleteCharacterSendsF302WithTheChosenNameAndTheCode)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{3});

    tested.session.DeleteCharacter(SyntheticDeleteCode());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingDeleteResult);
    const std::vector<Packet> deletes = tested.CharacterPacketsSent(DeleteSubcode);
    ASSERT_EQ(deletes.size(), 1u);
    EXPECT_TRUE(
        SameBytes(deletes[0].Bytes(),
                  Xor32Decode(WriteCharacterDelete(NameBytes("char0002"), SyntheticDeleteCode()).packet).Bytes()));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se pide borrar el personaje del lugar 3"));
    EXPECT_FALSE(tested.Logged(LogLevel::Info, "1234"));
}

TEST(ServerSessionTest, DeletingWithoutAChoiceOrOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.DeleteCharacter(SyntheticDeleteCode());
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_TRUE(tested.CharacterPacketsSent(DeleteSubcode).empty());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "no se borra un personaje: no hay uno elegido"));

    Harness logged(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(logged.ReachLoggedIn());
    logged.session.DeleteCharacter(SyntheticDeleteCode());
    EXPECT_TRUE(logged.Logged(LogLevel::Warning, "se ignora el pedido de borrar un personaje: la sesión no lo espera"));
}

// With 1 the one sent is removed and none stays chosen: a new one in the same slot is not chosen. The original
// deletes the chosen one when the reply arrives (Q-C104); in MuRet it cannot change while waiting, because
// ChooseCharacter belongs to ChoosingCharacter.
TEST(ServerSessionTest, DeleteRemovesTheSlotItSent)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.DeleteCharacter(SyntheticDeleteCode());

    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_EQ(tested.session.DeleteResult(), std::optional<std::uint8_t>{std::uint8_t{1}});
    const std::vector<CharacterEntry>& characters = tested.session.Characters()->characters;
    ASSERT_EQ(characters.size(), 1u);
    EXPECT_EQ(characters[0].slot, 0);
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se borró el personaje del lugar 3"));
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {CreatedReply(3)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.Characters()->characters.size(), 2u);
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
}

// Start forgets both results, like the list.
TEST(ServerSessionTest, StartForgetsTheResults)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.CreateCharacter("char0003", 1);
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x01, 0x00})};
    static_cast<void>(tested.session.Poll());
    tested.session.ChooseCharacter(std::uint8_t{0});
    tested.session.DeleteCharacter(SyntheticDeleteCode());
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x02, 0x00})};
    static_cast<void>(tested.session.Poll());
    ASSERT_TRUE(tested.session.CreateResult().has_value());
    ASSERT_TRUE(tested.session.DeleteResult().has_value());

    tested.session.Start();

    EXPECT_EQ(tested.session.CreateResult(), std::nullopt);
    EXPECT_EQ(tested.session.DeleteResult(), std::nullopt);
}

// With another result nobody is removed and the chosen one stays: the notice belongs to the window.
TEST(ServerSessionTest, ARefusedDeletionKeepsTheCharacter)
{
    for (const int result : {0, 3, 9})
    {
        Harness tested(IdentityObfuscation::Shared());
        ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
        static_cast<void>(tested.TakeApplied());
        tested.session.ChooseCharacter(std::uint8_t{3});
        tested.session.DeleteCharacter(SyntheticDeleteCode());
        tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x02, static_cast<unsigned char>(result)})};
        static_cast<void>(tested.session.Poll());
        EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter) << result;
        EXPECT_EQ(tested.session.DeleteResult(), std::optional<std::uint8_t>{static_cast<std::uint8_t>(result)});
        EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
        EXPECT_NE(tested.session.ChosenCharacter(), nullptr);
        EXPECT_TRUE(tested.TakeApplied().empty());
    }
}

TEST(ServerSessionTest, AMalformedDeletionAppliesNothing)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.DeleteCharacter(SyntheticDeleteCode());
    tested.socket.reads = {Bytes({0xC1, 0x04, 0xF3, 0x02})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingDeleteResult);
    EXPECT_EQ(tested.session.DeleteResult(), std::nullopt);
    EXPECT_TRUE(tested.TakeApplied().empty());
}

TEST(ServerSessionTest, ADeleteReplyOutOfTurnAppliesNothing)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    static_cast<void>(tested.TakeApplied());
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    EXPECT_EQ(tested.session.Characters()->characters.size(), 2u);
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// Both replies are waited for with the Waiting* timeout, and the keepalive goes on in both states.
TEST(ServerSessionTest, CreatingAndDeletingHaveTheReplyTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.AdvanceTo(seconds{5});
    tested.session.CreateCharacter("char0003", 1);
    tested.AdvanceTo(seconds{5} + ReplyTimeout - milliseconds{1});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCreateResult);
    tested.AdvanceTo(seconds{5} + ReplyTimeout);
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_TRUE(tested.Logged(LogLevel::Error,
                              "el GameServer no contestó en 30 s: se esperaba el resultado de crear un personaje"));

    Harness deleting(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(deleting.ReachChoosingCharacter());
    deleting.session.ChooseCharacter(std::uint8_t{0});
    deleting.AdvanceTo(seconds{5});
    deleting.session.DeleteCharacter(SyntheticDeleteCode());
    deleting.AdvanceTo(seconds{5} + ReplyTimeout);
    static_cast<void>(deleting.session.Poll());
    EXPECT_TRUE(deleting.Logged(LogLevel::Error,
                                "el GameServer no contestó en 30 s: se esperaba el resultado de borrar un personaje"));
}

TEST(ServerSessionTest, TheKeepaliveRunsWhileCreatingAndDeleting)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{1}));
    tested.session.RequestCharacterList();
    tested.socket.reads = {CharacterListBytes(TwoCharacters())};
    tested.PollEachFrameUntil(seconds{2});
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    const std::size_t before = tested.Keepalives().size();

    tested.session.CreateCharacter("char0003", 1);
    tested.PollEachFrameUntil(seconds{22});
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCreateResult);
    EXPECT_EQ(tested.Keepalives().size(), before + 1);
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF3, 0x01, 0x00})};
    tested.PollEachFrameUntil(seconds{23});
    tested.session.ChooseCharacter(std::uint8_t{0});
    tested.session.DeleteCharacter(SyntheticDeleteCode());
    tested.PollEachFrameUntil(seconds{42});
    EXPECT_EQ(tested.session.State(), SessionState::WaitingDeleteResult);
    EXPECT_EQ(tested.Keepalives().size(), before + 2);
}

// The list is waited for with the Waiting* timeout, from the request.
TEST(ServerSessionTest, WaitingCharacterListHasTheReplyTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.AdvanceTo(seconds{5});
    tested.session.RequestCharacterList();

    tested.AdvanceTo(seconds{5} + ReplyTimeout - milliseconds{1});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    tested.AdvanceTo(seconds{5} + ReplyTimeout);
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_TRUE(
        tested.Logged(LogLevel::Error, "el GameServer no contestó en 30 s: se esperaba la lista de personajes"));
}

// The choice waits for the player: it has no timeout.
TEST(ServerSessionTest, ChoosingCharacterHasNoTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.PollEachFrameUntil(ReplyTimeout * 3);

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
}

// The original leaves the mosaic without a timeout while the F3 03's reply has not arrived (06 § La entrada al mundo,
// step 4): the entry has none either.
TEST(ServerSessionTest, EnteringWorldHasNoTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{0});
    tested.session.EnterWorld();

    tested.PollEachFrameUntil(ReplyTimeout * 3);

    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
}

// The world entry (CL7.L1, "La sesión"): applying the F3 03's reply publishes the 0x3d in its row 9 (0x4c4854, 06,
// 0x4c3940's table). The rest of that application already runs in InWorld, and the F3 10 that arrives behind it in the
// same batch sees it too.
TEST(ServerSessionTest, PublishingTheEntryMovesToInWorld)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    tested.socket.reads = {Join({FromTheGameServer(LorenciaEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)})};

    const auto polled = tested.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    EXPECT_TRUE(tested.session.JoinedWorld());
    EXPECT_FALSE(tested.session.Failure().has_value());
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_EQ(tested.Said({"se aplica: ", "se aplicó la entrada"}),
              (Lines{Applying("la lista de 2 personajes"), Applying(TheLorenciaEntry),
                     "[info] se aplicó la entrada al mundo: la sesión está en el mundo", Applying(TheEmptyInventory)}));
}

// In the world no reply is awaited: there is no timeout (ADR 0007), and the keepalive goes on with the global timer,
// which publishing does not restart. At 20 s, with the entry published at 5, one already left: if the phase started
// on publishing, it would leave at 25.
TEST(ServerSessionTest, InWorldHasNoReplyTimeoutAndKeepsTheKeepalive)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    ASSERT_EQ(tested.Keepalives().size(), 1u); // the login's immediate one
    tested.AdvanceTo(seconds{5});
    tested.socket.reads = {FromTheGameServer(LorenciaEntryReply(), tested.gameServerSends)};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    ASSERT_EQ(tested.session.State(), SessionState::InWorld);

    tested.PollEachFrameUntil(seconds{20});
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.PollEachFrameUntil(seconds{5} + ReplyTimeout * 3);

    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    EXPECT_FALSE(tested.session.Failure().has_value());
    EXPECT_EQ(tested.Keepalives().size(), 5u); // and at 40, 60 and 80 s
    EXPECT_FALSE(tested.Logged(LogLevel::Error, "no contestó"));
}

// What follows the 0x3d in 0x4c3940 (from row 10 on) can also fail: without Text.bmd the welcome line stops. With
// InWorld already published, the session ends in ApplicationFailed, closes and cuts the batch, and Poll returns the
// error until the next Start.
TEST(ServerSessionTest, AFailureAfterPublishingEndsInApplicationFailed)
{
    const auto world = std::make_unique<DataWorld>();
    world->resources.texts = nullptr;
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    tested.socket.reads = {Join({FromTheGameServer(LorenciaEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(InventoryReply(), tested.gameServerSends)})};

    const auto polled = tested.session.Poll();

    constexpr std::string_view NoWelcomeText = "0x4c4b38 y 0x4c7c26: falta Text.bmd para el renglón de bienvenida";
    ASSERT_FALSE(polled.HasValue());
    EXPECT_EQ(polled.Error(), NoWelcomeText);
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_FALSE(tested.session.JoinedWorld());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ApplicationFailed);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.Said({"se aplica: ", "se aplicó la entrada"}),
              (Lines{Applying("la lista de 2 personajes"), Applying(TheLorenciaEntry),
                     "[info] se aplicó la entrada al mundo: la sesión está en el mundo"}));
    const auto again = tested.session.Poll();
    ASSERT_FALSE(again.HasValue());
    EXPECT_EQ(again.Error(), NoWelcomeText);
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
}

// Only 0x4c3940 writes the 0x3d: neither the F3 10 (0x4c55a0) nor anyone outside that reply. Publishing from
// elsewhere is a warning and nothing, so it does not take the session out of QuitOrdered either, which is final.
TEST(ServerSessionTest, PublishingOutsideTheEntryApplicationIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    tested.socket.reads = {FromTheGameServer(InventoryReply(), tested.gameServerSends)};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);

    tested.session.PublishWorldEntry();
    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);

    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    tested.session.PublishWorldEntry();

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_FALSE(tested.session.JoinedWorld());
    constexpr std::string_view Ignored = "se ignora la publicación de la entrada al mundo: solo la hace la respuesta "
                                         "del F3 03";
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, Ignored), 2u);
}

TEST(ServerSessionTest, AStartForgetsTheList)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{0});

    tested.session.Start();

    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
}

TEST(ServerSessionTest, LosingTheGameServerWhileChoosingACharacterFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
}

// The names are the player's: the log says slots (like 0x636290's, without the name).
TEST(ServerSessionTest, TheLogDoesNotHaveTheCharacterNames)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.EnterWorld();

    EXPECT_FALSE(std::ranges::any_of(tested.sink.lines, [](const std::string& line)
                                     { return line.find("char000") != std::string::npos; }));
}
} // namespace
