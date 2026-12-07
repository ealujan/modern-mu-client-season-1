#include "Tables/ItemCode.h"
#include "Tables/PlayerModels.h"
#include "Tables/ModelSlot.h"

#include "Data/Models/ModelFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Data::Models::ModelFile;
using Client::Tables::FirstItemModel;
using Client::Tables::HelmsWithMask;
using Client::Tables::ItemModel;
using Client::Tables::ItemModelFiles;
using Client::Tables::MaskHelmOffset;
using Client::Tables::MeshesWithoutShine;
using Client::Tables::ModelMesh;
using Client::Tables::ModelTableSize;
using Client::Tables::PlayerModelFiles;
using Client::Tables::PlayerSkeletonModel;
using Client::Tables::SkillModelFiles;

// FNV-1a 64 over each row in order: the model (two bytes, little endian), the folder and a 0, the name and a 0, the
// number (four bytes, little endian).
std::uint64_t LoadListHash(std::span<const ModelFile> files)
{
    constexpr std::uint64_t FnvOffset = 0xcbf29ce484222325ULL;
    constexpr std::uint64_t FnvPrime = 0x100000001b3ULL;
    std::uint64_t hash = FnvOffset;
    const auto mix = [&hash](std::uint8_t byte)
    {
        hash ^= byte;
        hash *= FnvPrime;
    };
    const auto mixText = [&mix](std::string_view text)
    {
        for (const char letter : text)
            mix(static_cast<std::uint8_t>(letter));
        mix(0);
    };
    for (const ModelFile& file : files)
    {
        mix(static_cast<std::uint8_t>(file.model & 0xffu));
        mix(static_cast<std::uint8_t>(file.model >> 8));
        mixText(file.folder);
        mixText(file.name);
        const auto number = static_cast<std::uint32_t>(file.number);
        for (int shift = 0; shift < 32; shift += 8)
            mix(static_cast<std::uint8_t>(number >> shift));
    }
    return hash;
}

std::vector<ModelFile> Named(std::span<const ModelFile> files, std::string_view name)
{
    std::vector<ModelFile> named;
    std::ranges::copy_if(files, std::back_inserter(named), [name](const ModelFile& file) { return file.name == name; });
    return named;
}

// 0x60e90d
TEST(PlayerModelsTest, ThePlayerIsModel0x20a)
{
    ASSERT_FALSE(PlayerModelFiles().empty());
    const ModelFile& player = PlayerModelFiles().front();
    EXPECT_EQ(player.model, Client::Tables::Word(PlayerSkeletonModel));
    EXPECT_EQ(player.model, 0x20a);
    EXPECT_EQ(player.folder, "Player\\");
    EXPECT_EQ(player.name, "Player");
    EXPECT_EQ(player.number, -1);
}

// The last is Shadow01.bmd at 0x20b (0x60f2f4).
TEST(PlayerModelsTest, ShadowIsTheLastOfTwoHundredAndThirteen)
{
    ASSERT_EQ(PlayerModelFiles().size(), 213u);
    const ModelFile& shadow = PlayerModelFiles().back();
    EXPECT_EQ(shadow.model, 0x20b);
    EXPECT_EQ(shadow.name, "Shadow");
    EXPECT_EQ(shadow.number, 1);
}

// 0x60ff50: 0x212 plus 512 per group plus the index.
TEST(PlayerModelsTest, ItemModelsAreGroupTimes512PlusIndex)
{
    EXPECT_EQ(ItemModel(0, 0), FirstItemModel);
    EXPECT_EQ(ItemModel(0, 0), 0x212);
    EXPECT_EQ(ItemModel(7, 0), 0x1012);
    EXPECT_EQ(ItemModel(13, 5), 0x212 + 13 * 512 + 5);
    // The classes' parts are group 16.
    EXPECT_EQ(ItemModel(16, 0), 0x2212);
}

// Each class's parts, 1 to 5, and the second class's, 1 to 3: the helm 0x2212 + n − 1, the armor 8 after, and so on
// in steps of 8.
TEST(PlayerModelsTest, ClassPartsAreOneToFive)
{
    constexpr std::array<std::string_view, 5> Parts = {"HelmClass", "ArmorClass", "PantClass", "GloveClass",
                                                       "BootClass"};
    for (std::size_t part = 0; part < Parts.size(); ++part)
    {
        const std::vector<ModelFile> first = Named(PlayerModelFiles(), Parts[part]);
        ASSERT_EQ(first.size(), 5u) << Parts[part];
        for (std::size_t k = 0; k < first.size(); ++k)
        {
            EXPECT_EQ(first[k].number, static_cast<int>(k + 1)) << Parts[part];
            EXPECT_EQ(first[k].model, ItemModel(16, static_cast<std::uint16_t>(8 * part + k))) << Parts[part];
        }
        const std::string secondName = std::string(Parts[part]) + "2";
        const std::vector<ModelFile> second = Named(PlayerModelFiles(), secondName);
        ASSERT_EQ(second.size(), 3u) << secondName;
        EXPECT_EQ(second[0].model, ItemModel(16, static_cast<std::uint16_t>(8 * part + 5))) << secondName;
    }
}

// HelmMale N is index N − 1 of group 7, and ArmorMale N that of group 8 (0x60eaea..).
TEST(PlayerModelsTest, HelmMaleOneIsItemZero)
{
    const std::vector<ModelFile> helms = Named(PlayerModelFiles(), "HelmMale");
    const std::vector<ModelFile> armors = Named(PlayerModelFiles(), "ArmorMale");
    ASSERT_FALSE(helms.empty());
    ASSERT_FALSE(armors.empty());
    for (const ModelFile& helm : helms)
    {
        EXPECT_EQ(helm.model, ItemModel(7, static_cast<std::uint16_t>(helm.number - 1))) << helm.number;
    }
    for (const ModelFile& armor : armors)
    {
        EXPECT_EQ(armor.model, ItemModel(8, static_cast<std::uint16_t>(armor.number - 1))) << armor.number;
    }
    EXPECT_EQ(helms.front().number, 1);
}

// The safety net of writing the lists as the original's loops: every row, in order, as the literal rows had them.
TEST(PlayerModelsTest, TheThreeLoadListsKeepEveryRowInOrder)
{
    EXPECT_EQ(PlayerModelFiles().size(), 213u);
    EXPECT_EQ(LoadListHash(PlayerModelFiles()), 0x3794d8bc0d507deaULL);
    EXPECT_EQ(ItemModelFiles().size(), 243u);
    EXPECT_EQ(LoadListHash(ItemModelFiles()), 0xab5f697a4af3ec7cULL);
    EXPECT_EQ(SkillModelFiles().size(), 106u);
    EXPECT_EQ(LoadListHash(SkillModelFiles()), 0x377accd992f48473ULL);
}

// None is loaded twice.
TEST(PlayerModelsTest, EveryRowIsAModelOfTheTable)
{
    for (const std::span<const ModelFile> files : {PlayerModelFiles(), ItemModelFiles()})
    {
        std::set<std::uint16_t> models;
        for (const ModelFile& file : files)
        {
            EXPECT_LT(file.model, ModelTableSize) << file.name << " " << file.number;
            EXPECT_TRUE(file.folder == "Player\\" || file.folder == "Item\\") << file.name;
            EXPECT_TRUE(models.insert(file.model).second) << "el " << file.model << " se repite";
        }
    }
}

// 0x615700: this table's load calls, including the arrows of 0x616095..0x616496.
TEST(PlayerModelsTest, TheSkillLoaderKeepsItsNativeOrderAndTheWorldGates)
{
    const std::span<const ModelFile> files = SkillModelFiles();

    ASSERT_EQ(files.size(), 106u);
    std::vector<std::uint16_t> models;
    std::vector<std::string_view> names;
    std::vector<int> numbers;
    for (const ModelFile& file : files)
    {
        models.push_back(file.model);
        names.push_back(file.name);
        numbers.push_back(file.number);
    }
    EXPECT_EQ(models,
              (std::vector<std::uint16_t>{
                  0xc1,  0xca,  0xc2,  0xc3,  0xc8,  0xc9,  0xcb,  0xcc,  0xcd,  0xce,  0xcf,  0xd0,  0xd1,  0xd2,
                  0xd3,  0xd4,  0xd5,  0xd6,  0xd7,  0xd8,  0xd9,  0xc6,  0x110, 0xbf,  0x14a, 0x14b, 0x14c, 0x14d,
                  0xc0,  0xc5,  0xdb,  0xdc,  0xdd,  0xde,  0xdf,  0xe0,  0xe1,  0x109, 0xf9,  0x10f, 0xe4,  0xe5,
                  0xe6,  0xec,  0xe3,  0xe2,  0xf1,  0xf5,  0xf6,  0xf7,  0x10e, 0x111, 0x112, 0x10c, 0x10d, 0x10a,
                  0x10b, 0x113, 0x114, 0x115, 0x116, 0x117, 0x118, 0x119, 0x11a, 0x11b, 0x11c, 0xfb,  0xfc,  0xfd,
                  0xff,  0x101, 0x102, 0x103, 0x104, 0xfe,  0x100, 0x105, 0x107, 0x108, 0x129, 0x12a, 0x136, 0x137,
                  0x138, 0x139, 0x13a, 0x13b, 0x12b, 0x12c, 0x12d, 0x12e, 0x12f, 0x130, 0x131, 0x132, 0x133, 0x134,
                  0x135, 0x13c, 0x13d, 0x13e, 0x140, 0x145, 0x146, 0x147}));
    EXPECT_EQ(names,
              (std::vector<std::string_view>{"Ice",          "Ice",           "Fire",           "Poison",
                                             "Stone",        "Stone",         "Circle",         "Circle",
                                             "Magic",        "Magic",         "Storm",          "Laser",
                                             "Skeleton",     "Skeleton",      "Skeleton",       "Saw",
                                             "Bone",         "Bone",          "Snow",           "Snow",
                                             "Snow",         "Rider",         "Rider",          "DarkHorse",
                                             "fenril_black", "fenril_red",    "fenril_blue",    "lightning_type01",
                                             "DarkSpirit",   "HellGate",      "Arrow",          "ArrowSteel",
                                             "ArrowThunder", "ArrowLaser",    "ArrowV",         "ArrowSaw",
                                             "ArrowNature",  "Protect",       "Arrow_Spark",    "RidingSpear",
                                             "Protect",      "BigStone",      "BigStone",       "MagicCircle",
                                             "ArrowWing",    "ArrowBomb",     "Ball",           "Blast",
                                             "Inferno",      "ArrowDouble",   "KCross",         "Carow",
                                             "combo",        "Gate",          "Gate",           "StoneCoffin",
                                             "StoneCoffin",  "AirForce",      "m_Waves",        "m_Piercing",
                                             "PierPart",     "DarkLordSkill", "groundStone",    "groundStone2",
                                             "seamanFX",     "Skull",         "LaceArrow",      "EarthQuake",
                                             "EarthQuake",   "EarthQuake",    "EarthQuake",     "EarthQuake",
                                             "EarthQuake",   "flashing",      "tail",           "EarthQuake",
                                             "EarthQuake",   "Piercing",      "WaveForce",      "Blizzard",
                                             "ManyFlag",     "MuSign",        "GroundCrystal",  "skinshell",
                                             "ManaRune",     "Javelin",       "ArrowImpact",    "SwordForce",
                                             "FlyBigStone1", "FlyBigStone2",  "FlySmallStone1", "FlySmallStone2",
                                             "WallStone1",   "WallStone2",    "GatePart1",      "GatePart2",
                                             "GatePart3",    "Aurora",        "TowerGatePlane", "golem_stone",
                                             "bossrock",     "bossrocklight", "ProtectGuild",   "elf_skill",
                                             "WaveForce",    "deathsp_eff"}));
    EXPECT_EQ(numbers,
              (std::vector<int>{1,  2,  1,  1,  1,  2,  1,  2,  1,  2,  1,  1,  1,  2,  3,  1,  1,  2,  1,  2,  3,  1,
                                2,  -1, -1, -1, -1, -1, -1, -1, 1,  1,  1,  1,  1,  1,  1,  2,  -1, 1,  1,  1,  2,  1,
                                1,  1,  1,  1,  1,  1,  -1, -1, -1, 1,  2,  1,  2,  -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                -1, 1,  2,  3,  5,  7,  8,  -1, -1, 4,  6,  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}));
    for (const ModelFile& file : files)
    {
        const bool gate = file.model == 0x10c || file.model == 0x10d || file.model == 0x10a || file.model == 0x10b;
        const std::string_view folder = gate ? "Object12\\" : (file.model == 0x14d ? "Effect\\" : "Skill\\");
        EXPECT_EQ(file.folder, folder) << file.name;
    }
}

// All from 0x212. The first is Sword01, index 0 of group 0.
TEST(PlayerModelsTest, TheItemLoaderStartsWithTheSwords)
{
    ASSERT_EQ(ItemModelFiles().size(), 243u);
    const ModelFile& sword = ItemModelFiles().front();
    EXPECT_EQ(sword.model, ItemModel(0, 0));
    EXPECT_EQ(sword.folder, "Item\\");
    EXPECT_EQ(sword.name, "Sword");
    EXPECT_EQ(sword.number, 1);
    EXPECT_TRUE(
        std::ranges::all_of(ItemModelFiles(), [](const ModelFile& file) { return file.model >= FirstItemModel; }));
}

// Mesh 1 of Spear01, Sword11, Mace07 and MagicBox07 and mesh 2 of Staff07.
TEST(PlayerModelsTest, The0x60ff50MarksFiveMeshesOfItsItems)
{
    std::vector<std::string> marked;
    for (const ModelMesh& mesh : MeshesWithoutShine)
    {
        const auto file = std::ranges::find(ItemModelFiles(), Client::Tables::Word(mesh.model), &ModelFile::model);
        ASSERT_NE(file, ItemModelFiles().end()) << Number(mesh.model);
        marked.push_back(std::string(file->name) + std::to_string(file->number) + ":" + std::to_string(mesh.mesh));
    }

    EXPECT_EQ(marked, (std::vector<std::string>{"Spear1:1", "Sword11:1", "Staff7:2", "Mace7:1", "MagicBox7:1"}));
}

// Loaded by 0x60dbe0: HelmMale01, 06, 07, 09 and 10 with MaskHelmMale01, 06, 07, 09 and 10.
TEST(PlayerModelsTest, EachMaskIsTheMaskHelmOfItsHelm)
{
    for (const std::uint16_t helm : HelmsWithMask)
    {
        const auto helmFile = std::ranges::find(PlayerModelFiles(), helm, &ModelFile::model);
        const auto maskFile =
            std::ranges::find(PlayerModelFiles(), static_cast<std::uint16_t>(helm + MaskHelmOffset), &ModelFile::model);
        ASSERT_NE(helmFile, PlayerModelFiles().end()) << helm;
        ASSERT_NE(maskFile, PlayerModelFiles().end()) << helm;
        EXPECT_EQ(helmFile->name, "HelmMale");
        EXPECT_EQ(maskFile->name, "MaskHelmMale");
        EXPECT_EQ(maskFile->number, helmFile->number);
    }
}
} // namespace
