#pragma once

#include "Cli/ErrorCode.h"

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <string_view>

// mutools' envelope: {"ok": true, "schema": 1, "command", "data", "warnings"} on stdout, {"ok": false, "schema": 1,
// "error": {"code", "message", "suggestion", "input", "pointer"}} on stderr, one line each.
namespace Client::Cli
{
inline constexpr int EnvelopeSchema = 1;

struct CliError
{
    ErrorCode code = ErrorCode::InternalError;
    std::string message;
    // Empty is null.
    std::string suggestion;
    std::string pointer;
};

[[nodiscard]] nlohmann::json Success(std::string_view command, nlohmann::json data, nlohmann::json warnings);
[[nodiscard]] nlohmann::json Failure(const CliError& error, nlohmann::json input);

// Compact, with a newline; a byte that is not UTF-8 becomes U+FFFD instead of throwing.
[[nodiscard]] std::string Line(const nlohmann::json& value);
} // namespace Client::Cli
