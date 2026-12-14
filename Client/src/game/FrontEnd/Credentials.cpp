#include "FrontEnd/Credentials.h"

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/Windows1252BestFit.h"

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::FrontEnd
{
namespace
{
// The variable as the bytes the login window sends (Windows-1252 with the XP profile), or what is wrong with it,
// without its value.
Core::Expected<std::string, std::string> EncodeVariable(std::string_view name, const std::optional<std::string>& value)
{
    if (!value)
    {
        return Core::Unexpected(std::format("falta {}", name));
    }
    if (value->empty())
    {
        return Core::Unexpected(std::format("{} está vacía", name));
    }
    auto encoded = Core::EncodeWindows1252Xp(*value);
    if (!encoded)
    {
        return Core::Unexpected(std::format("{} no es UTF-8", name));
    }
    if (encoded->size() > MaxCredentialBytes)
    {
        return Core::Unexpected(std::format("{} pasa de {} bytes", name, MaxCredentialBytes));
    }
    return std::move(*encoded);
}

void AddProblem(std::string& problems, const Core::Expected<std::string, std::string>& variable)
{
    if (!variable.HasValue())
    {
        problems += (problems.empty() ? "" : "; ") + variable.Error();
    }
}
} // namespace

std::optional<std::string> SystemEnvironment(std::string_view name)
{
    // Asks for a name ended by \0.
    return Core::ReadEnvironmentVariable(std::string(name).c_str());
}

// Both are checked before reporting, so the error names every one to fix. The limit counts the encoded bytes.
Core::Expected<Credentials, std::string> ReadCredentials(const EnvironmentLookup& lookup)
{
    const auto account = EncodeVariable(AccountVariable, lookup(AccountVariable));
    const auto password = EncodeVariable(PasswordVariable, lookup(PasswordVariable));
    std::string problems;
    AddProblem(problems, account);
    AddProblem(problems, password);
    if (!problems.empty())
    {
        return Core::Unexpected(std::format("{}: con --auto-login, la cuenta y la clave del login salen del entorno "
                                            "(Client/README.md dice cómo cargarlas)",
                                            problems));
    }
    return Credentials{account.Value(), password.Value()};
}
} // namespace Client::FrontEnd
