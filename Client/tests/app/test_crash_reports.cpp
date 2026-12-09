#include "CrashReports/CrashpadReporter.h"

#include "App/Startup.h"
#include "Core/Environment.h"
#include "CrashReports/ReportsSlot.h"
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
#include <cctype>
#include <cstddef>
#include <cstdint>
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
#include <utility>
#include <vector>

// setenv, unsetenv and _putenv_s are in the C header only.
#include <stdlib.h> // NOLINT(modernize-deprecated-headers)

#ifndef MU_CRASHPAD_HANDLER_DIR
#error "the CMake of the tests defines MU_CRASHPAD_HANDLER_DIR"
#endif

// The crash reports of ADR 0033 with a real Crashpad handler: each death test starts the reporter in a child, crashes
// it after a login that carried a known password, and reads what the handler kept and what it uploaded to a listener
// on 127.0.0.1.
//
// A death test runs in a child that is a fork on Linux (the default "fast" style) but a fresh run of this binary on
// Windows and in the "threadsafe" style: that run starts the test body from the top. So the folder and the listener
// belong to the parent alone, which passes their path and port to the child through two environment variables set
// before the death test; CrashScenario below does both sides. The child only starts the reporter and crashes.
namespace
{
using Client::CrashReports::CrashpadReporter;
using Client::CrashReports::HandlerFileName;
using Client::CrashReports::MaxReportSlots;
using Client::CrashReports::ReportsSlot;
using Client::CrashReports::StartCrashReports;
using Client::Diagnostics::CrashReportMode;
using Client::Diagnostics::CrashReportSettings;
using Client::FrontEnd::Credentials;
using Client::Tests::LoopbackServer;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

constexpr std::string_view KnownPassword = "pw-7Q4x9Zk2";
// How long a crash may take to upload.
constexpr std::chrono::seconds UploadWait{10};
// How long to wait to be sure that nothing is uploaded: the handler's upload thread scans within a second or two.
constexpr std::chrono::seconds NoUploadWait{3};
constexpr std::chrono::milliseconds PollInterval{5};
constexpr int StartFailedExit = 3;
constexpr int NotAMinidumpExit = 100;
constexpr const char* FolderVariable = "MURET_CRASH_TEST_FOLDER";
constexpr const char* PortVariable = "MURET_CRASH_TEST_PORT";

void SetVariable(const char* name, const std::string& value)
{
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

void RemoveVariable(const char* name)
{
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

// The folder and the listener of one test. The parent creates them and publishes them in the environment; a child
// that re-runs the test body finds the variables and takes the same folder and port without creating anything, so
// only the parent listens and only the parent deletes the folder.
class CrashScenario
{
public:
    explicit CrashScenario(std::string_view name)
    {
        const std::optional<std::string> inheritedFolder = Client::Core::ReadEnvironmentVariable(FolderVariable);
        const std::optional<std::string> inheritedPort = Client::Core::ReadEnvironmentVariable(PortVariable);
        if (inheritedFolder && inheritedPort)
        {
            m_folder = *inheritedFolder;
            m_port = static_cast<std::uint16_t>(std::stoul(*inheritedPort));
            return;
        }
        m_network.emplace();
        m_server.emplace();
        m_temporary.emplace(name);
        m_folder = m_temporary->Path();
        m_port = m_server->Port();
        SetVariable(FolderVariable, m_folder.string());
        SetVariable(PortVariable, std::to_string(m_port));
    }

    ~CrashScenario()
    {
        if (m_temporary)
        {
            RemoveVariable(FolderVariable);
            RemoveVariable(PortVariable);
        }
    }

    CrashScenario(const CrashScenario&) = delete;
    CrashScenario& operator=(const CrashScenario&) = delete;

    [[nodiscard]] const std::filesystem::path& Folder() const
    {
        return m_folder;
    }

    // Whether this is the test's own process and not a death test's child that re-runs the body.
    [[nodiscard]] bool IsParent() const
    {
        return m_temporary.has_value();
    }

    [[nodiscard]] std::uint16_t Port() const
    {
        return m_port;
    }

    // The listener; only in the parent.
    [[nodiscard]] LoopbackServer& Server()
    {
        return *m_server;
    }

private:
    std::optional<Client::Network::SocketApi::NetworkInit> m_network;
    std::optional<LoopbackServer> m_server;
    std::optional<TemporaryFolder> m_temporary;
    std::filesystem::path m_folder;
    std::uint16_t m_port = 0;
};

std::filesystem::path Handler()
{
    return std::filesystem::path(MU_CRASHPAD_HANDLER_DIR) / HandlerFileName;
}

CrashReportSettings SettingsIn(const std::filesystem::path& folder, CrashReportMode mode)
{
    return CrashReportSettings{
        .mode = mode, .uploadUrl = {}, .folder = folder / "Crashes", .version = "test", .attachments = {}};
}

CrashReportSettings SendingTo(const CrashScenario& scenario)
{
    CrashReportSettings settings = SettingsIn(scenario.Folder(), CrashReportMode::Send);
    settings.uploadUrl = std::format("http://127.0.0.1:{}/", scenario.Port());
    return settings;
}

// A client's startup whose log is `folder/logs/session.log`, so its reports are in `folder/logs/Crashes`.
Client::App::Startup StartupIn(const std::filesystem::path& folder)
{
    Client::App::Startup startup;
    startup.folder = folder / "executable";
    startup.config.logPath = folder / "logs" / "session.log";
    return startup;
}

std::filesystem::path ReportsRootOf(const std::filesystem::path& folder)
{
    return folder / "logs" / "Crashes";
}

// The fault of a death test: a write through a null pointer, on a thread of its own. On Windows gtest wraps the test
// body in a structured-exception __try, so a fault on the test's thread is caught there and never reaches the
// unhandled-exception filter Crashpad installs; a new thread has no __try above it.
void CrashOnAnotherThread()
{
    std::thread crashing(
        []
        {
            volatile int* nothing = nullptr;
            *nothing = 1;
        });
    crashing.join();
}

// The statement of a death test: the reporter starts, the real login request carries the password, and the process
// crashes.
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
    CrashOnAnotherThread();
}

// The statement of a death test that starts the reporter, allows sending and stays alive for NoUploadWait, long
// enough for the handler to scan the database; then it exits with 0.
void AllowSendingForAWhile(const CrashReportSettings& settings)
{
    auto reporter = CrashpadReporter::Start(settings, Handler());
    if (!reporter.HasValue())
    {
        std::_Exit(StartFailedExit);
    }
    reporter.Value()->AllowSending(true);
    std::this_thread::sleep_for(NoUploadWait);
    std::_Exit(0);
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

// The statement of a death test that starts the reports of a client whose first slot another process holds: 1 if its
// reports are in the folder of slot 1 (and the settings written there), 0 if in another, StartFailedExit if none.
void ExitWithTheSlotItTook(const std::filesystem::path& folder)
{
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    const std::unique_ptr<CrashpadReporter> reporter =
        StartCrashReports(StartupIn(folder), Handler().parent_path(), log);
    if (!reporter)
    {
        std::_Exit(StartFailedExit);
    }
    std::_Exit(std::filesystem::exists(ReportsRootOf(folder) / "1" / "settings.txt") ? 1 : 0);
}

// The statement of a death test that starts the reports with `CrashReports = send` and no URL: the number of warnings
// it logged, or 99 if none of them names the missing URL.
void ExitWithTheWarningsOfSendWithoutAUrl(const std::filesystem::path& folder)
{
    constexpr int NoWarningNamesTheUrlExit = 99;
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    Client::App::Startup startup = StartupIn(folder);
    startup.config.crashReports = CrashReportMode::Send;
    const std::unique_ptr<CrashpadReporter> reporter = StartCrashReports(startup, Handler().parent_path(), log);
    const bool namesTheUrl =
        std::ranges::any_of(sink.lines, [](const std::string& line)
                            { return line.find("CrashUploadUrl is not set") != std::string::npos; });
    const auto warnings = std::ranges::count(sink.levels, Client::Core::LogLevel::Warning);
    std::_Exit(namesTheUrl ? static_cast<int>(warnings) : NoWarningNamesTheUrlExit);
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

std::string Lowercase(std::string text)
{
    std::ranges::transform(text, text.begin(), [](char letter)
                           { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
    return text;
}

// Whether `request` has its whole body: by its Content-Length, or chunked and ended by the last chunk. A request with
// neither is whole only when the client closes (the caller checks that).
bool IsWhole(const std::string& request)
{
    constexpr std::string_view HeaderEnd = "\r\n\r\n";
    constexpr std::string_view LengthName = "content-length:";
    constexpr std::string_view ChunkedHeader = "transfer-encoding: chunked";
    constexpr std::string_view LastChunk = "0\r\n\r\n";
    const std::size_t end = request.find(HeaderEnd);
    if (end == std::string::npos)
    {
        return false;
    }
    const std::string headers = Lowercase(request.substr(0, end));
    const std::size_t bodyStart = end + HeaderEnd.size();
    if (const std::size_t length = headers.find(LengthName); length != std::string::npos)
    {
        return request.size() >= bodyStart + std::stoull(headers.substr(length + LengthName.size()));
    }
    if (headers.find(ChunkedHeader) != std::string::npos)
    {
        return request.size() >= bodyStart + LastChunk.size() && request.ends_with(LastChunk);
    }
    return false;
}

// Whether a client connects to `server` before `deadline`; it looks at least once.
bool AConnectionArrives(LoopbackServer& server, std::chrono::steady_clock::time_point deadline)
{
    while (!server.Accept())
    {
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return false;
        }
        std::this_thread::sleep_for(PollInterval);
    }
    return true;
}

// What the handler uploads to `server` within UploadWait; nothing if it does not. A body framed by Content-Length or
// chunked ends it, or the client closing; the handler gets a 200 when the body is whole, so it finishes.
std::optional<std::string> TheUpload(LoopbackServer& server)
{
    constexpr std::string_view Continue = "HTTP/1.1 100 Continue\r\n\r\n";
    constexpr std::string_view Done = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nmuret";
    const auto deadline = std::chrono::steady_clock::now() + UploadWait;
    if (!AConnectionArrives(server, deadline))
    {
        return std::nullopt;
    }
    bool continued = false;
    std::string request;
    while (std::chrono::steady_clock::now() < deadline)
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
        if (server.ClientClosed())
        {
            return request.empty() ? std::nullopt : std::optional<std::string>(request);
        }
        std::this_thread::sleep_for(PollInterval);
    }
    return std::nullopt;
}

// Whether any connection reaches `server` within NoUploadWait.
bool AnythingConnects(LoopbackServer& server)
{
    return AConnectionArrives(server, std::chrono::steady_clock::now() + NoUploadWait);
}

bool WaitForAMinidump(const std::filesystem::path& folder)
{
    return Client::Tests::RetryUntil([&folder] { return !MinidumpsIn(folder).empty(); });
}

TEST(CrashReportsTest, AGameCrashIsSentWithoutThePassword)
{
    CrashScenario scenario{"crash-sent"};

    EXPECT_EXIT(CrashAfterTheLogin(SendingTo(scenario), true), Crashed, "");

    const std::optional<std::string> upload = TheUpload(scenario.Server());
    ASSERT_TRUE(upload.has_value()) << "no upload within " << UploadWait.count() << " s";
    EXPECT_FALSE(HoldsThePassword(*upload));
    EXPECT_FALSE(AFileHoldsThePassword(scenario.Folder()));
}

TEST(CrashReportsTest, ALoginCrashStaysLocal)
{
    CrashScenario scenario{"crash-login"};

    EXPECT_EXIT(CrashAfterTheLogin(SendingTo(scenario), false), Crashed, "");

    ASSERT_TRUE(WaitForAMinidump(scenario.Folder()));
    EXPECT_FALSE(AnythingConnects(scenario.Server()));
    EXPECT_EQ(MinidumpsIn(scenario.Folder()).size(), 1u);
}

TEST(CrashReportsTest, AnAutoLoginRunNeverSends)
{
    CrashScenario scenario{"crash-auto-login"};
    CrashReportSettings settings = SendingTo(scenario);
    settings.autoLogin = true;

    EXPECT_EXIT(CrashAfterTheLogin(settings, true), Crashed, "");

    ASSERT_TRUE(WaitForAMinidump(scenario.Folder()));
    EXPECT_FALSE(AnythingConnects(scenario.Server()));
}

TEST(CrashReportsTest, ACrashLeftByAnEarlierRunIsNeverSent)
{
    CrashScenario scenario{"crash-earlier-run"};

    EXPECT_EXIT(CrashAfterTheLogin(SettingsIn(scenario.Folder(), CrashReportMode::Local), true), Crashed, "");
    ASSERT_TRUE(WaitForAMinidump(scenario.Folder()));

    EXPECT_EXIT(AllowSendingForAWhile(SendingTo(scenario)), testing::ExitedWithCode(0), "");
    EXPECT_FALSE(AnythingConnects(scenario.Server()));
}

TEST(CrashReportsTest, OffStartsNothing)
{
    const TemporaryFolder folder{"crash-off"};
    CrashReportSettings settings = SettingsIn(folder.Path(), CrashReportMode::Off);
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

// The executable folder holds no handler, so no Crashpad handler goes live in the test's own process (a later death
// test that forks it would crash into it): the folder is made before the handler is looked for.
TEST(CrashReportsTest, TheFolderIsBesideTheLog)
{
    const TemporaryFolder folder{"crash-beside-log"};
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    const Client::App::Startup startup = StartupIn(folder.Path());

    const std::unique_ptr<CrashpadReporter> reporter = StartCrashReports(startup, startup.folder, log);

    EXPECT_TRUE(std::filesystem::is_directory(ReportsRootOf(folder.Path()) / "0"));
    EXPECT_FALSE(std::filesystem::exists(startup.folder / "Crashes"));
}

TEST(CrashReportsTest, ASecondClientTakesTheNextSlot)
{
    const TemporaryFolder folder{"crash-slots"};

    const std::optional<ReportsSlot> first = ReportsSlot::Take(folder.Path());
    const std::optional<ReportsSlot> second = ReportsSlot::Take(folder.Path());

    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->Folder(), folder.Path() / "0");
    EXPECT_EQ(second->Folder(), folder.Path() / "1");
}

TEST(CrashReportsTest, AFreedSlotIsTakenAgain)
{
    const TemporaryFolder folder{"crash-slot-freed"};
    std::optional<ReportsSlot> first = ReportsSlot::Take(folder.Path());
    ASSERT_TRUE(first.has_value());

    first.reset();

    const std::optional<ReportsSlot> again = ReportsSlot::Take(folder.Path());
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(again->Folder(), folder.Path() / "0");
}

TEST(CrashReportsTest, AClientStartedWhileSlotZeroIsHeldUsesSlotOne)
{
    CrashScenario scenario{"crash-second-client"};
    std::optional<ReportsSlot> held;
    if (scenario.IsParent())
    {
        held = ReportsSlot::Take(ReportsRootOf(scenario.Folder()));
        ASSERT_TRUE(held.has_value());
    }

    EXPECT_EXIT(ExitWithTheSlotItTook(scenario.Folder()), testing::ExitedWithCode(1), "");
}

TEST(CrashReportsTest, WithEverySlotHeldTheClientRunsWithoutReports)
{
    const TemporaryFolder folder{"crash-no-slot"};
    std::vector<ReportsSlot> held;
    for (std::size_t number = 0; number < MaxReportSlots; ++number)
    {
        std::optional<ReportsSlot> slot = ReportsSlot::Take(ReportsRootOf(folder.Path()));
        ASSERT_TRUE(slot.has_value());
        held.push_back(*std::move(slot));
    }
    RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Info);
    const Client::App::Startup startup = StartupIn(folder.Path());

    const std::unique_ptr<CrashpadReporter> reporter = StartCrashReports(startup, Handler().parent_path(), log);

    EXPECT_EQ(reporter, nullptr);
    EXPECT_EQ(std::ranges::count(sink.levels, Client::Core::LogLevel::Warning), 1);
    EXPECT_FALSE(std::filesystem::exists(ReportsRootOf(folder.Path()) / std::to_string(MaxReportSlots)));
}

TEST(CrashReportsTest, SendWithoutAUrlWarnsOnce)
{
    CrashScenario scenario{"crash-send-no-url"};

    EXPECT_EXIT(ExitWithTheWarningsOfSendWithoutAUrl(scenario.Folder()), testing::ExitedWithCode(1), "");
}

TEST(CrashReportsTest, TheNextStartNamesTheCrash)
{
    CrashScenario scenario{"crash-next-start"};
    const CrashReportSettings settings = SettingsIn(scenario.Folder(), CrashReportMode::Local);

    EXPECT_EXIT(CrashAfterTheLogin(settings, false), Crashed, "");
    ASSERT_TRUE(WaitForAMinidump(scenario.Folder()));

    EXPECT_EXIT(ExitWithTheCrashesNamed(settings), testing::ExitedWithCode(1), "");
    EXPECT_EXIT(ExitWithTheCrashesNamed(settings), testing::ExitedWithCode(0), "");
}
} // namespace
