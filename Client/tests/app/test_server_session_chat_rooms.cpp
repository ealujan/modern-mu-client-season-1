#include "Session/ServerSession.h"

#include "Session/GamePanelSet.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Network/SocketError.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"

#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/LetterModel.h"
#include "Ui/OldWindows.h"

#include "support/AppPrinters.h"
#include "support/BareWorld.h"
#include "support/Bytes.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/ServerSessionHarness.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// The chat rooms' connections through ServerSession (Chat::IChatRoomLinks): each room has its own socket, and what
// arrives through it goes to the room's chat.
namespace
{
using Client::Core::LogLevel;
using Client::Network::IdentityObfuscation;
using Client::Network::SocketError;
using Client::Session::ServerSession;
using Client::Tests::Bytes;
using Client::Tests::FakeSocket;
using Client::Tests::SameBytes;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::PaddingSeed;

using std::chrono::seconds;

// The chat rooms with a friend (CL9 milestone 10, P-C211): each with its socket, which EnableChatRooms' factory
// builds and which is noted here for the script.
struct ChatRoomHarness
{
    ChatRoomHarness()
    {
        tested.session.EnableChatRooms(Client::Session::ChatRoomSockets{.make =
                                                                            [this]
                                                                        {
                                                                            auto socket =
                                                                                std::make_unique<FakeSocket>();
                                                                            socket->pollsUntilConnected =
                                                                                connectingPolls;
                                                                            socket->connectResult = connectResult;
                                                                            sockets.push_back(socket.get());
                                                                            return socket;
                                                                        },
                                                                        .obfuscation = &IdentityObfuscation::Shared(),
                                                                        .paddingSeed = PaddingSeed});
    }

    Harness tested{IdentityObfuscation::Shared()};
    std::vector<FakeSocket*> sockets;
    int connectingPolls = 1;
    std::optional<SocketError> connectResult;
};

// 0x49de50 connects to 55980 at the CA's IP; the C1 10 00 waits for the connect (0x493530) and leaves as is; what
// arrives goes to the world with the window (0x49e510 → 0x4e1d50 with 1); every 15 s, with the room noted, the ping
// (timer 1002); an open room's FD_CLOSE leaves it noted until CloseChatRoom (0x49e480 → 0x4e8380).
TEST(ServerSessionTest, AChatRoomHasItsOwnConnection)
{
    ChatRoomHarness rooms;
    ServerSession& session = rooms.tested.session;
    rooms.tested.AdvanceTo(std::chrono::seconds{15});
    ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_TRUE(rooms.tested.TakeApplied().empty());

    session.OpenChatRoom(0x0304, 42, "10.0.0.9");
    ASSERT_EQ(rooms.sockets.size(), 1u);
    FakeSocket& socket = *rooms.sockets[0];
    ASSERT_EQ(socket.connects.size(), 1u);
    EXPECT_EQ(socket.connects[0].host, "10.0.0.9");
    EXPECT_EQ(socket.connects[0].port, 55980);
    EXPECT_EQ(session.ChatRoomCount(), 1u);
    const Client::Protocol::Outgoing join = Client::Protocol::Messenger::WriteJoin(0x0304, 77);
    const ByteVector joinBytes(join.packet.Bytes().begin(), join.packet.Bytes().end());
    session.SendToChatRoom(0x0304, join);
    EXPECT_TRUE(socket.sent.empty());

    socket.reads = {Bytes({0xc1, 0x04, 0x00, 0x01})};
    ASSERT_TRUE(session.Poll().HasValue());
    ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_TRUE(SameBytes(socket.sent, joinBytes));
    EXPECT_EQ(rooms.tested.TakeApplied(), (Lines{"un paquete de 4 bytes al chat de la ventana 42"}));

    rooms.tested.AdvanceTo(std::chrono::seconds{30});
    ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_EQ(rooms.tested.TakeApplied(), (Lines{"el aviso de las salas del chat"}));

    socket.peerClosed = true;
    ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_EQ(rooms.tested.TakeApplied(), (Lines{"el cierre de la sala 772 del chat de la ventana 42, abierta"}));
    EXPECT_EQ(session.ChatRoomCount(), 1u);

    session.CloseChatRoom(0x0304);
    EXPECT_EQ(session.ChatRoomCount(), 0u);
    session.SendToChatRoom(0x0304, Client::Protocol::Messenger::WritePing());
    EXPECT_TRUE(rooms.tested.Logged(LogLevel::Warning, "no tiene conexión"));
}

// 0x4e2a60's handlers read each room packet by position without looking at its length (Q-C1011): one shorter than
// what its handler reads is ignored with a warning without the text, one per opcode (00, 01, 02, 04 and 0D), and the
// session goes on. A 0D with its '\0' inside, shorter than pkt[0x68], reaches the world.
TEST(ServerSessionTest, AShortChatRoomPacketIsIgnoredAndTheSessionGoesOn)
{
    ChatRoomHarness rooms;
    ServerSession& session = rooms.tested.session;
    session.OpenChatRoom(0x0304, 42, "10.0.0.9");
    ASSERT_EQ(rooms.sockets.size(), 1u);
    FakeSocket& socket = *rooms.sockets[0];
    socket.reads = {Bytes({0xc1, 0x03, 0x00}),
                    Bytes({0xc1, 0x08, 0x01, 0x00, 0x05, 'H', 'o', 'r'}),
                    Bytes({0xc1, 0x0b, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 'H', 'o'}),
                    Bytes({0xc1, 0x07, 0x04, 0x01, 0x0a, 'h', 'o'}),
                    Bytes({0xc1, 0x0a, 0x0d, 0x00, 0x00, 'q', 'u', 'e', 's', 'o'}),
                    Bytes({0xc1, 0x0b, 0x0d, 0x00, 0x00, 'q', 'u', 'e', 's', 'o', 0x00})};
    for (int poll = 0; poll < 8; ++poll)
        ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_EQ(rooms.tested.TakeApplied(), (Lines{"un paquete de 11 bytes al chat de la ventana 42"}));
    EXPECT_EQ(rooms.tested.CountLogged(LogLevel::Warning, "de la sala 772 del chat con un amigo"), 5u);
    EXPECT_FALSE(rooms.tested.Logged(LogLevel::Warning, "queso"));
    EXPECT_FALSE(rooms.tested.Logged(LogLevel::Warning, "Hor"));
    EXPECT_EQ(session.Failure(), std::nullopt);
    EXPECT_EQ(session.ChatRoomCount(), 1u);
}

// The failing connect: the room is forgotten (0x49de50 does not note it). A room that already has its own does not
// open another.
TEST(ServerSessionTest, AChatRoomThatDoesNotConnectIsForgotten)
{
    ChatRoomHarness rooms;
    rooms.connectResult = SocketError::Refused;
    ServerSession& session = rooms.tested.session;
    session.OpenChatRoom(9, 7, "10.0.0.9");
    session.OpenChatRoom(9, 8, "10.0.0.9");
    EXPECT_EQ(rooms.sockets.size(), 1u);
    ASSERT_TRUE(session.Poll().HasValue());
    ASSERT_TRUE(session.Poll().HasValue());
    EXPECT_EQ(rooms.tested.TakeApplied(), (Lines{"el cierre de la sala 9 del chat de la ventana 7, sin abrir"}));
    EXPECT_EQ(session.ChatRoomCount(), 0u);
}

// 0x4be644 → 0x4aeda0 (0x4af1f7) → 0x48e710 → 0x48e830 → 0x48ea50: on exit the old windows go with their destructors,
// and the chat's (0x493160, 0x49318c → 0x493a70) leaves its room with a C1 03 01 before its connection closes.
TEST(ServerSessionTest, TheExitLeavesTheRoomOfEachChatWindow)
{
    const auto world = std::make_unique<Client::Tests::BareWorld>();
    // The room's socket goes away with its room: what it sent is kept here.
    std::vector<std::byte> sent;
    int sockets = 0;
    Harness tested(IdentityObfuscation::Shared(), Client::Tests::ServerSessionSupport::Settings(), &world->resources);
    ServerSession& session = tested.session;
    session.EnableChatRooms(Client::Session::ChatRoomSockets{.make =
                                                                 [&sent, &sockets]
                                                             {
                                                                 auto socket = std::make_unique<FakeSocket>();
                                                                 socket->pollsUntilConnected = 1;
                                                                 socket->sentCopy = &sent;
                                                                 ++sockets;
                                                                 return socket;
                                                             },
                                                             .obfuscation = &IdentityObfuscation::Shared(),
                                                             .paddingSeed = PaddingSeed});
    session.OpenChatRoom(0x0304, 42, "10.0.0.9");
    ASSERT_EQ(sockets, 1);
    ASSERT_TRUE(session.Poll().HasValue());
    ASSERT_TRUE(session.Poll().HasValue());
    Client::Ui::OldWindowManager& manager = world->world.Runtime().oldWindows;
    Client::Ui::OldWindow chat;
    chat.kind = Client::Ui::OldWindowKind::ChatWindow;
    chat.base.id = 42;
    chat.chat.room = 0x0304;
    manager.windows.emplace(42, std::move(chat));
    manager.chatRooms.rooms.emplace(0x0304, Client::Ui::ChatRoom{.room = 0x0304, .window = 42});
    ASSERT_TRUE(sent.empty());

    session.ReleaseTheOldWindowsOnExit();

    EXPECT_TRUE(SameBytes(sent, Bytes({0xc1, 0x03, 0x01})));
    EXPECT_EQ(session.ChatRoomCount(), 0u);
    EXPECT_TRUE(manager.windows.empty());
    EXPECT_TRUE(manager.chatRooms.rooms.empty());
}

// Without EnableChatRooms (no network), the room does not open and warns.
TEST(ServerSessionTest, WithoutChatRoomSocketsNoRoomOpens)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.OpenChatRoom(9, 7, "10.0.0.9");
    EXPECT_EQ(tested.session.ChatRoomCount(), 0u);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "no hay red para las salas"));
}
} // namespace
