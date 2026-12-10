#pragma once

#include "App/Startup.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "CrashReports/ReportsSlot.h"
#include "Diagnostics/CrashReporter.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The crash reports of ADR 0033, over Crashpad: a handler process, started beside the client, writes a minidump when
// the client crashes, keeps it in the reports folder and, if the settings allow it, uploads it. This is the only code
// that includes Crashpad; the port in Diagnostics/CrashReporter.h does not.
namespace Client::CrashReports
{
#ifdef _WIN32
inline constexpr std::string_view HandlerFileName = "crashpad_handler.exe";
#else
inline constexpr std::string_view HandlerFileName = "crashpad_handler";
#endif

class CrashpadReporter final : public Diagnostics::ICrashReporter
{
public:
    // Starts `handler` for this process, with the reports in `settings.folder`. An error if the mode is Off, the
    // handler is missing or Crashpad cannot start. The reports an earlier run left waiting are given up first, so
    // only a crash of this run can ever be uploaded. Nothing is uploaded until AllowSending(true), and then only in
    // Send mode, with an upload URL and without autoLogin.
    [[nodiscard]] static Core::Expected<std::unique_ptr<CrashpadReporter>, std::string>
    Start(const Diagnostics::CrashReportSettings& settings, const std::filesystem::path& handler);

    ~CrashpadReporter() override;
    CrashpadReporter(const CrashpadReporter&) = delete;
    CrashpadReporter& operator=(const CrashpadReporter&) = delete;
    CrashpadReporter(CrashpadReporter&&) = delete;
    CrashpadReporter& operator=(CrashpadReporter&&) = delete;

    void AllowSending(bool allowed) override;

    // Keeps `slot` locked for as long as this reporter lives: its folder is the database this reporter runs on.
    void HoldSlot(ReportsSlot slot);

    // The minidumps written since the start before this one: the crashed process cannot name its own report, so the
    // next start does.
    [[nodiscard]] std::vector<std::filesystem::path> CrashesSinceLastStart() const;

private:
    struct Crashpad;

    CrashpadReporter(std::unique_ptr<Crashpad> crashpad, bool mayUpload,
                     std::vector<std::filesystem::path> crashesSinceLastStart);

    // Declared first, so it is released last.
    std::optional<ReportsSlot> m_slot;
    std::unique_ptr<Crashpad> m_crashpad;
    bool m_mayUpload;
    std::vector<std::filesystem::path> m_crashesSinceLastStart;
};

// The reports of a run: the first free slot folder `Crashes/<n>/` beside the log (see ReportsSlot), the handler beside
// the executable, the version and the attachments the ADR names. Null, with one warning, if they cannot start (also
// when every slot is held by another client), and null without one if the config says off. Each crash since the last
// start in that slot goes to `log`.
[[nodiscard]] std::unique_ptr<CrashpadReporter>
StartCrashReports(const App::Startup& startup, const std::filesystem::path& executableFolder, Core::Log& log);
} // namespace Client::CrashReports
