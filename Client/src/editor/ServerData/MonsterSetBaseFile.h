#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "ServerData/ScriptRows.h"

#include <cstddef>
#include <span>
#include <vector>

// The GameServer's MonsterSetBase.txt, as LoadSetBase (0x40cfd0) reads it: sections that open with their arrangement
// and close with `end`, one spawn per row. Every byte a write does not change stays as it was.
namespace Client::ServerData
{
// The arrangements whose rows hold the area's other corner and a count.
[[nodiscard]] constexpr bool HasArea(int arrangement) noexcept
{
    constexpr int SpotArrangement = 1;
    constexpr int GroupArrangement = 3;
    return arrangement == SpotArrangement || arrangement == GroupArrangement;
}

// In the file's order: type, map, distance, x, y, [x2, y2,] direction, [count]. x2, y2 and count only with HasArea.
struct MonsterSpawn
{
    int type = 0;
    int map = 0;
    int distance = 0;
    int x = 0;
    int y = 0;
    int x2 = 0;
    int y2 = 0;
    int direction = 0;
    int count = 0;

    friend bool operator==(const MonsterSpawn&, const MonsterSpawn&) = default;
};

struct MonsterSetBaseSection
{
    int arrangement = 0;
    std::vector<MonsterSpawn> spawns;

    friend bool operator==(const MonsterSetBaseSection&, const MonsterSetBaseSection&) = default;
};

class MonsterSetBaseFile
{
public:
    // DataError::InvalidData from TokenizeServerScript, and for a section with no `end`, a row cut by the end of the
    // file, a token other than a number where a number goes, and a row or a section's opening that shares its line
    // with another token. Values are not checked.
    static Core::Expected<MonsterSetBaseFile, Data::DataError> Read(std::span<const std::byte> file);

    [[nodiscard]] const std::vector<MonsterSetBaseSection>& Sections() const;

    // An index out of range is a programming error. x2, y2 and count are dropped where the arrangement has no area.
    void SetSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn);
    void InsertSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn);
    ScriptRow EraseSpawn(std::size_t section, std::size_t index);
    // Puts back a row EraseSpawn gave, with its line.
    void RestoreSpawn(std::size_t section, std::size_t index, ScriptRow row);

    [[nodiscard]] std::vector<std::byte> Write() const;

private:
    explicit MonsterSetBaseFile(std::span<const std::byte> file);

    std::vector<MonsterSetBaseSection> m_sections;
    ScriptRows m_rows;
};
} // namespace Client::ServerData
