#pragma once

#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <string_view>

namespace CLI
{
class App;
} // namespace CLI

// muworld's self-description, built from its CLI11 app.
namespace Client::Cli
{
inline constexpr std::string_view Version = "0.1.0";

// The paragraph the muret-world skill opens with.
[[nodiscard]] std::string_view Brief();

// {"name", "version", "brief", "commands", "exit_codes", "error_codes"}.
[[nodiscard]] nlohmann::json Describe(const CLI::App& app);
// One command's entry, {"name", "description", "parameters", "examples"}, or std::nullopt for no such command.
[[nodiscard]] std::optional<nlohmann::json> DescribeCommand(const CLI::App& app, std::string_view command);
} // namespace Client::Cli
