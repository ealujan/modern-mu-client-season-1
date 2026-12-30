#pragma once

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "GameApi.h"
#include "Protocol/Session/Login.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

// The account and password the session logs in to the GameServer with (CL4.4; CL4 plan, question 7). The player types
// them in the account window; with --auto-login (App/AutoLogin.h) they come from two environment variables, only for
// manual tests and network debugging: never from the config (a file with a password) or the command line (history,
// `ps`). No operator<<: they are never printed, not even to the log; the tests' PrintTo (tests/support/AppPrinters.h)
// writes each field's length, since without it GoogleTest dumps the struct's bytes, and with SSO the password is there.
namespace Client::FrontEnd
{
struct Credentials
{
    std::string account;
    std::string password;
};

// The two variables of question 7.
inline constexpr std::string_view AccountVariable = "MU_CLIENT_ACCOUNT";
inline constexpr std::string_view PasswordVariable = "MU_CLIENT_PASSWORD";

// The longest each may be, in the bytes the login window sends: the login's field. Longer, WriteLoginRequest would
// answer FieldTooLong.
inline constexpr std::size_t MaxCredentialBytes = Protocol::Session::CredentialSize;

// Reads a variable: std::nullopt if unset. main.cpp's is SystemEnvironment; the tests' is a map.
using EnvironmentLookup = std::function<std::optional<std::string>(std::string_view name)>;

// The process's environment variable `name`, or std::nullopt if unset (Core::ReadEnvironmentVariable).
[[nodiscard]] GAME_API std::optional<std::string> SystemEnvironment(std::string_view name);

// The account and password from AccountVariable and PasswordVariable, UTF-8 in the environment, as the bytes the login
// window sends: in `server`. The error names each variable that is missing, empty, not UTF-8 or over
// MaxCredentialBytes, and never carries its value.
[[nodiscard]] GAME_API Core::Expected<Credentials, std::string> ReadCredentials(const EnvironmentLookup& lookup,
                                                                                Core::TextEncoding server);
} // namespace Client::FrontEnd
