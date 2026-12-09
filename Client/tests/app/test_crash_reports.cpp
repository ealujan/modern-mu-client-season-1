#include "CrashReports/CrashpadReporter.h"

#include "App/Startup.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Diagnostics/CrashReporter.h"
#include "FrontEnd/Credentials.h"
#include "Network/SocketApi.h"
#include "support/LoopbackServer.h"
#include "support/RecordingSink.h"
#include "support/SessionHarness.h"
#include "support/SystemCrashReports.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#ifndef MU_CRASHPAD_HANDLER_DIR
#error "the CMake of the tests defines MU_CRASHPAD_HANDLER_DIR"
#endif

// The crash reports of ADR 0033 with a real Crashpad handler: each death test starts the reporter in a child, crashes
// it after a login that carried a known password, and reads what the handler kept and what it uploaded to a listener
// on 127.0.0.1.
namespace
{
using Client::CrashReports::CrashpadReporter;
using Client::CrashReports::HandlerFileName;
using Client::CrashReports::StartCrashReports;
using Client::Diagnostics::CrashReportMode;
using Client::Diagnostics::CrashReportSettings;
using Client::FrontEnd::Credentials;
using Client::Tests::LoopbackServer;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

constexpr std::string_view KnownPassword = "pw-7Q4x9Zk2";
// How long a crash may take to upload, and how long to wait to be sure it does not.
constexpr std::chrono::seconds UploadWait{10};
constexpr int StartFailedExit = 3;
constexpr int NotAMinidumpExit = 100;

std::filesystem::path Handler()
{
    return std::filesystem::path(MU_CRASHPAD_HANDLER_DIR) / HandlerFileName;
}

CrashReportSettings SettingsIn(const TemporaryFolder& folder, CrashReportMode mode)
{
    return CrashReportSettings{.mode = mode, .folder = folder.Path() / "Crashes", .version = "test"};
}

CrashReportSettings SendingTo(const LoopbackServer& server, const TemporaryFolder& folder)
{
    CrashReportSettings settings = SettingsIn(folder, CrashReportMode::Send);
    settings.uploadUrl = std::format("http://127.0.0.1:{}/", server.Port());
    return settings;
}

// The statement of a death test: the reporter starts, the real login request carries the password, and the process
// crashes with a write through a null pointer.
void CrashAfterTheLogin(const CrashReportSettings& settings, bool allowSending)
{
    if (!Client::Tests::SuppressSystemCrashReports())
    {
        std::_Exit(StartFailedExit);
    }
    auto reporter = CrashpadReporter::Start(settings, Handler());
    if (!reporter.HasValue())
    {
        std::_Exit(StartFailedExit);
    }
    reporter.Value()->AllowSending(allowSending);
    Client::Tests::LoggedInSession session;
    session.LogIn(Credentials{"user0001", std::string(KnownPassword)});
    volatile int* nothing = nullptr;
    *nothing = 1;
}

// The statement of a death test that only starts the reporter: the number of crashes it names as the exit code, or
// NotAMinidumpExit if one is not a minidump that exists.
void ExitWithTheCrashesNamed(const CrashReportSettings& settings)
{
    auto reporter = CrashpadReporter::Start(settings, Handler());
    if (!reporter.HasValue())
    {
        std::_Exit(StartFailedExit);
    }
    const std::vector<std::filesystem::path> crashes = reporter.Value()->CrashesSinceLastStart();
    const bool allMinidumps =
        std::ranges::all_of(crashes, [](const std::filesystem::path& crash)
                            { return crash.extension() == ".dmp" && std::filesystem::exists(crash); });
    std::_Exit(allMinidumps ? static_cast<int>(crashes.size()) : NotAMinidumpExit);
}

bool Crashed(int status)
{
#ifdef _WIN32
    return status != 0 && status != StartFailedExit;
#else
    return testing::KilledBySignal(SIGSEGV)(status);
#endif
}

std::vector<std::filesystem::path> MinidumpsIn(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error))
    {
        if (entry.is_regular_file(error) && entry.path().extension() == ".dmp")
        {
            found.push_back(entry.path());
        }
    }
    return found;
}

std::string ContentOf(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

// The password's bytes as ASCII and as UTF-16, in `bytes`.
bool HoldsThePassword(const std::string& bytes)
{
    std::string utf16;
    for (const char letter : KnownPassword)
    {
        utf16 += letter;
        utf16 += '\0';
    }
    return bytes.find(KnownPassword) != std::string::npos || bytes.find(utf16) != std::string::npos;
}

bool AFileHoldsThePassword(const std::filesystem::path& folder)
{
    std::error_code error;
    return std::ranges::any_of(std::filesystem::recursive_directory_iterator(folder, error),
                               [](const std::filesystem::directory_entry& entry)
                               { return entry.is_regular_file() && HoldsThePassword(ContentOf(entry.path())); });
}

// Whether `request` has its whole body, by its Content-Length.
bool IsWhole(const std::string& request)
{
    constexpr std::string_view HeaderEnd = "\r\n\r\n";
    constexpr std::string_view LengthName = "Content-Length: ";
    const std::size_t end = request.find(HeaderEnd);
    const std::size_t length = request.find(LengthName);
    if (end == std::string::npos || length == std::string::npos)
    {
        return false;
    }
    const std::size_t body = std::stoull(request.substr(length + LengthName.size()));
    return request.size() >= end + HeaderEnd.size() + body;
}

// What the handler uploads to `server` within UploadWait, answered with a 200; nothing if it does not.
std::optional<std::string> TheUpload(LoopbackServer& server)
{
    constexpr std::string_view Continue = "HTTP/1.1 100 Continue\r\n\r\n";
    constexpr std::string_view Done = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nmuret";
    const auto deadline = std::chrono::steady_clock::now() + UploadWait;
    bool accepted = false;
    bool continued = false;
    std::string request;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (!accepted)
        {
            accepted = server.Accept();
        }
        else
        {
            for (const std::byte byte : server.Read())
            {
                request += static_cast<char>(byte);
            }
            if (!continued && request.find("Expect: 100-continue") != std::string::npos)
            {
                continued = true;
                server.Write(std::as_bytes(std::span(Continue)));
            }
            if (IsWhole(request))
            {
                server.Write(std::as_bytes(std::span(Done)));
                return request;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return std::nullopt;
}

bool WaitForAMinidump(const TemporaryFolder& folder)
{
    return Client::Tests::RetryUntil([&folder] { return !MinidumpsIn(folder.Path()).empty(); });
}

TEST(CrashReportsTest, AGameCrashIsSentWithoutThePassword)
{
    const Client::Network::SocketApi::NetworkInit network;
    LoopbackServer server;
    const TemporaryFolder folder{"crash-sent"};

    EXPECT_EXIT(CrashAfterTheLogin(SendingTo(server, folder), true), Crashed, "");

    const std::optional<std::string> upload = TheUpload(server);
    ASSERT_TRUE(upload.has_value()) << "no upload within " << UploadWait.count() << " s";
    EXPECT_FALSE(HoldsThePassword(*upload));
    EXPECT_FALSE(AFileHoldsThePassword(folder.Path()));
}

TEST(CrashReportsTest, ALoginCrashStaysLocal)
{
    const Client::Network::SocketApi::NetworkInit network;
    LoopbackServer server;
    const TemporaryFolder folder{"crash-login"};

    EXPECT_EXIT(CrashAfterTheLogin(SendingTo(server, folder), false), Crashed, "");

    ASSERT_TRUE(WaitForAMinidump(folder));
    EXPECT_FALSE(TheUpload(server).has_value());
    EXPECT_EQ(MinidumpsIn(folder.Path()).size(), 1u);
}

TEST(CrashReportsTest, AnAutoLoginRunNeverSends)
{
    const Client::Network::SocketApi::NetworkInit network;
    LoopbackServer server;
    const TemporaryFolder folder{"crash-auto-login"};
    CrashReportSettings settings = SendingTo(server, folder);
    settings.autoLogin = true;

    EXPECT_EXIT(CrashAfterTheLogin(settings, true), Crashed, "");

    ASSERT_TRUE(WaitForAMinidump(folder));
    EXPECT_FALSE(TheUpload(server).has_value());
}

TEST(CrashReportsTest, OffStartsNothing)
{
    const TemporaryFolder folder{"crash-off"};
    CrashReportSettings settings = SettingsIn(folder, CrashReportMode::Off);
    settings.folder = folder.Path();

    const auto reporter = CrashpadReporter::Start(settings, Handler());

    EXPECT_FALSE(reporter.HasValue());
    EXPECT_TRUE(std::filesystem::is_empty(folder.Path()));
}

TEST(CrashReportsTest, AMissingHandlerOnlyWarns)
{
    const TemporaryFolder folder{"crash-no-handler"};
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    Client::App::Startup startup;
    startup.folder = folder.Path();

    const std::unique_ptr<CrashpadReporter> reporter = StartCrashReports(startup, folder.Path(), log);

    EXPECT_EQ(reporter, nullptr);
    EXPECT_EQ(std::ranges::count(sink.levels, Client::Core::LogLevel::Warning), 1);
}

TEST(CrashReportsTest, TheFolderIsBesideTheLog)
{
    const TemporaryFolder folder{"crash-beside-log"};
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    Client::App::Startup startup;
    startup.folder = folder.Path() / "executable";
    startup.config.logPath = folder.Path() / "logs" / "session.log";

    const std::unique_ptr<CrashpadReporter> reporter = StartCrashReports(startup, Handler().parent_path(), log);

    ASSERT_NE(reporter, nullptr);
    EXPECT_TRUE(std::filesystem::is_directory(folder.Path() / "logs" / "Crashes"));
    EXPECT_FALSE(std::filesystem::exists(startup.folder / "Crashes"));
}

TEST(CrashReportsTest, TheNextStartNamesTheCrash)
{
    const TemporaryFolder folder{"crash-next-start"};
    const CrashReportSettings settings = SettingsIn(folder, CrashReportMode::Local);

    EXPECT_EXIT(CrashAfterTheLogin(settings, false), Crashed, "");
    ASSERT_TRUE(WaitForAMinidump(folder));

    EXPECT_EXIT(ExitWithTheCrashesNamed(settings), testing::ExitedWithCode(1), "");
    EXPECT_EXIT(ExitWithTheCrashesNamed(settings), testing::ExitedWithCode(0), "");
}
} // namespace
