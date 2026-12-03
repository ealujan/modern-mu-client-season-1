#include "support/FakeServers.h"

#include "Core/IClock.h"
#include "Network/ISocket.h"
#include "Network/SocketApi.h"
#include "Network/SocketError.h"
#include "Network/SystemResolver.h"
#include "Network/SystemSocket.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/LoopbackServer.h"
#include "support/NetworkPrinters.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// support/FakeServers.h: what they do with something that is not in 04's script. ServerSessionLoopbackTest walks the
// good path with the real session; here, a hand-made SystemSocket sends what it should not, and the server says so and
// cuts.
namespace
{
using Client::Network::ConnectProgress;
using Client::Network::SocketError;
using Client::Network::SystemResolver;
using Client::Network::SystemSocket;
using Client::Network::SocketApi::NetworkInit;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::FakeServers;
using Client::Tests::GameServerKeys;
using Client::Tests::RetryUntil;

using Lines = std::vector<std::string>;

constexpr std::chrono::seconds SyntheticIdleTimeout{30};

// Makes the deadline expire between the parser's error and its postprocessing. The socket's delivery may take as long
// as it needs: the clock only moves when the double has noted the complaint. So the test does not depend on sleeps nor
// presents this synthetic deadline as a measurement of the original GS.
class DeadlineOnComplaintClock final : public Client::Core::IClock
{
public:
    Client::Core::Duration Now() override
    {
        return complaints && !complaints->empty() ? SyntheticIdleTimeout : Client::Core::Duration::zero();
    }

    void SleepFor(Client::Core::Duration) override
    {
        FAIL() << "el reloj de este test no duerme";
    }

    const Lines* complaints = nullptr;
};

TEST(FakeServersTest, AFramingFailureDoesNotBecomeAnIdleExpiry)
{
    const NetworkInit network;
    ASSERT_TRUE(network.IsReady()) << "WSAStartup: " << network.SystemError();
    DeadlineOnComplaintClock clock;
    FakeServers servers(GameServerKeys(), clock, SyntheticIdleTimeout);
    clock.complaints = &servers.Complaints();
    SystemResolver resolver;
    SystemSocket socket(resolver);
    const auto started = socket.StartConnect("127.0.0.1", servers.GameServerPort());
    ASSERT_TRUE(started.HasValue());
    ASSERT_TRUE(RetryUntil(
        [&]
        {
            const auto progress = socket.PollConnect();
            return progress.HasValue() && progress.Value() == ConnectProgress::Connected;
        }));

    const std::vector<std::byte> invalidHeader = Bytes({0x00});
    const auto sent = socket.Send(invalidHeader);
    ASSERT_TRUE(sent.HasValue());
    ASSERT_EQ(sent.Value(), invalidHeader.size());
    ASSERT_TRUE(RetryUntil(
        [&]
        {
            servers.Poll();
            return !servers.Complaints().empty();
        }));

    EXPECT_EQ(servers.Complaints(), Lines{"el GameServer no puede cortar lo que mandó el cliente"});
    EXPECT_FALSE(servers.IdleExpired());
    EXPECT_EQ(servers.Keepalives(), 0u);
    EXPECT_FALSE(servers.SawLogin());
}

// The first thing the client must send the CS is the A9: an F4 02 before it is not answered, stays in Complaints() and
// the CS cuts, so the client sees the close.
TEST(FakeServersTest, TheConnectServerComplainsAboutWhatIsNotInTheScript)
{
    const NetworkInit network;
    ASSERT_TRUE(network.IsReady()) << "WSAStartup: " << network.SystemError();
    FakeServers servers(GameServerKeys());
    SystemResolver resolver;
    SystemSocket socket(resolver);
    const auto started = socket.StartConnect("127.0.0.1", servers.ConnectServerPort());
    ASSERT_TRUE(started.HasValue());
    bool connected = started.Value() == ConnectProgress::Connected;
    ASSERT_TRUE(RetryUntil(
        [&]
        {
            if (!connected)
            {
                const auto polled = socket.PollConnect();
                connected = polled.HasValue() && polled.Value() == ConnectProgress::Connected;
            }
            return connected;
        }));

    const std::vector<std::byte> listRequest = Bytes({0xC1, 0x04, 0xF4, 0x02});
    const auto sent = socket.Send(listRequest);
    ASSERT_TRUE(sent.HasValue());
    ASSERT_EQ(sent.Value(), listRequest.size());
    EXPECT_TRUE(RetryUntil(
        [&]
        {
            servers.Poll();
            return !servers.Complaints().empty();
        }));

    EXPECT_EQ(servers.Complaints(), Lines{"el ConnectServer esperaba el A9 del 04 y llegó otra cosa"});
    std::optional<SocketError> error;
    EXPECT_TRUE(RetryUntil(
        [&]
        {
            std::array<std::byte, 16> buffer{};
            error = ErrorOf(socket.Receive(buffer));
            return error.has_value();
        }));
    EXPECT_EQ(error, SocketError::Closed);
    EXPECT_FALSE(servers.SawLogin());
}
} // namespace
