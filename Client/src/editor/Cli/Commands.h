#pragma once

#include "Checks/Finding.h"
#include "Cli/Envelope.h"
#include "Cli/ErrorCode.h"
#include "Core/Expected.h"
#include "Project/ProjectError.h"

#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>

#include <istream>
#include <optional>
#include <string>

// muworld's commands, each with its arguments as UTF-8 text (Task 7 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Cli
{
struct CommandResult
{
    nlohmann::json data;
    nlohmann::json warnings = nlohmann::json::array();
    int exit = ExitDone;
};

using CommandOutcome = Core::Expected<CommandResult, CliError>;

inline constexpr int DefaultLimit = 100;
inline constexpr int LargestLimit = 1000;

CommandOutcome CreateProject(const std::string& data, const std::string& server, const std::string& project,
                             bool dryRun);
CommandOutcome Info(const std::string& project);
CommandOutcome Get(const std::string& project, const std::string& pointer, int limit, int offset);
CommandOutcome Check(const std::string& project, bool all, int limit, int offset);
// `patch` is a file, or "-" for `in`.
CommandOutcome Apply(const std::string& project, const std::string& patch, std::istream& in, bool dryRun);
CommandOutcome ExportProject(const std::string& project, const std::string& out, bool dryRun);
CommandOutcome RoundTrip(const std::string& data, const std::optional<std::string>& server);

// The view's pointer of where a finding is: /worlds/1/objects/17, /spawns/2/spawns/40, /gates/18/server,
// /worlds/31/cells/120/45, /files/gate.txt.
[[nodiscard]] std::string PointerOfPlace(const Checks::Place& place);
// {"code", "severity", "pointer", "message", "original"}.
[[nodiscard]] nlohmann::json FindingView(const Checks::Finding& finding, bool original);
[[nodiscard]] CliError ErrorOf(const Project::ProjectError& error);
} // namespace Client::Cli
