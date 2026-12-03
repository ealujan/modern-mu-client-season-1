#include "Session/Dispatcher.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Network/Packet.h"

#include "support/Bytes.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Client::Session::Dispatcher: each packet's opcode and subcode to its handler (04, "El dispatcher 0x4e2b10"), and what
// has no handler logged once.
namespace
{
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Network::Packet;
using Client::Session::Dispatcher;
using Client::Session::DispatchResult;
using Client::Tests::Bytes;
using Client::Tests::PacketOf;
using Client::Tests::RecordingSink;

// The tests' opcodes: the keepalive (no subcode), the GameServer entry and the server list (with subcodes), and two
// that no test handles.
constexpr Client::Network::Opcode Keepalive{0x0E};
constexpr Client::Network::Opcode Join{0xF1};
constexpr Client::Network::Opcode ServerList{0xF4};
constexpr std::uint8_t NoHandler = 0x99;
constexpr std::uint8_t AnotherWithoutHandler = 0x98;

// A Dispatcher with its log, which keeps the lines.
struct DispatcherWithLog
{
    RecordingSink sink;
    Log log{sink, LogLevel::Info};
    Dispatcher dispatcher{log};
};

// A handler that records the bytes of each packet it gets.
struct Calls
{
    std::vector<std::vector<std::byte>> packets;

    Client::Session::Handler Record()
    {
        return [this](const Packet& packet) { packets.emplace_back(packet.Bytes().begin(), packet.Bytes().end()); };
    }
};

bool Contains(const std::string& line, const std::string& text)
{
    return line.find(text) != std::string::npos;
}

TEST(DispatcherTest, CallsTheHandlerOfTheOpcode)
{
    DispatcherWithLog tested;
    Calls keepalive;
    ASSERT_TRUE(tested.dispatcher.On(Keepalive, keepalive.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00}))), DispatchResult::Handled);

    ASSERT_EQ(keepalive.packets.size(), 1u);
    EXPECT_EQ(keepalive.packets[0], Bytes({0xC1, 0x04, 0x0E, 0x00}));
    EXPECT_TRUE(tested.sink.lines.empty());
}

// A C1's subcode is pkt[3]: C1 05 F1 01 01 is the login result (F1 01), and the 01 after it, the result, is the
// handler's to read.
TEST(DispatcherTest, RoutesBySubcode)
{
    DispatcherWithLog tested;
    Calls hello;
    Calls login;
    ASSERT_TRUE(tested.dispatcher.On(Join, Client::Network::Subcode{0x00}, hello.Record()));
    ASSERT_TRUE(tested.dispatcher.On(Join, Client::Network::Subcode{0x01}, login.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}))), DispatchResult::Handled);

    EXPECT_TRUE(hello.packets.empty());
    ASSERT_EQ(login.packets.size(), 1u);
    EXPECT_EQ(login.packets[0], Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}));
}

// In a C2 the opcode is pkt[3] and the subcode pkt[4]: the F4 06 list as FoxAnti leaves it.
TEST(DispatcherTest, TheSubcodeOfAC2IsAfterItsOpcode)
{
    DispatcherWithLog tested;
    Calls list;
    Calls request;
    ASSERT_TRUE(tested.dispatcher.On(ServerList, Client::Network::Subcode{0x06}, list.Record()));
    ASSERT_TRUE(tested.dispatcher.On(ServerList, Client::Network::Subcode{0x02}, request.Record()));
    const std::vector<std::byte> bytes = Bytes({0xC2, 0x00, 0x0B, 0xF4, 0x06, 0x00, 0x01, 0x90, 0x01, 0x00, 0x00});

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(bytes)), DispatchResult::Handled);

    EXPECT_TRUE(request.packets.empty());
    ASSERT_EQ(list.packets.size(), 1u);
    EXPECT_EQ(list.packets[0], bytes);
}

// Without a handler, Unknown each time, and a warning line the first time per opcode: it names the opcode and carries
// none of the packet's bytes (nor its type or size).
TEST(DispatcherTest, AnUnknownOpcodeIsLoggedOnce)
{
    DispatcherWithLog tested;

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, NoHandler, 0x00}))), DispatchResult::Unknown);
    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, NoHandler, 0x00}))), DispatchResult::Unknown);

    ASSERT_EQ(tested.sink.lines.size(), 1u);
    EXPECT_EQ(tested.sink.levels[0], LogLevel::Warning);
    EXPECT_TRUE(Contains(tested.sink.lines[0], "99")) << tested.sink.lines[0];
    EXPECT_FALSE(Contains(tested.sink.lines[0], "C1")) << tested.sink.lines[0];
    EXPECT_FALSE(Contains(tested.sink.lines[0], "04")) << tested.sink.lines[0];

    // Another opcode without a handler has its own line.
    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, AnotherWithoutHandler, 0x00}))),
              DispatchResult::Unknown);
    ASSERT_EQ(tested.sink.lines.size(), 2u);
    EXPECT_TRUE(Contains(tested.sink.lines[1], "98")) << tested.sink.lines[1];
}

// A subcode without a handler, in an opcode that has others: one line per opcode and subcode.
TEST(DispatcherTest, AnUnknownSubcodeIsLoggedOnce)
{
    DispatcherWithLog tested;
    Calls hello;
    ASSERT_TRUE(tested.dispatcher.On(Join, Client::Network::Subcode{0x00}, hello.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x7F, 0x00}))), DispatchResult::Unknown);
    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x7F, 0x00}))), DispatchResult::Unknown);

    EXPECT_TRUE(hello.packets.empty());
    ASSERT_EQ(tested.sink.lines.size(), 1u);
    EXPECT_EQ(tested.sink.levels[0], LogLevel::Warning);
    EXPECT_TRUE(Contains(tested.sink.lines[0], "F1")) << tested.sink.lines[0];
    EXPECT_TRUE(Contains(tested.sink.lines[0], "7F")) << tested.sink.lines[0];
    EXPECT_FALSE(Contains(tested.sink.lines[0], "C1")) << tested.sink.lines[0];

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x7E, 0x00}))), DispatchResult::Unknown);
    ASSERT_EQ(tested.sink.lines.size(), 2u);
    EXPECT_TRUE(Contains(tested.sink.lines[1], "7E")) << tested.sink.lines[1];
}

// C1 03 F1 ends at the opcode: the original reads pkt[3] all the same, a byte that never came (Q-C42).
TEST(DispatcherTest, AnOpcodeWithoutItsSubcodeIsMalformed)
{
    DispatcherWithLog tested;
    Calls hello;
    ASSERT_TRUE(tested.dispatcher.On(Join, Client::Network::Subcode{0x00}, hello.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x03, 0xF1}))), DispatchResult::Malformed);

    EXPECT_TRUE(hello.packets.empty());
}

// In a C2 the subcode is pkt[4]: C2 00 04 F4 ends at the opcode, like the C1 above.
TEST(DispatcherTest, AC2WithoutItsSubcodeIsMalformed)
{
    DispatcherWithLog tested;
    Calls list;
    ASSERT_TRUE(tested.dispatcher.On(ServerList, Client::Network::Subcode{0x06}, list.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC2, 0x00, 0x04, 0xF4}))), DispatchResult::Malformed);

    EXPECT_TRUE(list.packets.empty());
}

// Without subcodes, a packet that ends at the opcode is whole: the handler reads what follows, if it needs it.
TEST(DispatcherTest, AnOpcodeWithoutSubcodesNeedsNoMoreBytes)
{
    DispatcherWithLog tested;
    Calls keepalive;
    ASSERT_TRUE(tested.dispatcher.On(Keepalive, keepalive.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x03, 0x0E}))), DispatchResult::Handled);

    EXPECT_EQ(keepalive.packets.size(), 1u);
}

// A C3 arrives encrypted: its opcode travels inside and the Connection decrypts it before dispatching (CL4.3). Byte 2's
// 0E is not an opcode.
TEST(DispatcherTest, AnEncryptedPacketIsMalformed)
{
    DispatcherWithLog tested;
    Calls keepalive;
    ASSERT_TRUE(tested.dispatcher.On(Keepalive, keepalive.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC3, 0x05, 0x0E, 0x00, 0x00}))), DispatchResult::Malformed);

    EXPECT_TRUE(keepalive.packets.empty());
    EXPECT_TRUE(tested.sink.lines.empty());
}

// Registering twice is the table builder's mistake: the second On gives false and does not replace the first. A whole
// opcode also clashes with one of its subcodes, in both orders.
TEST(DispatcherTest, RegisteringTwiceKeepsTheFirst)
{
    DispatcherWithLog tested;
    Calls first;
    Calls second;
    ASSERT_TRUE(tested.dispatcher.On(Keepalive, first.Record()));
    EXPECT_FALSE(tested.dispatcher.On(Keepalive, second.Record()));
    EXPECT_FALSE(tested.dispatcher.On(Keepalive, Client::Network::Subcode{0x00}, second.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00}))), DispatchResult::Handled);
    EXPECT_EQ(first.packets.size(), 1u);
    EXPECT_TRUE(second.packets.empty());

    Calls login;
    ASSERT_TRUE(tested.dispatcher.On(Join, Client::Network::Subcode{0x01}, login.Record()));
    EXPECT_FALSE(tested.dispatcher.On(Join, Client::Network::Subcode{0x01}, second.Record()));
    EXPECT_FALSE(tested.dispatcher.On(Join, second.Record()));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}))), DispatchResult::Handled);
    EXPECT_EQ(login.packets.size(), 1u);
    EXPECT_TRUE(second.packets.empty());
}

// An empty handler is not registered: Dispatch would call it and std::function would throw bad_function_call.
TEST(DispatcherTest, AnEmptyHandlerIsNotRegistered)
{
    DispatcherWithLog tested;

    EXPECT_FALSE(tested.dispatcher.On(Keepalive, Client::Session::Handler{}));
    EXPECT_FALSE(tested.dispatcher.On(Join, Client::Network::Subcode{0x01}, Client::Session::Handler{}));

    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00}))), DispatchResult::Unknown);
    EXPECT_EQ(tested.dispatcher.Dispatch(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}))), DispatchResult::Unknown);
    // And it leaves nothing half done: they can be registered afterwards, F1's whole opcode too.
    Calls keepalive;
    Calls join;
    EXPECT_TRUE(tested.dispatcher.On(Keepalive, keepalive.Record()));
    EXPECT_TRUE(tested.dispatcher.On(Join, join.Record()));
}
} // namespace
