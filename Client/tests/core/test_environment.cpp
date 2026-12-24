#include "Core/Environment.h"

#include <gtest/gtest.h>

#ifdef _WIN32
#include <cstdlib>
#endif

// Reads the real environment: PATH is always there and an invented name is not. PATH's value is not printed.
namespace
{
using Client::Core::ReadEnvironmentVariable;

TEST(EnvironmentTest, ReadsTheProcess)
{
    EXPECT_TRUE(ReadEnvironmentVariable("PATH").has_value());
    EXPECT_FALSE(ReadEnvironmentVariable("MU_CLIENT_NO_EXISTE_ESTA_VARIABLE").has_value());
}

#ifdef _WIN32
TEST(EnvironmentTest, ReadsAWideValueAsUtf8)
{
    ASSERT_EQ(_wputenv_s(L"MURET_TEST_VAR", L"\u00D1and\u00FA"), 0);
    EXPECT_EQ(ReadEnvironmentVariable("MURET_TEST_VAR"), std::string("\xC3\x91"
                                                                     "and\xC3\xBA"));
}
#endif
} // namespace
