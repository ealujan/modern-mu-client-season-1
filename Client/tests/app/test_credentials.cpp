#include "FrontEnd/Credentials.h"

#include "Core/TextCodec.h"

#include "support/AppPrinters.h"

#include <gtest/gtest.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// Client::FrontEnd::ReadCredentials: the account and the password from the two variables of CL4's question 7 (CL4.4, PR
// B), with a map instead of the environment. Only with MuClientNetFixtures.h's synthetic account and password; error
// messages are printed whole since they never carry a value.
namespace
{
using Client::FrontEnd::AccountVariable;
using Client::FrontEnd::EnvironmentLookup;
using Client::FrontEnd::PasswordVariable;
using Client::FrontEnd::ReadCredentials;
using Client::FrontEnd::SystemEnvironment;

using Environment = std::map<std::string, std::string, std::less<>>;

// The login fixtures' synthetic account and password (MuClientNetFixtures.h).
constexpr std::string_view Account = "user0001";
constexpr std::string_view Password = "pass0002";

// A fake environment: the variables of `values`, and no other.
EnvironmentLookup LookupIn(const Environment& values)
{
    return [values](std::string_view name) -> std::optional<std::string>
    {
        const auto found = values.find(name);
        if (found == values.end())
        {
            return std::nullopt;
        }
        return found->second;
    };
}

bool Says(const std::string& text, std::string_view part)
{
    return text.find(part) != std::string::npos;
}

TEST(CredentialsTest, ReadsBoth)
{
    const auto read = ReadCredentials(LookupIn({{std::string(AccountVariable), std::string(Account)},
                                                {std::string(PasswordVariable), std::string(Password)}}),
                                      Client::Core::TextEncoding::Windows1252);

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_TRUE(read.Value().account == Account);
    EXPECT_TRUE(read.Value().password == Password);
}

// Without both, the error names both: so they are fixed at once.
TEST(CredentialsTest, MissingNamesBoth)
{
    const auto read = ReadCredentials(LookupIn({}), Client::Core::TextEncoding::Windows1252);

    ASSERT_FALSE(read.HasValue());
    EXPECT_TRUE(Says(read.Error(), AccountVariable)) << read.Error();
    EXPECT_TRUE(Says(read.Error(), PasswordVariable)) << read.Error();
}

// With only one, the error names the missing one and not the other.
TEST(CredentialsTest, MissingOneNamesOnlyIt)
{
    const auto read = ReadCredentials(LookupIn({{std::string(AccountVariable), std::string(Account)}}),
                                      Client::Core::TextEncoding::Windows1252);

    ASSERT_FALSE(read.HasValue());
    EXPECT_TRUE(Says(read.Error(), PasswordVariable)) << read.Error();
    EXPECT_FALSE(Says(read.Error(), AccountVariable)) << read.Error();
}

// An empty password and an 11-byte account, which WriteLoginRequest could not write: the error names both variables and
// carries no account, whole or its start.
TEST(CredentialsTest, EmptyOrTooLongNamesItWithoutItsValue)
{
    const std::string tooLong = std::string(Account) + "xyz";
    ASSERT_EQ(tooLong.size(), 11u);

    const auto read = ReadCredentials(
        LookupIn({{std::string(AccountVariable), tooLong}, {std::string(PasswordVariable), std::string()}}),
        Client::Core::TextEncoding::Windows1252);

    ASSERT_FALSE(read.HasValue());
    EXPECT_TRUE(Says(read.Error(), AccountVariable)) << read.Error();
    EXPECT_TRUE(Says(read.Error(), PasswordVariable)) << read.Error();
    EXPECT_FALSE(Says(read.Error(), Account)) << read.Error();
}

// Ten bytes fit: it is the login's field.
TEST(CredentialsTest, TenBytesFit)
{
    const std::string tenBytes = std::string(Account) + "12";
    ASSERT_EQ(tenBytes.size(), Client::FrontEnd::MaxCredentialBytes);

    const auto read = ReadCredentials(
        LookupIn({{std::string(AccountVariable), tenBytes}, {std::string(PasswordVariable), std::string(Password)}}),
        Client::Core::TextEncoding::Windows1252);

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_TRUE(read.Value().account == tenBytes);
}

// The login window sends Windows-1252: the n with a tilde (UTF-8 C3 B1) is the one byte F1.
TEST(CredentialsTest, ThePasswordGoesInWindows1252)
{
    const auto read = ReadCredentials(LookupIn({{std::string(AccountVariable), std::string(Account)},
                                                {std::string(PasswordVariable), "contrase\303\261a"}}),
                                      Client::Core::TextEncoding::Windows1252);

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(read.Value().password, "contrase\361a");
}

// With another page in the config, the bytes are that page's: "ж" is E6 in windows-1251.
TEST(CredentialsTest, TheBytesAreTheServersEncodings)
{
    const auto read = ReadCredentials(
        LookupIn({{std::string(AccountVariable), "ж"}, {std::string(PasswordVariable), std::string(Password)}}),
        Client::Core::TextEncoding::Windows1251);

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(read.Value().account, "\xe6");
}

// The limit counts the encoded bytes: ten letters with a tilde n are eleven in UTF-8 and ten in the code page.
TEST(CredentialsTest, TenLettersWithATildeNFit)
{
    const std::string tenLetters = "contrase\303\261a";
    ASSERT_EQ(tenLetters.size(), Client::FrontEnd::MaxCredentialBytes + 1);

    const auto read = ReadCredentials(
        LookupIn({{std::string(AccountVariable), std::string(Account)}, {std::string(PasswordVariable), tenLetters}}),
        Client::Core::TextEncoding::Windows1252);

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(read.Value().password.size(), Client::FrontEnd::MaxCredentialBytes);
}

// A value that is not UTF-8 is refused naming its variable, without the value.
TEST(CredentialsTest, ATextThatIsNotUtf8IsRefusedNamingIt)
{
    const auto read = ReadCredentials(
        LookupIn({{std::string(AccountVariable), std::string(Account)}, {std::string(PasswordVariable), "clave\xFF"}}),
        Client::Core::TextEncoding::Windows1252);

    ASSERT_FALSE(read.HasValue());
    EXPECT_TRUE(Says(read.Error(), "no es UTF-8")) << read.Error();
    EXPECT_TRUE(Says(read.Error(), PasswordVariable)) << read.Error();
    EXPECT_FALSE(Says(read.Error(), AccountVariable)) << read.Error();
}

// The process's one reads the real environment: PATH is always there, and a made-up name is not. PATH's value is not
// printed.
TEST(CredentialsTest, SystemEnvironmentReadsTheProcess)
{
    EXPECT_TRUE(SystemEnvironment("PATH").has_value());
    EXPECT_FALSE(SystemEnvironment("MU_CLIENT_NO_EXISTE_ESTA_VARIABLE").has_value());
}
} // namespace
