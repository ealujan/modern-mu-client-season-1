#include "Main/HostDevices.h"

#include "App/Startup.h"
#include "Network/IdentityObfuscation.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"

#include "support/TestGameServer.h"

#include <gtest/gtest.h>

// Client::Main::ServerOf: what the startup read reaches the session's settings.
namespace
{
using Client::App::ServerStartup;
using Client::Main::HostDevices;
using Client::Main::ServerOf;
using Client::Network::IdentityObfuscation;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Tests::GameClientKeys;

TEST(HostDevicesTest, TheSessionTakesTheStartupsServer)
{
    HostDevices host;
    const ServerStartup startup{
        .connectServer = {"10.0.0.1", 55901},
        .credentials = {},
        .keys = GameClientKeys(),
        .mainCheckFile = "main.exe",
        .build = {.version = PaddedText<VersionSize>("09908"), .serial = PaddedText<SerialSize>("ABC")}};

    const auto server = ServerOf(startup, host, IdentityObfuscation::Shared());

    EXPECT_EQ(server.settings.connectServer.host, "10.0.0.1");
    EXPECT_EQ(server.settings.connectServer.port, 55901);
    EXPECT_EQ(server.settings.mainCheckFile, "main.exe");
    EXPECT_EQ(server.settings.build.version, startup.build.version);
    EXPECT_EQ(server.settings.build.serial, startup.build.serial);
}
} // namespace
