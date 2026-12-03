
#include "FrontEnd/Out/SessionRequests.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"
#include "Core/ILogSink.h"
#include "Network/IdentityObfuscation.h"
#include "Network/LinkState.h"
#include "Protocol/Session/ServerList.h"

#include "support/AppPrinters.h"
#include "support/BareWorld.h"
#include "support/Bytes.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"
#include "support/ServerSessionHarness.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The ConnectServer's flow through ServerSession (FrontEnd/In/ServerListReplies.cpp): the hello, the server list, the
// choice, the GameServer's address and the credits, over a real Connection and a FakeSocket. The bytes are 04's ("El
// flujo de conexión"), written by hand, and the addresses arbitrary: the FakeSocket does not connect.
namespace
{
using Client::Core::LogLevel;
using Client::FrontEnd::ServerAddress;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Network::IdentityObfuscation;
using Client::Network::LinkState;
using Client::Protocol::Session::ServerEntry;
using Client::Tests::AddressReply;
using Client::Tests::BareWorld;
using Client::Tests::BusyReply;
using Client::Tests::Bytes;
using Client::Tests::Hello;
using Client::Tests::Join;
using Client::Tests::ListRequest;
using Client::Tests::PetInfoRequest;
using Client::Tests::SameBytes;
using Client::Tests::ServerList;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::ConnectHost;
using Client::Tests::ServerSessionSupport::ConnectPort;
using Client::Tests::ServerSessionSupport::GameHost;
using Client::Tests::ServerSessionSupport::GamePort;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::LabServerCode;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::Settings;

using std::chrono::seconds;

TEST(ServerSessionTest, StartsIdle)
{
    Harness tested(IdentityObfuscation::Shared());

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Idle);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_TRUE(tested.socket.connects.empty());
}

// The first thing sent to the ConnectServer is the A9, and only once the connect finishes.
TEST(ServerSessionTest, SendsThePetInfoRequestWhenTheConnectServerOpens)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.socket.pollsUntilConnected = 1;

    tested.session.Start();
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    ASSERT_EQ(tested.socket.connects.size(), 1u);
    EXPECT_EQ(tested.socket.connects[0].host, ConnectHost);
    EXPECT_EQ(tested.socket.connects[0].port, ConnectPort);
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_TRUE(tested.socket.sent.empty());

    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    EXPECT_TRUE(SameBytes(tested.socket.sent, PetInfoRequest()));
}

// 04's test: after C1 04 00 01, exactly C1 04 F4 02 leaves.
TEST(ServerSessionTest, AsksForTheListAfterTheHello)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);

    tested.socket.reads = {Hello()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));
}

// The Opened goes before what arrived with it: the A9 leaves before the F4 02 even if the hello arrives in the same
// Poll as the connect.
TEST(ServerSessionTest, ThePetInfoRequestLeavesBeforeAHelloThatArrivesWithTheConnect)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    tested.socket.reads = {Hello()};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));
}

// With the list the session waits for the choice (CL5.5), with the list in arrival order and no F4 03 sent. The
// choice has no timeout: the player may take a while, and 60 s later it still waits without sending anything.
TEST(ServerSessionTest, WaitsForTheChoiceAfterTheList)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {
        Client::Tests::ServerListWithLoads(std::vector<ServerEntry>{{401, 10}, {400, 20}, {402, 100}})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    const std::span<const ServerEntry> list = tested.session.ServerList();
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0].code, 401);
    EXPECT_EQ(list[0].load, 10);
    EXPECT_EQ(list[1].code, 400);
    EXPECT_EQ(list[2].code, 402);
    EXPECT_EQ(list[2].load, 100);
    EXPECT_EQ(tested.session.ChosenServer(), std::nullopt);
    tested.PollEachFrameUntil(seconds{60});
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "la lista trae 3 servidores: se espera la elección"));
}

// Any one of the list, not the first: without FoxAnti, the 402 goes out as 92 01.
TEST(ServerSessionTest, ChoosingSendsTheCodeItWasGiven)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());
    tested.socket.reads = {ServerList({401, 400, 402})};
    static_cast<void>(tested.session.Poll());

    tested.session.ChooseServer(402);

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_TRUE(SameBytes(tested.socket.sent,
                          Join({PetInfoRequest(), ListRequest(), Bytes({0xC1, 0x06, 0xF4, 0x03, 0x92, 0x01})})));
}

// ChooseServer outside ChoosingServer: a warning and nothing sent, before the list and with the choice already sent.
TEST(ServerSessionTest, ChoosingOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());
    tested.session.ChooseServer(LabServerCode);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.session.ChosenServer(), std::nullopt);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));

    tested.socket.reads = {ServerList({LabServerCode, 401})};
    static_cast<void>(tested.session.Poll());
    tested.session.ChooseServer(LabServerCode);
    const ByteVector sent = tested.socket.sent;
    tested.session.ChooseServer(401);

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_EQ(tested.session.ChosenServer(), std::optional<std::uint16_t>{LabServerCode});
    EXPECT_TRUE(SameBytes(tested.socket.sent, sent));
    EXPECT_EQ(tested.Warnings(), (Lines{"[warning] se ignora la elección de un servidor: la sesión no la espera",
                                        "[warning] se ignora la elección de un servidor: la sesión no la espera"}));
}

// The credits (0x641203 and 0x63f9a0): C1 04 F4 06 in clear through the open socket, without changing state; each
// close sends another.
TEST(ServerSessionTest, TheCreditsSendF406)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());
    tested.socket.reads = {ServerList({401, 400})};
    static_cast<void>(tested.session.Poll());

    tested.session.SendCreditsNotice();
    tested.session.SendCreditsNotice();

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest(), Bytes({0xC1, 0x04, 0xF4, 0x06}),
                                                    Bytes({0xC1, 0x04, 0xF4, 0x06})})));
}

// Without an open socket, nothing: the original does not send with the socket at −1.
TEST(ServerSessionTest, TheCreditsNeedAnOpenSocket)
{
    Harness tested(IdentityObfuscation::Shared());

    tested.session.SendCreditsNotice();

    EXPECT_TRUE(tested.socket.sent.empty());
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "no se manda el F4 06 de los créditos"));
}

// The F4 03's address: the session keeps it, closes the CS and connects to the GS, without warnings.
TEST(ServerSessionTest, ReadsTheGameServerAddress)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());

    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    ASSERT_TRUE(tested.session.GameServer().has_value());
    const ServerAddress gameServer = tested.session.GameServer().value_or(ServerAddress{});
    EXPECT_EQ(gameServer.host, GameHost);
    EXPECT_EQ(gameServer.port, GamePort);
    EXPECT_EQ(tested.socket.closes, 1);
    ASSERT_EQ(tested.socket.connects.size(), 2u);
    EXPECT_EQ(tested.socket.connects[1].host, GameHost);
    EXPECT_EQ(tested.socket.connects[1].port, GamePort);
    EXPECT_EQ(tested.connection.State(), LinkState::Connecting);
    EXPECT_EQ(tested.Warnings(), Lines{});
}

// From the ConnectServer to the GameServer the log names no host or port: neither the CS's, from the config, nor the
// GS's, from the wire.
TEST(ServerSessionTest, TheLogDoesNotSayTheAddresses)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameServer());

    EXPECT_FALSE(tested.sink.lines.empty());
    EXPECT_EQ(tested.LinesWithAnAddress(), Lines{});
}

// The F4 03 and a hello in the same read: the hello is the CS's and the session stops walking the batch. Dispatched,
// it would go to the GS dispatcher, where the 00 is the chat and has no handler, and there would be a warning. When
// the GS opens nothing leaves: the GS sends the hello.
TEST(ServerSessionTest, WhatFollowsTheAddressIsDropped)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    const ByteVector sentToTheConnectServer = tested.socket.sent;

    tested.socket.reads = {Join({AddressReply(GameHost, GamePort), Hello()})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingGameServer);

    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_TRUE(SameBytes(tested.socket.sent, sentToTheConnectServer));
    EXPECT_EQ(tested.Warnings(), Lines{});
}

// With the GameServer the 00 goes to its dispatcher, which has it as the chat (0x4e2b10, CL8 milestone 3): it is not
// the CS's hello and the session asks for no other list. What applies it decides with the scene: in scene 2,
// 0x4c6070 asks for the list through the GS without reading the packet (0x4c6098).
TEST(ServerSessionTest, WithTheGameServerThe00IsTheChat)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameServer());
    const ByteVector sentToTheConnectServer = tested.socket.sent;

    tested.socket.reads = {Hello()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_TRUE(SameBytes(tested.socket.sent, sentToTheConnectServer));
    EXPECT_EQ(tested.Warnings(), Lines{});
    EXPECT_EQ(tested.RoutedReceptions(), 1u);

    Client::FrontEnd::Out::ResendServerListRequest(tested.session.WorldSender(), tested.log);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({sentToTheConnectServer, ListRequest()})));
}

// Question 9: an empty list is an error that says so, and the session closes the CS.
TEST(ServerSessionTest, AnEmptyListFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {Bytes({0xC2, 0x00, 0x07, 0xF4, 0x06, 0x00, 0x00})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::EmptyServerList);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.socket.closes, 1);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, "la lista de servidores está vacía"));

    // The session asked for the close: it does not come back as a ConnectServerLost.
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::EmptyServerList);
}

// The empty list and the CS's close in the same Poll: the session fails on the list, which came first, and stops
// walking the batch.
TEST(ServerSessionTest, AnEmptyListBeforeTheCloseKeepsItsFailure)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {ServerList({})};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::EmptyServerList);
}

// The F4 05 is the CS's reply to a busy server, with the server's byte (the original's handler, 0x4c1bf0, does not
// read it). Like the original, the session asks the same CS for the list again (Q-C71), and with the new list waits
// for another choice.
TEST(ServerSessionTest, ABusyServerAsksForTheListAgain)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    const ByteVector sent = tested.socket.sent;

    tested.socket.reads = {BusyReply()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.session.GameServer(), std::nullopt);
    EXPECT_EQ(tested.session.ChosenServer(), std::nullopt);
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_EQ(tested.socket.connects.size(), 1u);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({sent, ListRequest()})));
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el servidor elegido está ocupado: se pide la lista otra vez"));

    tested.socket.reads = {ServerList({401})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    ASSERT_EQ(tested.session.ServerList().size(), 1u);
    EXPECT_EQ(tested.session.ServerList()[0].code, 401);
}

// Before the choice an F4 05 answers nothing: it is ignored with a warning (Q-C72).
TEST(ServerSessionTest, ABusyAnswerOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {BusyReply()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.Warnings(),
              Lines{"[warning] se ignora el aviso de servidor ocupado (F4 05): llegó fuera de turno"});
}

// An F4 03 before the list is not the address: it is ignored with a warning, without connecting to anything.
TEST(ServerSessionTest, AnUnexpectedPacketIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.session.GameServer(), std::nullopt);
    EXPECT_EQ(tested.socket.connects.size(), 1u);
    EXPECT_EQ(tested.Warnings(),
              Lines{"[warning] se ignora la dirección del GameServer (F4 03): llegó fuera de turno"});
}

// In 8 of 64 connections the original asks for the list twice (04 § El flujo de conexión): here a second hello is
// ignored with a warning and the F4 02 leaves only once.
TEST(ServerSessionTest, ASecondHelloIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {Hello()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se ignora el saludo del ConnectServer (00): llegó fuera de turno"});
}

// A second list, with the server already chosen, does not choose another.
TEST(ServerSessionTest, AListOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    const ByteVector sent = tested.socket.sent;

    tested.socket.reads = {ServerList({401})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_TRUE(SameBytes(tested.socket.sent, sent));
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se ignora la lista de servidores (F4 06): llegó fuera de turno"});
}

// The ConnectServer connection has no keys: an arriving C3 is Undecryptable. The session does nothing with it (the
// warning is the connection's, a single one) and the rest of the batch is dispatched.
TEST(ServerSessionTest, AnUndecryptablePacketIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {Join({Bytes({0xC3, 0x05, 0x11, 0x22, 0x33}), ServerList({LabServerCode})})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.session.ServerList().size(), 1u);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se descarta un C3 que llegó: esta conexión no tiene claves"});
}

// A list that says two servers and carries one does not read: it is ignored with a warning, and the session keeps
// waiting for one that works.
TEST(ServerSessionTest, AListThatDoesNotReadIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {Bytes({0xC2, 0x00, 0x0B, 0xF4, 0x06, 0x00, 0x02, 0x90, 0x01, 0x00, 0x00})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_TRUE(SameBytes(tested.socket.sent, Join({PetInfoRequest(), ListRequest()})));
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se ignora la lista de servidores (F4 06): no se puede leer"});
}

// The same with an address that ends before the port.
TEST(ServerSessionTest, AnAddressThatDoesNotReadIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());

    tested.socket.reads = {Bytes({0xC1, 0x06, 0xF4, 0x03, 0x31, 0x00})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_EQ(tested.session.GameServer(), std::nullopt);
    EXPECT_EQ(tested.socket.connects.size(), 1u);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se ignora la dirección del GameServer (F4 03): no se puede leer"});
}

// An F4 that ends at the opcode has no subcode: the Dispatcher gives Malformed without warning, and the session
// logs the warning, without the bytes.
TEST(ServerSessionTest, AMalformedPacketIsLogged)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {Bytes({0xC1, 0x03, 0xF4})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se descarta un paquete mal formado del ConnectServer"});
}
} // namespace
