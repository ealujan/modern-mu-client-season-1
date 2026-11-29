#include "Cli/Envelope.h"

#include "Cli/ErrorCode.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <string>
#include <string_view>
#include <utility>

namespace Client::Cli
{
namespace
{
nlohmann::json TextOrNull(const std::string& text)
{
    return text.empty() ? nlohmann::json(nullptr) : nlohmann::json(text);
}
} // namespace

nlohmann::json Success(std::string_view command, nlohmann::json data, nlohmann::json warnings)
{
    return {{"ok", true},
            {"schema", EnvelopeSchema},
            {"command", command},
            {"data", std::move(data)},
            {"warnings", std::move(warnings)}};
}

nlohmann::json Failure(const CliError& error, nlohmann::json input)
{
    return {{"ok", false},
            {"schema", EnvelopeSchema},
            {"error",
             {{"code", ErrorCodeName(error.code)},
              {"message", error.message},
              {"suggestion", TextOrNull(error.suggestion)},
              {"input", std::move(input)},
              {"pointer", TextOrNull(error.pointer)}}}};
}

std::string Line(const nlohmann::json& value)
{
    return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}
} // namespace Client::Cli
