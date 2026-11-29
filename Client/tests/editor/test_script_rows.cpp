#include "ServerData/ScriptRows.h"

#include "ServerData/ServerScript.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::ServerData::ScriptRow;
using Client::ServerData::ScriptRows;
using Client::ServerData::ScriptToken;
using Client::ServerData::TokenizeServerScript;

constexpr std::string_view File = "// rows\r\n1 10 100 //first\r\n2 20 200 //second\r\n3 30 300 //third\r\n";
constexpr std::size_t Numbers = 3;

std::span<const std::byte> Bytes(std::string_view file)
{
    return std::as_bytes(std::span(file.data(), file.size()));
}

std::string Text(const std::vector<std::byte>& bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

ScriptRows ReadRows()
{
    const std::vector<ScriptToken> tokens = TokenizeServerScript(Bytes(File)).Value();
    ScriptRows rows(Bytes(File));
    const std::size_t group = rows.AddGroup(std::string_view(File).find('1'));
    for (std::size_t at = 0; at < tokens.size(); at += Numbers)
    {
        rows.AddFileRow(group, std::span(tokens).subspan(at, Numbers));
    }
    return rows;
}

TEST(ScriptRowsTest, RestoresAnErasedRowWithItsComment)
{
    ScriptRows rows = ReadRows();

    ScriptRow row = rows.Erase(0, 1);
    rows.Restore(0, 1, std::move(row));

    EXPECT_EQ(Text(rows.Write()), File);
}

TEST(ScriptRowsTest, RestoresTheFirstAndTheLastRow)
{
    ScriptRows rows = ReadRows();

    ScriptRow last = rows.Erase(0, 2);
    ScriptRow first = rows.Erase(0, 0);
    rows.Restore(0, 0, std::move(first));
    rows.Restore(0, 2, std::move(last));

    EXPECT_EQ(Text(rows.Write()), File);
}

TEST(ScriptRowsTest, ErasingANewRowAndRestoringItWritesTheSameLine)
{
    ScriptRows rows = ReadRows();
    rows.Insert(0, 1, {7, 70, 700});
    const std::string inserted = Text(rows.Write());

    ScriptRow row = rows.Erase(0, 1);
    rows.Restore(0, 1, std::move(row));

    EXPECT_EQ(Text(rows.Write()), inserted);
}

TEST(ScriptRowsTest, RestoresAfterAnotherEdit)
{
    ScriptRows rows = ReadRows();

    ScriptRow row = rows.Erase(0, 1);
    rows.SetValues(0, 0, {5, 10, 100});
    rows.Restore(0, 1, std::move(row));

    EXPECT_EQ(Text(rows.Write()), "// rows\r\n5 10 100 //first\r\n2 20 200 //second\r\n3 30 300 //third\r\n");
}
} // namespace
