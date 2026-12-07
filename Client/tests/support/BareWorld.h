#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Models/Cloth.h"
#include "Joints/EffectSpawner.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldState.h"
#include "Pets/HelperTable.h"
#include "Session/ModuleStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Camera/GameCamera.h"
#include "Terrain/WorldTerrain.h"

#include "Session/RuntimeStates.h"
#include "Maps/MapId.h"
#include "support/ItemSetFiles.h"
#include "support/LetterMeasure.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace Client::Tests
{
// A world without Data, with the player's skeleton and a measure for the chat, for what takes the WorldEntryResources.
// On the heap (std::make_unique): a WorldState on the stack overflows MSVC's Debug stack.
struct BareWorld
{
    BareWorld()
    {
        models.Set(Tables::Word(Tables::PlayerSkeletonModel), {}, PlayerActionsSkeleton(), {});
    }

    // Map 0, flat and in zeros, and item tables without items: a warp needs the map (0x5f93c0), a regen the tables too
    // (0x40c600).
    void ReadyForTransitions()
    {
        world.CurrentMap() = Client::Maps::MapId{0};
        states.terrain.current.attributes = std::make_unique<Data::Terrain::TerrainAttributes>();
        states.terrain.current.heights = std::make_unique<Data::Terrain::TerrainHeights>();
        items = std::make_unique<Tables::ItemTable>(ItemsMarking({}));
        itemSets = std::make_unique<Tables::ItemSetTables>(
            ItemSetTablesFrom(std::vector<std::byte>(Tables::ItemSetTypeTableSize),
                              std::vector<std::byte>(Tables::ItemSetOptionTableSize)));
        resources.items = items.get();
        resources.itemSetTables = itemSets.get();
    }

    // The login scene's world (55), flat: the list's characters stand on it, as test_selection_state.cpp's.
    void ReadyForTheList()
    {
        Terrain::WorldTerrain login;
        login.heights = std::make_unique<Data::Terrain::TerrainHeights>();
        login.attributes = std::make_unique<Data::Terrain::TerrainAttributes>();
        selection.RetainTerrain(Client::Maps::MapId{LoginWorld}, std::move(login));
    }

    static constexpr int LoginWorld = 55;

    Kernel::WorldState world;
    Session::ModuleStates states;
    FrontEnd::SelectionState selection{world, world.States().guild};
    Camera::GameCamera camera;
    Camera::GameCameraInput input;
    Models::ClothWorld cloth;
    FrontEnd::SingleModelLibrary models;
    LetterMeasure measure;
    std::unique_ptr<Tables::ItemTable> items;
    std::unique_ptr<Tables::ItemSetTables> itemSets;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Joints::EffectSpawner effectSpawner;
    Pets::TableHelpers helperHooks{world, &cloth.random};
    Kernel::WorldEntryResources resources{.world = world,
                                          .selection = selection,
                                          .dataRoot = {},
                                          .cloth = cloth,
                                          .camera = camera,
                                          .cameraInput = input,
                                          .models = models,
                                          .log = log,
                                          .textMeasure = &measure,
                                          .states = &states,
                                          .effectSpawner = &effectSpawner,
                                          .helperHooks = &helperHooks};
};
} // namespace Client::Tests
