#pragma once

#include "Tables/SkillTable.h"
#include "Data/Tables/TableChecksum.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"

#include <cstddef>
#include <filesystem>
#include <span>
#include <utility>
#include <vector>

// Synthetic Skill.bmd, with the XOR3 per record and an even-parity checksum (05 § Tablas .bmd).
namespace Client::Tests
{
inline std::vector<std::byte> SkillFileBytes(std::vector<std::byte> plain)
{
    auto records = EncryptRecords(std::move(plain), Tables::SkillRecordSize);
    const auto checksum = Data::Tables::TableChecksum(std::span(records), Data::Tables::SkillChecksumKey,
                                                      Data::Tables::ChecksumParity::XorEvenDwords);
    return WithStoredChecksum(std::move(records), checksum);
}

inline void WriteEmptySkillFile(const std::filesystem::path& root, const std::filesystem::path& local = "Local")
{
    WriteSceneFile(root, local / "Skill.bmd", SkillFileBytes(std::vector<std::byte>(Tables::SkillTableSize)));
}
} // namespace Client::Tests
