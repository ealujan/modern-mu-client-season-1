#include "Tables/PlayerModels.h"

#include "Data/Models/ModelFiles.h"
#include "Tables/ItemCode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Client::Tables
{
namespace
{
// Without the leading "Data\\", which LoadModelFile adds.
constexpr std::string_view PlayerFolder = "Player\\";
constexpr std::string_view ItemFolder = "Item\\";
constexpr std::string_view SkillFolder = "Skill\\";
constexpr std::string_view BloodCastleFolder = "Object12\\";
constexpr std::string_view EffectFolder = "Effect\\";

// A body loop's file for one part, from the model of its first turn.
struct PartName
{
    std::uint16_t firstModel = 0;
    std::string_view name;
};

// Built at compile time from the decompiled loops, as ModelTextureCalls.cpp's CallList: an extra call does not
// compile, and a missing one fails the count's static_assert.
template <std::size_t Size> struct FileList
{
    std::array<Data::Models::ModelFile, Size> files{};
    std::size_t count = 0;

    constexpr void Add(std::uint16_t model, std::string_view folder, std::string_view name, int number)
    {
        files[count] = Data::Models::ModelFile{model, folder, name, number};
        ++count;
    }

    // One loop of the original: `turns` calls, the model and the number one higher each turn.
    constexpr void AddFamily(std::uint16_t firstModel, std::string_view folder, std::string_view name, int firstNumber,
                             int turns)
    {
        for (int turn = 0; turn < turns; ++turn)
        {
            Add(static_cast<std::uint16_t>(firstModel + turn), folder, name, firstNumber + turn);
        }
    }

    // A loop that loads one file per part in each turn, part by part (the body loops of 0x60dbe0).
    constexpr void AddEach(std::span<const PartName> parts, std::string_view folder, int firstNumber, int turns)
    {
        for (int turn = 0; turn < turns; ++turn)
        {
            for (const PartName& part : parts)
            {
                Add(static_cast<std::uint16_t>(part.firstModel + turn), folder, part.name, firstNumber + turn);
            }
        }
    }
};

[[nodiscard]] constexpr std::uint16_t ModelAt(ItemGroup group, int index)
{
    return static_cast<std::uint16_t>(FirstModelOf(group) + index);
}

// The models past the item codes keep the signed numbering of ItemCode.h.
[[nodiscard]] constexpr std::uint16_t SlotOf(std::int16_t model)
{
    return static_cast<std::uint16_t>(model);
}

// A body set's file names: helm, armor, pants, gloves and boots.
using PartNames = std::array<std::string_view, 5>;
constexpr PartNames Male = {"HelmMale", "ArmorMale", "PantMale", "GloveMale", "BootMale"};
constexpr PartNames MaleWithTestPants = {"HelmMale", "ArmorMale", "t_PantMale", "GloveMale", "BootMale"};
constexpr PartNames MaleTest = {"HelmMaleTest", "ArmorMaleTest", "PantMaleTest", "GloveMaleTest", "BootMaleTest"};
constexpr PartNames Elf = {"HelmElf", "ArmorElf", "PantElf", "GloveElf", "BootElf"};
constexpr PartNames DarkKnight = {"HDK_HelmMale", "HDK_ArmorMale", "HDK_PantMale", "HDK_GloveMale", "HDK_BootMale"};
constexpr PartNames Class = {"HelmClass", "ArmorClass", "PantClass", "GloveClass", "BootClass"};
constexpr PartNames SecondClass = {"HelmClass2", "ArmorClass2", "PantClass2", "GloveClass2", "BootClass2"};

constexpr std::array<ItemGroup, 5> BodyGroups = {ItemGroup::Helms, ItemGroup::Armors, ItemGroup::Pants,
                                                 ItemGroup::Gloves, ItemGroup::Boots};

// The set at `index` of the five body groups.
[[nodiscard]] constexpr std::array<PartName, 5> ItemSet(const PartNames& names, int index)
{
    std::array<PartName, 5> parts{};
    for (std::size_t part = 0; part < parts.size(); ++part)
    {
        parts[part] = PartName{ModelAt(BodyGroups[part], index), names[part]};
    }
    return parts;
}

// The same set without its helm.
[[nodiscard]] constexpr std::array<PartName, 4> BodyOnly(const PartNames& names, int index)
{
    const auto parts = ItemSet(names, index);
    return {parts[1], parts[2], parts[3], parts[4]};
}

// The classes' parts follow the last item's model, eight per part: five classes, then three second classes.
constexpr int ClassModelsPerPart = 8;

[[nodiscard]] constexpr std::array<PartName, 5> ClassSet(const PartNames& names, int index)
{
    std::array<PartName, 5> parts{};
    for (std::size_t part = 0; part < parts.size(); ++part)
    {
        const auto partIndex = static_cast<int>(part);
        parts[part] = PartName{
            static_cast<std::uint16_t>(ModelOf(ItemCodesEnd) + partIndex * ClassModelsPerPart + index), names[part]};
    }
    return parts;
}

[[nodiscard]] constexpr std::uint16_t MaskOf(std::uint16_t helm)
{
    return static_cast<std::uint16_t>(helm + MaskHelmOffset);
}

// 0x60dbe0 in the Data\ mode, from 0x60e8fc.
constexpr FileList<213> MakePlayerFiles()
{
    using enum ItemGroup;
    FileList<213> list;
    list.Add(PlayerSkeletonModel, PlayerFolder, Data::Models::PlayerSkeletonName, -1); // 0x60e90d
    list.AddEach(ClassSet(Class, 0), PlayerFolder, 1, 5);                              // 0x60e980..0x60e9d3
    list.AddEach(ClassSet(SecondClass, 5), PlayerFolder, 1, 3);                        // 0x60ea69..0x60eabc
    list.AddEach(ItemSet(Male, 0), PlayerFolder, 1, 10);                               // 0x60eaea..0x60eb43
    list.AddEach(ItemSet(Elf, 10), PlayerFolder, 1, 5);                                // 0x60eb75..0x60ebce
    list.Add(ModelAt(Armors, 15), PlayerFolder, "ArmorMale", 16);                      // 0x60ebf4
    list.Add(ModelAt(Pants, 15), PlayerFolder, "PantMale", 16);                        // 0x60ec0a
    list.Add(ModelAt(Gloves, 15), PlayerFolder, "GloveMale", 16);                      // 0x60ec20
    list.Add(ModelAt(Boots, 15), PlayerFolder, "BootMale", 16);                        // 0x60ec36
    list.Add(ModelAt(Helms, 16), PlayerFolder, "HelmMale", 17);                        // 0x60ec4f
    list.Add(ModelAt(Armors, 16), PlayerFolder, "ArmorMale", 17);                      // 0x60ec65
    list.Add(ModelAt(Pants, 16), PlayerFolder, "PantMale", 17);                        // 0x60ec7b
    list.Add(ModelAt(Gloves, 16), PlayerFolder, "GloveMale", 17);                      // 0x60ec91
    list.Add(ModelAt(Boots, 16), PlayerFolder, "BootMale", 17);                        // 0x60ecaa
    list.Add(MaskOf(ModelAt(Helms, 0)), PlayerFolder, "MaskHelmMale", 1);              // 0x60ecc0
    list.Add(MaskOf(ModelAt(Helms, 5)), PlayerFolder, "MaskHelmMale", 6);              // 0x60ecd6
    list.Add(MaskOf(ModelAt(Helms, 6)), PlayerFolder, "MaskHelmMale", 7);              // 0x60ecec
    list.Add(MaskOf(ModelAt(Helms, 8)), PlayerFolder, "MaskHelmMale", 9);              // 0x60ed05
    list.Add(MaskOf(ModelAt(Helms, 9)), PlayerFolder, "MaskHelmMale", 10);             // 0x60ed1b
    // 0x60ef49..0x60f072: 18 to 21, with t_PantMale at 19, the test set at 20 and no helm at 21.
    list.AddEach(ItemSet(Male, 17), PlayerFolder, 18, 1);
    list.AddEach(ItemSet(MaleWithTestPants, 18), PlayerFolder, 19, 1);
    list.AddEach(ItemSet(MaleTest, 19), PlayerFolder, 20, 1);
    list.AddEach(BodyOnly(Male, 20), PlayerFolder, 21, 1);
    // 0x60f07d..0x60f105: 22 to 25, no helm at 24.
    list.AddEach(ItemSet(Male, 21), PlayerFolder, 22, 2);
    list.AddEach(BodyOnly(Male, 23), PlayerFolder, 24, 1);
    list.AddEach(ItemSet(Male, 24), PlayerFolder, 25, 1);
    list.AddEach(ItemSet(Male, 25), PlayerFolder, 26, 4);          // 0x60f128..0x60f181
    list.AddEach(BodyOnly(DarkKnight, 29), PlayerFolder, 1, 5);    // 0x60f1b3..0x60f1f2
    list.Add(ModelAt(Helms, 29), PlayerFolder, "HDK_HelmMale", 1); // 0x60f214
    list.Add(ModelAt(Helms, 30), PlayerFolder, "HDK_HelmMale", 2); // 0x60f22a
    list.Add(ModelAt(Helms, 31), PlayerFolder, "HDK_HelmMale", 3); // 0x60f240
    list.Add(ModelAt(Helms, 33), PlayerFolder, "HDK_HelmMale", 5); // 0x60f256
    list.Add(PlayerShadowModel, PlayerFolder, "Shadow", 1);        // 0x60f2f4
    return list;
}

using ItemList = FileList<243>;

// 0x60ff50's weapons, from 0x61091d.
constexpr void AddWeapons(ItemList& list)
{
    using enum ItemGroup;
    list.AddFamily(ModelAt(Swords, 0), ItemFolder, "Sword", 1, 17);   // 0x61091d
    list.Add(ModelAt(Swords, 17), ItemFolder, "Sword", 18);           // 0x610983
    list.Add(ModelAt(Swords, 18), ItemFolder, "Sword", 19);           // 0x610999
    list.Add(ModelAt(Swords, 19), ItemFolder, "Sword", 20);           // 0x6109d7
    list.Add(ModelAt(Swords, 20), ItemFolder, "Sword", 21);           // 0x6109f3
    list.Add(ModelAt(Swords, 21), ItemFolder, "Sword", 22);           // 0x610a09
    list.Add(ModelAt(Swords, 31), ItemFolder, "Sword", 32);           // 0x610a1f
    list.AddFamily(ModelAt(Axes, 0), ItemFolder, "Axe", 1, 9);        // 0x610a3e
    list.AddFamily(ModelAt(Maces, 0), ItemFolder, "Mace", 1, 7);      // 0x610a69
    list.Add(ModelAt(Maces, 7), ItemFolder, "Mace", 8);               // 0x610a8e
    list.AddFamily(ModelAt(Maces, 8), ItemFolder, "Mace", 9, 5);      // 0x610aad
    list.Add(ModelAt(Maces, 13), ItemFolder, "Saint", -1);            // 0x610ad2
    list.AddFamily(ModelAt(Spears, 0), ItemFolder, "Spear", 1, 10);   // 0x610af1
    list.Add(ModelAt(Spears, 10), ItemFolder, "Spear", 11);           // 0x610b16
    list.AddFamily(ModelAt(Shields, 0), ItemFolder, "Shield", 1, 15); // 0x610b35
    list.Add(ModelAt(Shields, 15), ItemFolder, "Shield", 16);         // 0x610b5a
    list.Add(ModelAt(Shields, 16), ItemFolder, "Shield", 17);         // 0x610b70
    list.AddFamily(ModelAt(Staffs, 0), ItemFolder, "Staff", 1, 9);    // 0x610b8f
    list.Add(ModelAt(Staffs, 9), ItemFolder, "Staff", 10);            // 0x610bd9
    list.Add(ModelAt(Staffs, 10), ItemFolder, "Staff", 11);           // 0x610c17
    list.Add(ModelAt(Staffs, 11), ItemFolder, "Staff", 12);           // 0x610c2d
    list.AddFamily(ModelAt(Bows, 0), ItemFolder, "Bow", 1, 7);        // 0x610c52
    list.AddFamily(ModelAt(Bows, 8), ItemFolder, "CrossBow", 1, 7);   // 0x610c7d
    list.Add(ModelAt(Bows, 7), ItemFolder, "Arrows", 1);              // 0x610ca1
    list.Add(ModelAt(Bows, 15), ItemFolder, "Arrows", 2);             // 0x610cb7
    list.Add(ModelAt(Bows, 16), ItemFolder, "CrossBow", 17);          // 0x610ccd
    list.Add(ModelAt(Bows, 17), ItemFolder, "Bow", 18);               // 0x610d10
    list.Add(ModelAt(Bows, 18), ItemFolder, "Bow", 19);               // 0x610d4e
    list.Add(ModelAt(Bows, 19), ItemFolder, "CrossBow", 20);          // 0x610d6a
    list.Add(ModelAt(Bows, 20), ItemFolder, "Bow", 20);               // 0x610d80
}

// 0x60ff50's pets, rings and necklaces, from 0x610d9f.
constexpr void AddHelpers(ItemList& list)
{
    using enum ItemGroup;
    list.AddFamily(ModelAt(Helpers, 0), PlayerFolder, "Helper", 1, 3);            // 0x610d9f
    list.AddFamily(ModelAt(Helpers, 8), ItemFolder, "Ring", 1, 2);                // 0x610dca
    list.Add(ModelAt(Helpers, 10), ItemFolder, "Ring", 1);                        // 0x610dee
    list.AddFamily(ModelAt(Helpers, 12), ItemFolder, "Necklace", 1, 2);           // 0x610e0d
    list.Add(ModelAt(Helpers, 3), PlayerFolder, "Helper", 4);                     // 0x610e57
    list.Add(ModelAt(Helpers, 4), ItemFolder, "DarkHorseHorn", -1);               // 0x610e6d
    list.Add(ModelAt(Helpers, 31), ItemFolder, "DarkHorseSoul", -1);              // 0x610e83
    list.Add(ModelAt(Helpers, 5), ItemFolder, "SpiritBill", -1);                  // 0x610e99
    list.Add(ModelAt(Helpers, 21), ItemFolder, "FireRing", -1);                   // 0x610eb2
    list.Add(ModelAt(Helpers, 22), ItemFolder, "GroundRing", -1);                 // 0x610ec8
    list.Add(ModelAt(Helpers, 23), ItemFolder, "WindRing", -1);                   // 0x610ede
    list.Add(ModelAt(Helpers, 24), ItemFolder, "ManaRing", -1);                   // 0x610ef4
    list.Add(ModelAt(Helpers, 25), ItemFolder, "IceNecklace", -1);                // 0x610f0d
    list.Add(ModelAt(Helpers, 26), ItemFolder, "WindNecklace", -1);               // 0x610f23
    list.Add(ModelAt(Helpers, 27), ItemFolder, "WaterNecklace", -1);              // 0x610f39
    list.Add(ModelAt(Helpers, 28), ItemFolder, "AgNecklace", -1);                 // 0x610f4f
    list.Add(ModelAt(Helpers, 29), ItemFolder, "EventChaosCastle", -1);           // 0x610f68
    list.Add(ModelAt(Helpers, 7), ItemFolder, "Covenant", -1);                    // 0x610f7e
    list.Add(ModelAt(Helpers, 11), ItemFolder, "SummonBook", -1);                 // 0x610f94
    list.Add(SlotOf(ItemModels::LifeStoneItem), ItemFolder, "LifeStoneItem", -1); // 0x610faa
    list.Add(ModelAt(Helpers, 32), ItemFolder, "FR_1", -1);                       // 0x610fc3
    list.Add(ModelAt(Helpers, 33), ItemFolder, "FR_2", -1);                       // 0x610fd9
    list.Add(ModelAt(Helpers, 34), ItemFolder, "FR_3", -1);                       // 0x610fef
    list.Add(ModelAt(Helpers, 35), ItemFolder, "FR_4", -1);                       // 0x611005
    list.Add(ModelAt(Helpers, 36), ItemFolder, "FR_5", -1);                       // 0x61101e
    list.Add(ModelAt(Helpers, 37), ItemFolder, "FR_6", -1);                       // 0x611034
}

// 0x60ff50's potions, jewels and quest items, from 0x611053.
constexpr void AddPotions(ItemList& list)
{
    using enum ItemGroup;
    list.AddFamily(ModelAt(Potions, 0), ItemFolder, "Potion", 1, 7);      // 0x611053
    list.Add(ModelAt(Potions, 8), ItemFolder, "Antidote", 1);             // 0x611077
    list.Add(ModelAt(Potions, 9), ItemFolder, "Beer", 1);                 // 0x61108c
    list.Add(ModelAt(Potions, 10), ItemFolder, "Scroll", 1);              // 0x6110a1
    list.Add(ModelAt(Potions, 11), ItemFolder, "MagicBox", 1);            // 0x6110b6
    list.Add(ModelAt(Potions, 12), ItemFolder, "Event", 1);               // 0x6110ce
    list.AddFamily(ModelAt(Potions, 13), ItemFolder, "Jewel", 1, 2);      // 0x6110ed
    list.Add(ModelAt(Potions, 15), ItemFolder, "Gold", 1);                // 0x611111
    list.Add(ModelAt(Potions, 16), ItemFolder, "Jewel", 3);               // 0x611127
    list.AddFamily(ModelAt(Potions, 17), ItemFolder, "Devil", 0, 3);      // 0x611143
    list.Add(ModelAt(Potions, 20), ItemFolder, "Drink", 0);               // 0x611162
    list.Add(ModelAt(Potions, 21), ItemFolder, "ConChip", 0);             // 0x611178
    list.Add(ModelAt(Potions, 31), ItemFolder, "suho", -1);               // 0x61118e
    list.Add(ModelAt(Potions, 7), ItemFolder, "SpecialPotion", -1);       // 0x6111a4
    list.AddFamily(ModelAt(Potions, 23), ItemFolder, "Quest", 0, 4);      // 0x611239
    list.Add(ModelAt(Potions, 27), ItemFolder, "godesteel", -1);          // 0x611258
    list.AddFamily(ModelAt(Potions, 28), ItemFolder, "HELLASITEM", 0, 2); // 0x611274
}

// 0x60ff50's boxes and event items, most of them past the item codes, from 0x611292.
constexpr void AddEventItems(ItemList& list)
{
    using enum ItemGroup;
    list.Add(ModelAt(Wings, 30), ItemFolder, "Jewel", 1);                // 0x611292
    list.Add(ModelAt(Wings, 31), ItemFolder, "Jewel", 2);                // 0x6112a8
    list.Add(SlotOf(ItemModels::MagicBox02), ItemFolder, "MagicBox", 2); // 0x6112be
    list.Add(SlotOf(ItemModels::MagicBox05), ItemFolder, "MagicBox", 5); // 0x6112d4
    list.Add(SlotOf(ItemModels::Beer02), ItemFolder, "Beer", 2);         // 0x6112ed
    list.Add(SlotOf(ItemModels::MagicBox06), ItemFolder, "MagicBox", 6); // 0x611303
    list.Add(SlotOf(ItemModels::MagicBox07), ItemFolder, "MagicBox", 7); // 0x611319
    list.Add(SlotOf(ItemModels::MagicBox08), ItemFolder, "MagicBox", 8); // 0x61132f
    list.Add(SlotOf(ItemModels::MagicBox04), ItemFolder, "MagicBox", 4); // 0x611348
    list.Add(SlotOf(ItemModels::Event02), ItemFolder, "Event", 2);       // 0x61135e
    list.Add(SlotOf(ItemModels::Event03), ItemFolder, "Event", 3);       // 0x611374
    // 0x611417: 0 to 3, the last one past the item models.
    list.AddFamily(ModelAt(Helpers, 16), ItemFolder, "EventBloodCastle", 0, 3);
    list.Add(SlotOf(ItemModels::EventBloodCastle03), ItemFolder, "EventBloodCastle", 3);
    list.Add(SlotOf(ItemModels::QuestItem3rd00), ItemFolder, "QuestItem3RD", 0);       // 0x61143c
    list.Add(SlotOf(ItemModels::QuestItem3rd01), ItemFolder, "QuestItem3RD", 1);       // 0x611451
    list.Add(SlotOf(ItemModels::RingOfLordEvent00), ItemFolder, "RingOfLordEvent", 0); // 0x611467
    list.Add(SlotOf(ItemModels::MagicRing00), ItemFolder, "MagicRing", 0);             // 0x6114a5
    list.Add(ModelAt(Potions, 22), ItemFolder, "jewel", 22);                           // 0x61151b
    list.AddFamily(ModelAt(Helpers, 14), ItemFolder, "Quest", 4, 2);                   // 0x61153a
    list.Add(SlotOf(ItemModels::DarkLordSleeve), ItemFolder, "DarkLordSleeve", -1);    // 0x61155f
    list.Add(ModelAt(Helpers, 30), ItemFolder, "DarkLordRobe", -1);                    // 0x611575
}

// 0x60ff50's wings, gems, books and the Dark Knight's weapons, from 0x611594.
constexpr void AddWingsAndBooks(ItemList& list)
{
    using enum ItemGroup;
    list.AddFamily(ModelAt(Wings, 0), ItemFolder, "Wing", 1, 3); // 0x611594
    list.AddFamily(ModelAt(Wings, 3), ItemFolder, "Wing", 4, 4); // 0x611655
    // 0x6116b9: 1 to 13 without 9.
    list.AddFamily(ModelAt(Wings, 7), ItemFolder, "Gem", 1, 8);
    list.AddFamily(ModelAt(Wings, 16), ItemFolder, "Gem", 10, 4);
    list.Add(ModelAt(Wings, 15), ItemFolder, "Jewel", 15); // 0x6116db
    list.Add(ModelAt(Wings, 20), ItemFolder, "Gem", 14);   // 0x6116f1
    for (int index = 21; index <= 24; ++index)             // 0x61170e
    {
        list.Add(ModelAt(Wings, index), ItemFolder, "SkillScroll", -1);
    }
    list.Add(ModelAt(Potions, 32), ItemFolder, "giftbox_bp", -1);   // 0x61172d
    list.Add(ModelAt(Potions, 33), ItemFolder, "giftbox_br", -1);   // 0x611743
    list.Add(ModelAt(Potions, 34), ItemFolder, "giftbox_bb", -1);   // 0x611759
    list.AddFamily(ModelAt(Scrolls, 0), ItemFolder, "Book", 1, 19); // 0x611778
    list.Add(ModelAt(Swords, 22), ItemFolder, "HDK_Sword", -1);     // 0x61179d
    list.Add(ModelAt(Swords, 23), ItemFolder, "HDK_Sword2", -1);    // 0x6117b3
    list.Add(ModelAt(Maces, 14), ItemFolder, "HDK_Mace", -1);       // 0x6117c9
    list.Add(ModelAt(Bows, 21), ItemFolder, "HDK_Bow", -1);         // 0x6117df
    list.Add(ModelAt(Staffs, 12), ItemFolder, "HDK_Staff", -1);     // 0x6117f8
}

// 0x60ff50 in the Data\ mode, from 0x610906.
constexpr ItemList MakeItemFiles()
{
    ItemList list;
    AddWeapons(list);
    AddHelpers(list);
    AddPotions(list);
    AddEventItems(list);
    AddWingsAndBooks(list);
    return list;
}

constexpr FileList<213> PlayerFiles = MakePlayerFiles();
constexpr ItemList ItemFiles = MakeItemFiles();
static_assert(PlayerFiles.count == PlayerFiles.files.size(), "the calls of 0x60dbe0");
static_assert(ItemFiles.count == ItemFiles.files.size(), "the calls of 0x60ff50");

// 0x615700: the Data branch's loads in ASM order. ManyFlag is optional.
constexpr std::array<Data::Models::ModelFile, 106> SkillFiles = {{
    {0xc1, SkillFolder, "Ice", 1},                 // 0x615d20
    {0xca, SkillFolder, "Ice", 2},                 // 0x615d36
    {0xc2, SkillFolder, "Fire", 1},                // 0x615d4c
    {0xc3, SkillFolder, "Poison", 1},              // 0x615d62
    {0xc8, SkillFolder, "Stone", 1},               // 0x615d81
    {0xc9, SkillFolder, "Stone", 2},               // 0x615d81
    {0xcb, SkillFolder, "Circle", 1},              // 0x615da6
    {0xcc, SkillFolder, "Circle", 2},              // 0x615dbc
    {0xcd, SkillFolder, "Magic", 1},               // 0x615dd2
    {0xce, SkillFolder, "Magic", 2},               // 0x615de8
    {0xcf, SkillFolder, "Storm", 1},               // 0x615e01
    {0xd0, SkillFolder, "Laser", 1},               // 0x615e17
    {0xd1, SkillFolder, "Skeleton", 1},            // 0x615e36
    {0xd2, SkillFolder, "Skeleton", 2},            // 0x615e36
    {0xd3, SkillFolder, "Skeleton", 3},            // 0x615e36
    {0xd4, SkillFolder, "Saw", 1},                 // 0x615e5b
    {0xd5, SkillFolder, "Bone", 1},                // 0x615e7a
    {0xd6, SkillFolder, "Bone", 2},                // 0x615e7a
    {0xd7, SkillFolder, "Snow", 1},                // 0x615ea5
    {0xd8, SkillFolder, "Snow", 2},                // 0x615ea5
    {0xd9, SkillFolder, "Snow", 3},                // 0x615ea5
    {0xc6, SkillFolder, "Rider", 1},               // 0x615eca
    {0x110, SkillFolder, "Rider", 2},              // 0x615f30
    {0xbf, SkillFolder, "DarkHorse", -1},          // 0x615f46
    {0x14a, SkillFolder, "fenril_black", -1},      // 0x615f5c
    {0x14b, SkillFolder, "fenril_red", -1},        // 0x615f90
    {0x14c, SkillFolder, "fenril_blue", -1},       // 0x615fc1
    {0x14d, EffectFolder, "lightning_type01", -1}, // 0x615ff5
    {0xc0, SkillFolder, "DarkSpirit", -1},         // 0x616026
    {0xc5, SkillFolder, "HellGate", -1},           // 0x61605c
    {0xdb, SkillFolder, "Arrow", 1},               // 0x616095
    {0xdc, SkillFolder, "ArrowSteel", 1},          // 0x6160ab
    {0xdd, SkillFolder, "ArrowThunder", 1},        // 0x6160c1
    {0xde, SkillFolder, "ArrowLaser", 1},          // 0x6160da
    {0xdf, SkillFolder, "ArrowV", 1},              // 0x6160f0
    {0xe0, SkillFolder, "ArrowSaw", 1},            // 0x616106
    {0xe1, SkillFolder, "ArrowNature", 1},         // 0x61611c
    {0x109, SkillFolder, "Protect", 2},            // 0x616150
    {0xf9, SkillFolder, "Arrow_Spark", -1},        // 0x616166
    {0x10f, SkillFolder, "RidingSpear", 1},        // 0x6161b5
    {0xe4, SkillFolder, "Protect", 1},             // 0x6161cb
    {0xe5, SkillFolder, "BigStone", 1},            // 0x6161ea
    {0xe6, SkillFolder, "BigStone", 2},            // 0x6161ea
    {0xec, SkillFolder, "MagicCircle", 1},         // 0x61620f
    {0xe3, SkillFolder, "ArrowWing", 1},           // 0x616225
    {0xe2, SkillFolder, "ArrowBomb", 1},           // 0x61623b
    {0xf1, SkillFolder, "Ball", 1},                // 0x616251
    {0xf5, SkillFolder, "Blast", 1},               // 0x61627d
    {0xf6, SkillFolder, "Inferno", 1},             // 0x616293
    {0xf7, SkillFolder, "ArrowDouble", 1},         // 0x6162a9
    {0x10e, SkillFolder, "KCross", -1},            // 0x6162bf
    {0x111, SkillFolder, "Carow", -1},             // 0x6162d8
    {0x112, SkillFolder, "combo", -1},             // 0x6162ee
    {0x10c, BloodCastleFolder, "Gate", 1},         // 0x616304
    {0x10d, BloodCastleFolder, "Gate", 2},         // 0x61631a
    {0x10a, BloodCastleFolder, "StoneCoffin", 1},  // 0x616333
    {0x10b, BloodCastleFolder, "StoneCoffin", 2},  // 0x616349
    {0x113, SkillFolder, "AirForce", -1},          // 0x6163ac
    {0x114, SkillFolder, "m_Waves", -1},           // 0x6163c2
    {0x115, SkillFolder, "m_Piercing", -1},        // 0x6163d8
    {0x116, SkillFolder, "PierPart", -1},          // 0x6163ee
    {0x117, SkillFolder, "DarkLordSkill", -1},     // 0x616407
    {0x118, SkillFolder, "groundStone", -1},       // 0x61641d
    {0x119, SkillFolder, "groundStone2", -1},      // 0x616442
    {0x11a, SkillFolder, "seamanFX", -1},          // 0x616467
    {0x11b, SkillFolder, "Skull", -1},             // 0x616480
    {0x11c, SkillFolder, "LaceArrow", -1},         // 0x616496
    {0xfb, SkillFolder, "EarthQuake", 1},          // 0x6165c1
    {0xfc, SkillFolder, "EarthQuake", 2},          // 0x6165d7
    {0xfd, SkillFolder, "EarthQuake", 3},          // 0x6165ed
    {0xff, SkillFolder, "EarthQuake", 5},          // 0x616603
    {0x101, SkillFolder, "EarthQuake", 7},         // 0x61661c
    {0x102, SkillFolder, "EarthQuake", 8},         // 0x616632
    {0x103, SkillFolder, "flashing", -1},          // 0x616648
    {0x104, SkillFolder, "tail", -1},              // 0x61665e
    {0xfe, SkillFolder, "EarthQuake", 4},          // 0x616677
    {0x100, SkillFolder, "EarthQuake", 6},         // 0x61668d
    {0x105, SkillFolder, "Piercing", -1},          // 0x6166a3
    {0x107, SkillFolder, "WaveForce", -1},         // 0x6166b9
    {0x108, SkillFolder, "Blizzard", -1},          // 0x6166d2
    {0x129, SkillFolder, "ManyFlag", -1},          // 0x6166e8
    {0x12a, SkillFolder, "MuSign", -1},            // 0x6166fe
    {0x136, SkillFolder, "GroundCrystal", -1},     // 0x616714
    {0x137, SkillFolder, "skinshell", -1},         // 0x61672d
    {0x138, SkillFolder, "ManaRune", -1},          // 0x616743
    {0x139, SkillFolder, "Javelin", -1},           // 0x616759
    {0x13a, SkillFolder, "ArrowImpact", -1},       // 0x61676f
    {0x13b, SkillFolder, "SwordForce", -1},        // 0x616788
    {0x12b, SkillFolder, "FlyBigStone1", -1},      // 0x61679e
    {0x12c, SkillFolder, "FlyBigStone2", -1},      // 0x6167b4
    {0x12d, SkillFolder, "FlySmallStone1", -1},    // 0x6167ca
    {0x12e, SkillFolder, "FlySmallStone2", -1},    // 0x6167e3
    {0x12f, SkillFolder, "WallStone1", -1},        // 0x6167f9
    {0x130, SkillFolder, "WallStone2", -1},        // 0x61680f
    {0x131, SkillFolder, "GatePart1", -1},         // 0x616825
    {0x132, SkillFolder, "GatePart2", -1},         // 0x61683e
    {0x133, SkillFolder, "GatePart3", -1},         // 0x616854
    {0x134, SkillFolder, "Aurora", -1},            // 0x61686a
    {0x135, SkillFolder, "TowerGatePlane", -1},    // 0x616880
    {0x13c, SkillFolder, "golem_stone", -1},       // 0x616899
    {0x13d, SkillFolder, "bossrock", -1},          // 0x6168af
    {0x13e, SkillFolder, "bossrocklight", -1},     // 0x6168c5
    {0x140, SkillFolder, "ProtectGuild", -1},      // 0x6168db
    {0x145, SkillFolder, "elf_skill", -1},         // 0x6168f4
    {0x146, SkillFolder, "WaveForce", -1},         // 0x61690a
    {0x147, SkillFolder, "deathsp_eff", -1},       // 0x616920
}};
} // namespace

std::span<const Data::Models::ModelFile> PlayerModelFiles()
{
    return PlayerFiles.files;
}

std::span<const Data::Models::ModelFile> ItemModelFiles()
{
    return ItemFiles.files;
}

std::span<const Data::Models::ModelFile> SkillModelFiles()
{
    return SkillFiles;
}
} // namespace Client::Tables
