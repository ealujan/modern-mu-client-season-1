#pragma once

#include "Kernel/OwnCharacterRecord.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Tables/TextTable.h"

#include "support/BareWorld.h"
#include "support/GoldenDir.h"
#include "support/ItemSetFiles.h"
#include "support/PlayerActors.h"
#include "support/SceneDataFiles.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace Client::Tests
{
// A world with Data (MU_CLIENT_GOLDEN_DIR, or the repo's), for the flows that enter it: the F3 03 of
// LorenciaEntryReply loads map 0 and publishes the entry. The own record without equipment, Item.bmd without marked
// weapons and the set tables without sets, as test_world_entry.cpp's. On the heap, like BareWorld.
struct DataWorld : BareWorld
{

    DataWorld()
    {
        world.OwnCharacter().ClearEquipmentForEntry();
        items = std::make_unique<Tables::ItemTable>(ItemsMarking({}));
        itemSets = std::make_unique<Tables::ItemSetTables>(
            ItemSetTablesFrom(std::vector<std::byte>(Tables::ItemSetTypeTableSize, std::byte{0xff}),
                              std::vector<std::byte>(Tables::ItemSetOptionTableSize, std::byte{0xff})));
        resources.dataRoot = GoldenDir();
        resources.items = items.get();
        resources.itemSetTables = itemSets.get();
        resources.texts = &texts;
        ReadyForTheList();
    }

    // The name of map 0 (text 30) and the welcome line's 484, synthetic.
    Tables::TextTable texts = MakeTextTable({{30, "<mapa 0>"}, {484, " <bienvenida>"}});
};
} // namespace Client::Tests
