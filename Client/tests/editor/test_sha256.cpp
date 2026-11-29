#include "Project/Sha256.h"

#include <gtest/gtest.h>

#include <span>
#include <string_view>

namespace
{
using Client::Project::Sha256Hex;

TEST(Sha256Test, HashesTheFipsVectors)
{
    constexpr std::string_view Abc = "abc";

    EXPECT_EQ(Sha256Hex({}), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(Sha256Hex(std::as_bytes(std::span(Abc.data(), Abc.size()))),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
} // namespace
