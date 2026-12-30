#include "FrontEnd/Credentials.h"

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Network/WireText.h"

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::FrontEnd
{
namespace
{
// The variable as the bytes the login window sends, or what is wrong with it, without its value.
Core::Expected<std::string, std::string> EncodeVariable(std::string_view name, const std::optional<std::string>& value,
                                                        Core::TextEncoding server)
{
    if (!value)
    {
        return Core::Unexpected(std::format("falta {}", name));
    }
    if (value->empty())
    {
        return Core::Unexpected(std::format("{} está vacía", name));
    }
    const auto encoded = Network::ToWire(*value, server, std::string_view::npos);
    if (!encoded.HasValue())
    {
        return Core::Unexpected(std::format("{} no es UTF-8", name));
    }
    if (encoded.Value().Bytes().size() > MaxCredentialBytes)
    {
        return Core::Unexpected(std::format("{} pasa de {} bytes", name, MaxCredentialBytes));
    }
    return encoded.Value().Bytes();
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
Core::Expected<Credentials, std::string> ReadCredentials(const EnvironmentLookup& lookup, Core::TextEncoding server)
{
    const auto account = EncodeVariable(AccountVariable, lookup(AccountVariable), server);
    const auto password = EncodeVariable(PasswordVariable, lookup(PasswordVariable), server);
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
