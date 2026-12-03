#pragma once

#include "Tables/ItemSetTables.h"
#include "Data/Tables/TableChecksum.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <utility>
#include <vector>

// Synthetic ItemSetType.bmd and ItemSetOption.bmd, as the original writes them: the records encrypted with XOR3 and
// their checksum after them. Records at 0 are "no set". They do not derive from the port.
namespace Client::Tests
{
inline std::vector<std::byte> ItemSetFileBytes(std::vector<std::byte> plain, std::size_t recordSize,
                                               std::uint32_t checksumKey)
{
    std::vector<std::byte> records = EncryptRecords(std::move(plain), recordSize);
    const std::uint32_t checksum =
        Data::Tables::TableChecksum(std::span(records), checksumKey, Data::Tables::ChecksumParity::XorOddDwords);
    return WithStoredChecksum(std::move(records), checksum);
}

inline std::vector<std::byte> ItemSetTypeFileBytes(std::vector<std::byte> plain)
{
    return ItemSetFileBytes(std::move(plain), Tables::ItemSetTypeRecordSize, Tables::ItemSetTypeChecksumKey);
}

inline std::vector<std::byte> ItemSetOptionFileBytes(std::vector<std::byte> plain)
{
    return ItemSetFileBytes(std::move(plain), Tables::ItemSetOptionRecordSize, Tables::ItemSetOptionChecksumKey);
}

// Both files without any set in `root` / `local`, where LoadGameData looks for them. `local` is the Local folder with
// the capitals it already has in `root`: on Linux, "local" and "Local" would be two.
inline void WriteEmptyItemSetFiles(const std::filesystem::path& root, const std::filesystem::path& local = "Local")
{
    WriteSceneFile(root, local / "ItemSetType.bmd",
                   ItemSetTypeFileBytes(std::vector<std::byte>(Tables::ItemSetTypeTableSize)));
    WriteSceneFile(root, local / "ItemSetOption.bmd",
                   ItemSetOptionFileBytes(std::vector<std::byte>(Tables::ItemSetOptionTableSize)));
}

// Both tables in memory, with records in clear.
inline Tables::ItemSetTables ItemSetTablesFrom(std::vector<std::byte> types, std::vector<std::byte> options)
{
    const std::vector<std::byte> encryptedTypes = EncryptRecords(std::move(types), Tables::ItemSetTypeRecordSize);
    const std::vector<std::byte> encryptedOptions = EncryptRecords(std::move(options), Tables::ItemSetOptionRecordSize);
    return Tables::ItemSetTables{.types = Tables::ItemSetTypeTable(encryptedTypes),
                                 .options = Tables::ItemSetOptionTable(encryptedOptions)};
}
} // namespace Client::Tests
