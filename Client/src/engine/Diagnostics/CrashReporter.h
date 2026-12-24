#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the client asks of a crash reporter, without naming the library behind it (ADR 0033). The adapter in
// app/CrashReports starts the handler process and keeps what a crash leaves in `folder`.
namespace Client::Diagnostics
{
// [Diagnostics] CrashReports. Off starts no handler, Local keeps each report in the folder, and Send also uploads it to
// the URL while sending is allowed.
enum class CrashReportMode : std::uint8_t
{
    Off,
    Local,
    Send,
};

struct CrashReportSettings
{
    CrashReportMode mode = CrashReportMode::Local;
    // [Diagnostics] CrashUploadUrl. Empty: nothing is uploaded, whatever the mode.
    std::string uploadUrl;
    // Where the reports and the reporter's own state are kept.
    std::filesystem::path folder;
    // The text after the product's name: the project's version and the build's commit.
    std::string version;
    // Files that go with each report: the session log and the settings.
    std::vector<std::filesystem::path> attachments;
    // A run whose password came from the environment, which a report may hold: its reports are never sent.
    bool autoLogin = false;
};

class ICrashReporter
{
public:
    virtual ~ICrashReporter() = default;

    // Whether a crash from now on may be uploaded. Not allowed while the login scene may hold the player's password.
    virtual void AllowSending(bool allowed) = 0;

protected:
    ICrashReporter() = default;
    ICrashReporter(const ICrashReporter&) = default;
    ICrashReporter& operator=(const ICrashReporter&) = default;
    ICrashReporter(ICrashReporter&&) = default;
    ICrashReporter& operator=(ICrashReporter&&) = default;
};

// The first label of the host of an `https://<db>.bugsplat.com/...` URL: BugSplat's database. Any other URL gives
// nothing.
[[nodiscard]] ENGINE_API std::optional<std::string> BugSplatDatabaseOf(std::string_view uploadUrl);
} // namespace Client::Diagnostics
