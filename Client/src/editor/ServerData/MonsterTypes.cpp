#include "ServerData/MonsterTypes.h"

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "ServerData/ScriptRows.h"
#include "ServerData/ServerScript.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Client::ServerData
{
namespace
{
constexpr std::size_t RowTokens = 28;
constexpr std::size_t NameToken = 2;
constexpr std::size_t MaxMonsterTypes = 400;
// MONSTER_ATTRIBUTE's m_Name, with its terminating zero.
constexpr std::size_t NameField = 20;

bool IsAType(std::span<const ScriptToken> row)
{
    const ScriptToken& name = row[NameToken];
    return AreNumbers(row.first(NameToken)) && AreNumbers(row.subspan(NameToken + 1)) &&
           name.kind == ScriptTokenKind::Name && name.text.size() < NameField;
}
} // namespace

Core::Expected<std::vector<MonsterType>, Data::DataError> ReadMonsterTypes(std::span<const std::byte> file)
{
    const auto tokenized = TokenizeServerScript(file);
    if (!tokenized.HasValue())
    {
        return Core::Unexpected(tokenized.Error());
    }
    const std::span<const ScriptToken> tokens(tokenized.Value());
    std::vector<MonsterType> types;
    std::size_t at = 0;
    while (at < tokens.size())
    {
        if (tokens[at].kind != ScriptTokenKind::Number)
        {
            ++at;
            continue;
        }
        if (at + RowTokens > tokens.size() || !IsAType(tokens.subspan(at, RowTokens)) ||
            types.size() == MaxMonsterTypes)
        {
            return Core::Unexpected(Data::DataError::InvalidData);
        }
        types.push_back({tokens[at].number, tokens[at + NameToken].text});
        at += RowTokens;
    }
    return types;
}
} // namespace Client::ServerData
