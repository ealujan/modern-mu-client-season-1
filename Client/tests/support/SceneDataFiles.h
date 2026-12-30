#pragma once

#include "Crypto/Xor3.h"
#include "Data/Tables/TableChecksum.h"
#include "FrontEnd/Credentials.h"
#include "I18n/Catalog.h"
#include "Tables/FilterWords.h"
#include "Tables/TextTable.h"
#include "Data/Textures/TextureSet.h"
#include "support/JpegVectors.h"
#include "support/LongTexts.h"
#include "support/RecordedBytes.h"
#include "support/TextureFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A synthetic Data folder for the scene tests (CL5.4), in a temporary folder: the files of a texture set with the name
// the loader opens (TextureFileName), and a Text.bmd with made-up texts, encrypted with XOR3 like the real one. None of
// this comes from the original's Data folder.
namespace Client::Tests
{
// The OZT of the scene tests: 4 × 4, with nothing to look at.
inline constexpr std::int16_t SceneOztSide = 4;

// Writes `bytes` to `root / relative`, with its folders.
inline void WriteSceneFile(const std::filesystem::path& root, const std::filesystem::path& relative,
                           std::span<const std::byte> bytes)
{
    const std::filesystem::path path = root / relative;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    for (const std::byte value : bytes)
    {
        file.put(static_cast<char>(value));
    }
    ASSERT_TRUE(file.good()) << "no se pudo escribir " << relative.generic_string();
}

// The disk path of the file the loader opens for `entry`, with '/' instead of '\'.
inline std::filesystem::path SceneTextureFile(const Data::Textures::TextureSetEntry& entry)
{
    const auto loader = Data::Textures::TextureLoaderOf(entry.path);
    std::string name = Data::Textures::TextureFileName(entry.path, loader.value_or(Data::Textures::TextureLoader::Ozj));
    std::replace(name.begin(), name.end(), '\\', '/');
    return name;
}

// The files of all the entries of `set` except `skipped`'s: an OZJ with the baseline-420 JPEG of vectors/jpeg, or a 4 ×
// 4 OZT.
inline void WriteTextureSet(const std::filesystem::path& root, std::span<const Data::Textures::TextureSetEntry> set,
                            std::optional<std::uint16_t> skipped = std::nullopt)
{
    const std::vector<std::byte> ozj = OzjOf(ReadJpegVector("baseline-420.jpg"));
    const std::vector<std::byte> ozt = PlainOzt(SceneOztSide, SceneOztSide);
    for (const Data::Textures::TextureSetEntry& entry : set)
    {
        if (skipped == entry.slot)
        {
            continue;
        }
        const bool isOzt = Data::Textures::TextureLoaderOf(entry.path) == Data::Textures::TextureLoader::Ozt;
        WriteSceneFile(root, SceneTextureFile(entry), isOzt ? ozt : ozj);
    }
}

// The bytes of a Text.bmd (windows-1252, whether a text here is written as that or as UTF-8) with `texts` at their
// indices and the rest empty, encrypted with XOR3.
inline std::vector<std::byte> TextTableBytes(const std::map<std::size_t, std::string>& texts)
{
    std::vector<std::byte> table(Tables::TextTableSize);
    for (const auto& [index, written] : texts)
    {
        const std::string text = RecordedBytes(written);
        for (std::size_t i = 0; i < text.size() && i + 1 < Tables::TextRecordSize; ++i)
        {
            table[index * Tables::TextRecordSize + i] = static_cast<std::byte>(text[i]);
        }
    }
    Crypto::Xor3(table);
    return table;
}

// A Text.bmd with `texts` at their indices and the rest empty, encrypted with XOR3, in `relative`. With `size`, the
// file is that long (one shorter than the table does not load).
inline void WriteTextTable(const std::filesystem::path& root, const std::map<std::size_t, std::string>& texts,
                           const std::filesystem::path& relative = "Local/Text.bmd",
                           std::size_t size = Tables::TextTableSize)
{
    std::vector<std::byte> table = TextTableBytes(texts);
    table.resize(size);
    WriteSceneFile(root, relative, table);
}

// FilterName.bmd or Filter.bmd with `words` (synthetic): each 20-byte record, the empty ones too, with the XOR3 from
// its start, and `checksumKey`'s sum at the end, in little endian.
inline std::vector<std::byte> FilterFileBytes(const std::vector<std::string>& words, std::uint32_t checksumKey)
{
    EXPECT_LE(words.size(), Tables::FilterTableSize / Tables::FilterRecordSize);
    std::vector<std::byte> file(Tables::FilterTableSize + 4, std::byte{0});
    for (std::size_t first = 0; first < Tables::FilterTableSize; first += Tables::FilterRecordSize)
    {
        const std::span<std::byte> record(file.data() + first, Tables::FilterRecordSize);
        if (const std::size_t index = first / Tables::FilterRecordSize; index < words.size())
        {
            EXPECT_LE(words[index].size(), Tables::FilterRecordSize);
            std::ranges::transform(words[index].substr(0, Tables::FilterRecordSize), record.begin(),
                                   [](char letter) { return static_cast<std::byte>(letter); });
        }
        Crypto::Xor3(record);
    }
    const std::uint32_t sum = Data::Tables::TableChecksum(std::span(file).first(Tables::FilterTableSize), checksumKey,
                                                          Data::Tables::ChecksumParity::XorOddDwords);
    for (std::size_t k = 0; k < 4; ++k)
    {
        file[Tables::FilterTableSize + k] = static_cast<std::byte>((sum >> (8 * k)) & 0xffU);
    }
    return file;
}

inline void WriteFilterFile(const std::filesystem::path& root, const std::vector<std::string>& words,
                            std::uint32_t checksumKey, const std::filesystem::path& relative)
{
    WriteSceneFile(root, relative, FilterFileBytes(words, checksumKey));
}

// The text table of `texts`, in memory, for the UI tests (CL5.5): synthetic texts, never the lab's.
inline Tables::TextTable MakeTextTable(const std::map<std::size_t, std::string>& texts)
{
    auto table = Tables::LoadTextTable(TextTableBytes(texts));
    EXPECT_TRUE(table.HasValue());
    // A probe by hand: with MU_TEST_LONG_TEXTS=200, every text comes back translated and 200 letters longer, and no
    // scene may stop for it (its comparisons of words fail).
    if (const std::optional<std::string> more = FrontEnd::SystemEnvironment("MU_TEST_LONG_TEXTS"))
    {
        const I18n::Catalog longer = LongerCatalogOf(table.Value(), std::stoul(*more));
        table.Value().Translate(&longer);
    }
    return std::move(table).Value();
}
} // namespace Client::Tests
