#include "Network/SendQueue.h"

#include "Network/ISocket.h"
#include "Network/SocketError.h"
#include "support/Bytes.h"
#include "support/ClaimsMoreSocket.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// Client::Network::SendQueue: the send that did not fit, with a cursor (CL4.1, step 5; Q-C11), over a FakeSocket that
// takes what the script says.
namespace
{
using Client::Network::ConnectProgress;
using Client::Network::MaxPendingSend;
using Client::Network::SendQueue;
using Client::Network::SendQueueError;
using Client::Network::SocketError;
using Client::Tests::Bytes;
using Client::Tests::ClaimsMoreSocket;
using Client::Tests::FakeSocket;
using Client::Tests::SameBytes;

using ByteVector = std::vector<std::byte>;

constexpr std::uint16_t AnyPort = 44405;

// `count` bytes that do not repeat every 256, from `first`: a shifted or repeated byte shows.
ByteVector Sequence(std::size_t first, std::size_t count)
{
    ByteVector bytes;
    bytes.reserve(count);
    for (std::size_t index = first; index < first + count; ++index)
    {
        bytes.push_back(static_cast<std::byte>(index * 7 + index / 256));
    }
    return bytes;
}

class SendQueueTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_EQ(m_socket.StartConnect("127.0.0.1", AnyPort).Value(), ConnectProgress::Connected);
    }

    FakeSocket m_socket;
    SendQueue m_queue;
};

TEST_F(SendQueueTest, SendsEverythingWhenTheSocketTakesIt)
{
    const ByteVector bytes = Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9});

    EXPECT_EQ(m_queue.Push(bytes), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), bytes.size());
    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);

    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_TRUE(SameBytes(m_socket.sent, bytes));
}

// Q-C11: 0x4e87b0's drain, with this script, sends 00 01 02 03 on the first FD_WRITE and 00 01 02 03 04 05 on the
// second: it repeats 00..03 and loses 06..09 (CL4.0, step 5). With the cursor, 00..09 go out once and in order.
TEST_F(SendQueueTest, PartialSendsKeepTheOrder)
{
    const ByteVector bytes = Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    m_socket.sendLimits = {std::size_t{2}, std::size_t{2}, std::nullopt};
    ASSERT_EQ(m_queue.Push(bytes), std::nullopt);

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), 6u);
    EXPECT_TRUE(SameBytes(m_socket.sent, Bytes({0, 1, 2, 3})));

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_TRUE(SameBytes(m_socket.sent, bytes));
}

// The original queues if `pending + new < 0x2001`, and otherwise closes.
TEST_F(SendQueueTest, FillsUpToTheOriginalBuffer)
{
    EXPECT_EQ(m_queue.Push(Sequence(0, MaxPendingSend)), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), MaxPendingSend);

    EXPECT_EQ(m_queue.Push(Bytes({0xFF})), SendQueueError::Full);
    EXPECT_EQ(m_queue.Pending(), MaxPendingSend);

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_TRUE(SameBytes(m_socket.sent, Sequence(0, MaxPendingSend)));
}

TEST_F(SendQueueTest, MoreThanTheBufferInOnePushIsFull)
{
    EXPECT_EQ(m_queue.Push(Sequence(0, MaxPendingSend + 1)), SendQueueError::Full);
    EXPECT_EQ(m_queue.Pending(), 0u);
}

// What already went out takes no room: the cursor does not grow the buffer.
TEST_F(SendQueueTest, ReusesTheBufferAfterAPartialSend)
{
    constexpr std::size_t Half = MaxPendingSend / 2;
    ASSERT_EQ(m_queue.Push(Sequence(0, MaxPendingSend)), std::nullopt);
    m_socket.sendLimits = {Half, std::nullopt};
    ASSERT_EQ(m_queue.Flush(m_socket), std::nullopt);
    ASSERT_EQ(m_queue.Pending(), Half);

    EXPECT_EQ(m_queue.Push(Sequence(MaxPendingSend, Half)), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), MaxPendingSend);
    EXPECT_EQ(m_queue.Push(Bytes({0xFF})), SendQueueError::Full);

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_TRUE(SameBytes(m_socket.sent, Sequence(0, MaxPendingSend + Half)));
}

// The new goes behind the pending: the original's inline send (0x4b1664) calls send without looking at the queue, and a
// new packet goes before the rest of the previous one.
TEST_F(SendQueueTest, NewBytesWaitBehindThePending)
{
    ASSERT_EQ(m_queue.Push(Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9})), std::nullopt);
    m_socket.sendLimits = {std::size_t{6}, std::nullopt};
    ASSERT_EQ(m_queue.Flush(m_socket), std::nullopt);
    ASSERT_EQ(m_queue.Pending(), 4u);

    EXPECT_EQ(m_queue.Push(Bytes({0x0A, 0x0B})), std::nullopt);
    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);

    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_TRUE(SameBytes(m_socket.sent, Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x0A, 0x0B})));
}

TEST_F(SendQueueTest, NoSocketErrorBeforeTheFirst)
{
    EXPECT_EQ(m_queue.LastSocketError(), std::nullopt);

    ASSERT_EQ(m_queue.Push(Bytes({0, 1, 2})), std::nullopt);
    ASSERT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_queue.LastSocketError(), std::nullopt);
}

TEST_F(SendQueueTest, ASocketErrorIsReported)
{
    const ByteVector bytes = Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    ASSERT_EQ(m_queue.Push(bytes), std::nullopt);
    m_socket.sendError = SocketError::Closed;

    EXPECT_EQ(m_queue.Flush(m_socket), SendQueueError::Socket);
    EXPECT_EQ(m_queue.LastSocketError(), SocketError::Closed);
    EXPECT_EQ(m_queue.Pending(), bytes.size());

    // The pending part stayed whole: with the socket back, it all goes out.
    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_TRUE(SameBytes(m_socket.sent, bytes));
}

// An error halfway through a Flush: what went out does not come back, the rest stays. If the cursor went back to where
// the Flush began, the second would send 00 01 again.
TEST_F(SendQueueTest, AnErrorMidFlushKeepsWhatDidNotLeave)
{
    ASSERT_EQ(m_queue.Push(Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9})), std::nullopt);
    m_socket.sendLimits = {std::size_t{2}, SocketError::Closed};

    EXPECT_EQ(m_queue.Flush(m_socket), SendQueueError::Socket);
    EXPECT_EQ(m_queue.LastSocketError(), SocketError::Closed);
    EXPECT_EQ(m_queue.Pending(), 8u);
    EXPECT_TRUE(SameBytes(m_socket.sent, Bytes({0, 1})));

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_TRUE(SameBytes(m_socket.sent, Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9})));
}

// A broken socket that claims to have taken more than given: the queue takes it as all taken, and the cursor does not
// pass the end (without the limit, Pending would wrap and Flush keep asking).
TEST_F(SendQueueTest, ASocketThatClaimsMoreDoesNotRunOff)
{
    ClaimsMoreSocket socket;
    ASSERT_EQ(m_queue.Push(Bytes({0, 1, 2, 3, 4, 5, 6, 7, 8, 9})), std::nullopt);

    EXPECT_EQ(m_queue.Flush(socket), std::nullopt);

    EXPECT_EQ(socket.sends, 1);
    EXPECT_EQ(m_queue.Pending(), 0u);
    // The buffer is entirely free.
    EXPECT_EQ(m_queue.Push(Sequence(0, MaxPendingSend)), std::nullopt);
}

TEST_F(SendQueueTest, FlushingNothingDoesNotCallTheSocket)
{
    m_socket.sendError = SocketError::Failed;

    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_EQ(m_socket.sendError, SocketError::Failed);
}

TEST_F(SendQueueTest, ClearDropsThePending)
{
    ASSERT_EQ(m_queue.Push(Bytes({0, 1, 2})), std::nullopt);

    m_queue.Clear();

    EXPECT_EQ(m_queue.Pending(), 0u);
    EXPECT_EQ(m_queue.Flush(m_socket), std::nullopt);
    EXPECT_TRUE(m_socket.sent.empty());
    EXPECT_EQ(m_queue.Push(Sequence(0, MaxPendingSend)), std::nullopt);
}
} // namespace
