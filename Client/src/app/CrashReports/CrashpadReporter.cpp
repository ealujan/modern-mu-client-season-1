#include "CrashReports/CrashpadReporter.h"

#include "App/Config.h"
#include "App/Startup.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PathText.h"
#include "CrashReports/ReportsSlot.h"
#include "Diagnostics/CrashReporter.h"
#include "Platform/DisplayMode.h"
#include "Platform/VSyncMode.h"
#include "Ui/BarDragons.h"

#include "base/files/file_path.h"
#include "client/crash_report_database.h"
#include "client/crashpad_client.h"
#include "client/crashpad_info.h"
#include "client/settings.h"
#include "util/misc/metrics.h"
#include "util/misc/tri_state.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::CrashReports
{
namespace
{
constexpr std::string_view ReportsFolderName = "Crashes";
constexpr std::string_view SettingsFileName = "settings.txt";
constexpr std::string_view LastStartFileName = "last-start";
constexpr std::string_view Product = "MuRet";
// The handler sends one report an hour unless told not to; a second crash would otherwise wait.
constexpr std::string_view NoRateLimit = "--no-rate-limit";
constexpr std::size_t CommitLength = 12;

base::FilePath ToCrashpad(const std::filesystem::path& path)
{
    return base::FilePath(path.native());
}

std::filesystem::path FromCrashpad(const base::FilePath& path)
{
    return std::filesystem::path(path.value());
}

// Whether a crash may ever go to the URL: only in Send mode, with a URL and when the password is not in the
// environment.
bool MayUpload(const Diagnostics::CrashReportSettings& settings)
{
    return settings.mode == Diagnostics::CrashReportMode::Send && !settings.uploadUrl.empty() && !settings.autoLogin;
}

std::map<std::string, std::string> AnnotationsOf(const Diagnostics::CrashReportSettings& settings)
{
    std::map<std::string, std::string> annotations{
        {"format", "minidump"}, {"product", std::string(Product)}, {"version", settings.version}};
    if (const std::optional<std::string> database = Diagnostics::BugSplatDatabaseOf(settings.uploadUrl))
    {
        annotations.emplace("database", *database);
    }
    return annotations;
}

// The seconds since the epoch of the previous start, or 0 if there was none or the file is unreadable.
std::time_t ReadLastStart(const std::filesystem::path& file)
{
    std::ifstream input(file);
    long long seconds = 0;
    if (!(input >> seconds) || seconds < 0)
    {
        return 0;
    }
    return static_cast<std::time_t>(seconds);
}

void WriteLastStart(const std::filesystem::path& file, std::time_t seconds)
{
    std::ofstream output(file, std::ios::trunc);
    output << static_cast<long long>(seconds) << '\n';
}

// Every report the database holds, uploaded or not.
std::vector<crashpad::CrashReportDatabase::Report> ReportsOf(crashpad::CrashReportDatabase& database)
{
    std::vector<crashpad::CrashReportDatabase::Report> pending;
    std::vector<crashpad::CrashReportDatabase::Report> completed;
    if (database.GetPendingReports(&pending) != crashpad::CrashReportDatabase::kNoError)
    {
        pending.clear();
    }
    if (database.GetCompletedReports(&completed) != crashpad::CrashReportDatabase::kNoError)
    {
        completed.clear();
    }
    pending.insert(pending.end(), completed.begin(), completed.end());
    return pending;
}

// Gives up on every report still waiting to be sent: a report left by an earlier run (a local one, a login scene's, an
// --auto-login run's) must never go out with the permission of this one. Only a crash after this call can be uploaded.
void SkipThePendingReports(crashpad::CrashReportDatabase& database)
{
    std::vector<crashpad::CrashReportDatabase::Report> pending;
    if (database.GetPendingReports(&pending) != crashpad::CrashReportDatabase::kNoError)
    {
        return;
    }
    for (const crashpad::CrashReportDatabase::Report& report : pending)
    {
        static_cast<void>(
            database.SkipReportUpload(report.uuid, crashpad::Metrics::CrashSkippedReason::kUploadsDisabled));
    }
}

// The minidumps made since the previous start, oldest first; then `last-start` is now. A crash in the second the
// previous run started in still counts, and the file moves past the newest one named, so a second start names none.
std::vector<std::filesystem::path> NameTheCrashes(crashpad::CrashReportDatabase& database,
                                                  const std::filesystem::path& folder)
{
    const std::filesystem::path file = folder / LastStartFileName;
    const std::time_t previous = ReadLastStart(file);
    std::vector<crashpad::CrashReportDatabase::Report> reports = ReportsOf(database);
    std::erase_if(reports, [previous](const crashpad::CrashReportDatabase::Report& report)
                  { return report.creation_time < previous; });
    std::ranges::sort(reports, {}, &crashpad::CrashReportDatabase::Report::creation_time);
    std::time_t next = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::vector<std::filesystem::path> crashes;
    for (const crashpad::CrashReportDatabase::Report& report : reports)
    {
        crashes.push_back(FromCrashpad(report.file_path));
        next = std::max(next, report.creation_time + 1);
    }
    WriteLastStart(file, next);
    return crashes;
}
} // namespace

struct CrashpadReporter::Crashpad
{
    crashpad::CrashpadClient client;
    std::unique_ptr<crashpad::CrashReportDatabase> database;
};

CrashpadReporter::CrashpadReporter(std::unique_ptr<Crashpad> crashpad, bool mayUpload,
                                   std::vector<std::filesystem::path> crashesSinceLastStart)
    : m_crashpad(std::move(crashpad)), m_mayUpload(mayUpload), m_crashesSinceLastStart(std::move(crashesSinceLastStart))
{
}

CrashpadReporter::~CrashpadReporter() = default;

Core::Expected<std::unique_ptr<CrashpadReporter>, std::string>
CrashpadReporter::Start(const Diagnostics::CrashReportSettings& settings, const std::filesystem::path& handler)
{
    if (settings.mode == Diagnostics::CrashReportMode::Off)
    {
        return Core::Unexpected(std::string("crash reports are off"));
    }
    std::error_code error;
    if (!std::filesystem::is_regular_file(handler, error))
    {
        return Core::Unexpected(std::format("the crash handler {} is missing", Core::PathText(handler)));
    }
    auto crashpad = std::make_unique<Crashpad>();
    crashpad->database = crashpad::CrashReportDatabase::Initialize(ToCrashpad(settings.folder));
    if (!crashpad->database)
    {
        return Core::Unexpected(std::format("cannot open the crash reports in {}", Core::PathText(settings.folder)));
    }
    // Nothing leaves before the first AllowSending(true): a crash while the client starts stays local.
    static_cast<void>(crashpad->database->GetSettings()->SetUploadsEnabled(false));
    // Crashpad does not follow pointers into the heap, but it still captures the stacks and the memory around register
    // values (ADR 0033 section 4 and Risks).
    crashpad::CrashpadInfo::GetCrashpadInfo()->set_gather_indirectly_referenced_memory(crashpad::TriState::kDisabled,
                                                                                       0);
    // The handler's first scan must find nothing from an earlier run, whatever AllowSending says later.
    SkipThePendingReports(*crashpad->database);
    std::vector<base::FilePath> attachments;
    std::ranges::transform(settings.attachments, std::back_inserter(attachments), ToCrashpad);
    const bool mayUpload = MayUpload(settings);
    // The URL goes to the handler only when a report may leave: with none, it has nowhere to send one.
    const std::string url = mayUpload ? settings.uploadUrl : std::string();
    if (!crashpad->client.StartHandler(ToCrashpad(handler), ToCrashpad(settings.folder), base::FilePath(), url,
                                       AnnotationsOf(settings), {std::string(NoRateLimit)}, false, false, attachments))
    {
        return Core::Unexpected(std::format("cannot start the crash handler {}", Core::PathText(handler)));
    }
    std::vector<std::filesystem::path> crashes = NameTheCrashes(*crashpad->database, settings.folder);
    return std::unique_ptr<CrashpadReporter>(new CrashpadReporter(std::move(crashpad), mayUpload, std::move(crashes)));
}

void CrashpadReporter::HoldSlot(ReportsSlot slot)
{
    m_slot = std::move(slot);
}

void CrashpadReporter::AllowSending(bool allowed)
{
    static_cast<void>(m_crashpad->database->GetSettings()->SetUploadsEnabled(allowed && m_mayUpload));
}

std::vector<std::filesystem::path> CrashpadReporter::CrashesSinceLastStart() const
{
    return m_crashesSinceLastStart;
}

namespace
{
std::string_view VSyncName(const std::optional<Platform::VSyncMode>& vsync)
{
    switch (vsync.value_or(Platform::VSyncMode::On))
    {
    case Platform::VSyncMode::On:
        return "on";
    case Platform::VSyncMode::Adaptive:
        return "adaptive";
    case Platform::VSyncMode::Off:
        return "off";
    }
    return "on";
}

std::string_view BarDragonsName(Ui::BarDragons dragons)
{
    switch (dragons)
    {
    case Ui::BarDragons::Auto:
        return "auto";
    case Ui::BarDragons::Shown:
        return "shown";
    case Ui::BarDragons::Hidden:
        return "hidden";
    }
    return "auto";
}

std::string_view CrashReportsName(Diagnostics::CrashReportMode mode)
{
    switch (mode)
    {
    case Diagnostics::CrashReportMode::Off:
        return "off";
    case Diagnostics::CrashReportMode::Local:
        return "local";
    case Diagnostics::CrashReportMode::Send:
        return "send";
    }
    return "local";
}

// What goes with a report from the config: the [Video] and [Diagnostics] values (the upload URL among them) and
// nothing else; no font path.
std::string SettingsText(const App::ClientConfig& config)
{
    return std::format("[Video]\nWidth = {}\nHeight = {}\nDisplayMode = {}\nVSync = {}\nBarDragons = {}\nMaxFps = {}\n"
                       "[Diagnostics]\nCrashReports = {}\nCrashUploadUrl = {}\n",
                       config.width, config.height, Platform::DisplayModeName(config.displayMode),
                       VSyncName(config.vsync), BarDragonsName(config.barDragons), config.maxFps,
                       CrashReportsName(config.crashReports), config.crashUploadUrl);
}

bool WriteText(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream output(file, std::ios::trunc | std::ios::binary);
    output << text;
    return static_cast<bool>(output);
}

std::string VersionOf()
{
    constexpr std::string_view Commit = MU_BUILD_COMMIT;
    return std::format("{}+{}", std::string_view(MU_VERSION), Commit.substr(0, CommitLength));
}
} // namespace

std::unique_ptr<CrashpadReporter> StartCrashReports(const App::Startup& startup,
                                                    const std::filesystem::path& executableFolder, Core::Log& log)
{
    const App::ClientConfig& config = startup.config;
    if (config.crashReports == Diagnostics::CrashReportMode::Off)
    {
        return nullptr;
    }
    const std::filesystem::path logPath = App::LogPathOf(startup);
    const std::filesystem::path root = logPath.parent_path() / ReportsFolderName;
    std::optional<ReportsSlot> slot = ReportsSlot::Take(root);
    if (!slot)
    {
        log.Warning("none of the {} crash report folders in {} is free (other clients hold them): the client runs "
                    "without crash "
                    "reports",
                    MaxReportSlots, Core::PathText(root));
        return nullptr;
    }
    const std::filesystem::path settingsPath = slot->Folder() / SettingsFileName;
    Diagnostics::CrashReportSettings settings{.mode = config.crashReports,
                                              .uploadUrl = config.crashUploadUrl,
                                              .folder = slot->Folder(),
                                              .version = VersionOf(),
                                              .attachments = {logPath},
                                              .autoLogin = startup.commandLine.autoLogin};
    settings.attachments.push_back(settingsPath);
    if (settings.mode == Diagnostics::CrashReportMode::Send && settings.uploadUrl.empty())
    {
        log.Warning("[Diagnostics] CrashReports is send, but CrashUploadUrl is not set: the reports stay local");
    }
    if (settings.mode == Diagnostics::CrashReportMode::Send && settings.autoLogin)
    {
        log.Info("--auto-login: the reports stay local, because the environment holds the password");
    }
    auto reporter = CrashpadReporter::Start(settings, executableFolder / HandlerFileName);
    if (!reporter.HasValue())
    {
        log.Warning("{}: the client runs without crash reports", reporter.Error());
        return nullptr;
    }
    std::unique_ptr<CrashpadReporter> started = std::move(reporter).Value();
    started->HoldSlot(*std::move(slot));
    // Written only once the reporter runs; the handler reads the attachment when a crash happens, not before.
    if (!WriteText(settingsPath, SettingsText(config)))
    {
        log.Warning("cannot write {}: the reports go without the settings", Core::PathText(settingsPath));
    }
    for (const std::filesystem::path& crash : started->CrashesSinceLastStart())
    {
        log.Warning("the last run crashed: its report is {}", Core::PathText(crash));
    }
    return started;
}
} // namespace Client::CrashReports
