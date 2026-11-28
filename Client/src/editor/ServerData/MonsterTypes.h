#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

// The GameServer's Monster.txt, as LoadAttr (0x40b400) reads it, only each type's index and name: a row is a number
// at the top level and the 27 tokens after it, the third its name.
namespace Client::ServerData
{
struct MonsterType
{
    int index = 0;
    std::string name;
};

// DataError::InvalidData from TokenizeServerScript, and for more than 400 rows (MAX_MONSTER_TYPE: LoadAttr writes the
// 401st past its table), a row cut short, a token other than a number where a number goes, and a third token that is
// not a name or does not fit its 20-byte field.
Core::Expected<std::vector<MonsterType>, Data::DataError> ReadMonsterTypes(std::span<const std::byte> file);
} // namespace Client::ServerData
