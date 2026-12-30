#include "Assets/FaunaModels.h"
#include "Audio/Playback.h"
#include "Monsters/MonsterKinds.h"
#include "Assets/MonsterModelTable.h"
#include "Sound/MonsterSounds.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Data/Models/Model.h"
#include "Data/Textures/TextureSet.h"
#include "Math/HalfLifeMath.h"
#include "Models/ModelTextureSlots.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/SyntheticModels.h"
#include "support/TemporaryFolder.h"
#include "support/TextureFiles.h"
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "Assets/WorldModels.h"
#include "Maps/MapId.h"
#include "support/GoldenDir.h"
#include <cstddef>
#include <cstdint>

namespace
{
class SoundRegistrationPlayback final : public Client::Audio::IPlayback
{
public:
    void PlaySound(std::int32_t, std::optional<glm::vec3>, bool) override {}
    void StopSound(std::int32_t, bool) override {}
    void SetEffectsVolume(std::uint8_t) override {}
    void SetListener(glm::vec3, glm::vec3) override {}
    void RegisterSound(std::int32_t id, std::string_view path) override
    {
        registrations.emplace_back(id, path);
    }

    std::vector<std::pair<std::int32_t, std::string>> registrations;
};

void WriteMonster(const std::filesystem::path& root, int number)
{
    auto model = Client::Tests::SampleModel();
    const auto action = model.actions.front();
    model.actions.assign(8, action);
    for (auto& bone : model.bones)
        if (!bone.dummy)
        {
            const auto frames = bone.actions.front();
            bone.actions.assign(8, frames);
        }
    model.meshes.front().textureName = "fauna.tga";
    Client::Tests::WriteSceneFile(root, "Monster/Monster" + std::to_string(number) + ".bmd",
                                  Client::Tests::PlainBmd(Client::Tests::BmdContent(model), 0x0a));
    Client::Tests::WriteSceneFile(root, "Monster/fauna.OZT", Client::Tests::PlainOzt(2, 2));
}
TEST(FaunaModelsTest, AReaderWithoutTheModelsSeesNoModelAndTheZeroPose)
{
    const Client::Assets::FaunaModels& empty = Client::Assets::FaunaModelsOrEmpty(nullptr);

    EXPECT_EQ(empty.SkeletonOf(Client::Models::ModelId{0x153}), nullptr);
    EXPECT_EQ(empty.PoseKey(0x153), 0);
    EXPECT_EQ(empty.PoseFrame(0x153), 0.0f);
}

TEST(FaunaModelsTest, AReaderWithTheModelsSeesTheirPose)
{
    Client::Assets::FaunaModels models;
    models.RecordAnimation(0x153, 2.5f, 2);

    const Client::Assets::FaunaModels& seen = Client::Assets::FaunaModelsOrEmpty(&models);

    EXPECT_EQ(&seen, &models);
    EXPECT_EQ(seen.PoseKey(0x153), 2);
}

TEST(FaunaModelsTest, CachedMonsterSoundsAreRegisteredAgainAfterWorldSoundRelease)
{
    Client::Tests::TemporaryFolder folder{"fauna-model32-audio"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{Client::Render::TextureSlot{0x500}};
    Client::Assets::FaunaModels models;
    Client::Sound::ModelSoundTable sounds;
    SoundRegistrationPlayback audio;
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, slots, nullptr, &sounds, &audio};

    ASSERT_TRUE(models.Prepare(0x1f, context).HasValue());
    const auto firstRegistration = audio.registrations;
    ASSERT_FALSE(firstRegistration.empty());
    ASSERT_TRUE(models.Prepare(0x1f, context).HasValue());
    EXPECT_EQ(audio.registrations, firstRegistration);

    models.ResetSoundRegistrationStamps();
    ASSERT_TRUE(models.Prepare(0x1f, context).HasValue());
    auto expected = firstRegistration;
    expected.insert(expected.end(), firstRegistration.begin(), firstRegistration.end());
    EXPECT_EQ(audio.registrations, expected);
}

TEST(FaunaModelsTest, PrepareLoadsMonster32AndItsExactActionStoresOnce)
{
    Client::Tests::TemporaryFolder folder{"fauna-model32"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{Client::Render::TextureSlot{0x500}};
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, slots};
    const auto result = models.Prepare(0x1f, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_NE(models.Find(Client::Models::ModelId{0x171}), nullptr);
    const auto* skeleton = models.SkeletonOf(Client::Models::ModelId{0x171});
    ASSERT_NE(skeleton, nullptr);
    ASSERT_EQ(skeleton->actions.size(), 8U);
    EXPECT_FLOAT_EQ(skeleton->actions[0].speed, .25f);
    EXPECT_FLOAT_EQ(skeleton->actions[1].speed, .8f);
    EXPECT_FLOAT_EQ(skeleton->actions[2].speed, .34f);
    EXPECT_FLOAT_EQ(skeleton->actions[3].speed, .5f);
    EXPECT_FLOAT_EQ(skeleton->actions[4].speed, .7f);
    EXPECT_FLOAT_EQ(skeleton->actions[5].speed, .5f);
    EXPECT_FLOAT_EQ(skeleton->actions[6].speed, .55f);
    EXPECT_FLOAT_EQ(skeleton->actions[7].speed, .8f);
    EXPECT_FALSE(skeleton->actions[1].repeats);
    EXPECT_FALSE(skeleton->actions[6].repeats);
    EXPECT_EQ(models.MeshTextures(Client::Models::ModelId{0x171}).front(), Client::Render::TextureSlot{0x500});
    EXPECT_EQ(store.loadCalls, 1);
    EXPECT_TRUE(models.Prepare(0x1f, context).HasValue());
    EXPECT_EQ(store.loadCalls, 1);
    EXPECT_EQ(models.SoundFiles().size(), 3U);
}
// 0x613127: with `sounds`, the load of 0x1f (with meshes) writes the sound table of 0x171 as a monster's creation
// does (0x612c80); the second, which reuses the model, does not write it again.
TEST(FaunaModelsTest, PrepareWritesTheSoundTableOfTheLoadedMonster)
{
    Client::Tests::TemporaryFolder folder{"fauna-model32-sounds"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{Client::Render::TextureSlot{0x500}};
    Client::Assets::FaunaModels models;
    Client::Sound::ModelSoundTable sounds;
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, slots, nullptr, &sounds};
    ASSERT_TRUE(models.Prepare(0x1f, context).HasValue());
    Client::Sound::ModelSoundTable expected;
    Client::Sound::WriteMonsterSounds(0x1f, expected);
    EXPECT_EQ(sounds, expected);
    ASSERT_TRUE(Client::Sound::WrittenSounds(sounds, 0x171).has_value());
    sounds.clear();
    ASSERT_TRUE(models.Prepare(0x1f, context).HasValue());
    EXPECT_TRUE(sounds.empty());
}

TEST(FaunaModelsTest, PrepareLoadsMonster34AndKeepsTheGenericActionSettings)
{
    Client::Tests::TemporaryFolder folder{"fauna-model34"};
    WriteMonster(folder.Path(), 34);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{Client::Render::TextureSlot{0x500}};
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, slots};
    const auto result = models.Prepare(0x21, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    const auto* skeleton = models.SkeletonOf(Client::Models::ModelId{0x173});
    ASSERT_NE(skeleton, nullptr);
    EXPECT_FLOAT_EQ(skeleton->actions[1].speed, .2f);
    EXPECT_FLOAT_EQ(skeleton->actions[3].speed, .33f);
    EXPECT_TRUE(skeleton->actions[1].repeats);
    EXPECT_FALSE(skeleton->actions[6].repeats);
    EXPECT_EQ(models.SoundFiles().size(), 2U);
}
// 0x612d50 from the map load (0x61a560) and the return to the selection (0x61eef0): 0x4f0680 drops the texture
// reference of each mesh of a monster model and empties it, so the next 0x612d90 reads it and uploads its texture
// again.
TEST(FaunaModelsTest, ReleasingTheCreatureModelsDropsTheirTexturesAndTheNextCreationLoadsThemAgain)
{
    Client::Tests::TemporaryFolder folder{"fauna-creature-release"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Assets::FaunaModels fauna;
    auto& table = fauna.TextureTable();
    table.Bind(store);
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, table.Slots(), &table};
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    const Client::Models::ModelId model{0x171};
    const auto slot = fauna.MeshTextures(model).front();
    ASSERT_EQ(table.References(slot), 1);

    fauna.ReleaseTheCreatureModels();

    EXPECT_EQ(table.References(slot), 0);
    EXPECT_FALSE(store.Find(slot));
    EXPECT_TRUE(fauna.MeshTextures(model).empty());
    ASSERT_NE(fauna.SkeletonOf(model), nullptr);
    EXPECT_TRUE(fauna.SkeletonOf(model)->actions.empty());
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    EXPECT_EQ(store.loadCalls, 2);
    EXPECT_EQ(fauna.SkeletonOf(model)->actions.size(), 8u);
    const auto reloaded = fauna.MeshTextures(model).front();
    EXPECT_EQ(table.References(reloaded), 1);
    EXPECT_TRUE(store.Find(reloaded));
}

// 0x4f068c: 0x4f0680 does nothing with a model without bones, which keeps its meshes and its texture reference.
TEST(FaunaModelsTest, ACreatureModelWithoutBonesIsNotReleased)
{
    Client::Tests::TemporaryFolder folder{"fauna-creature-no-bones"};
    auto boneless = Client::Tests::SampleModel();
    const auto action = boneless.actions.front();
    boneless.actions.assign(8, action);
    boneless.bones.clear();
    boneless.meshes.front().textureName = "fauna.tga";
    Client::Tests::WriteSceneFile(folder.Path(), "Monster/Monster32.bmd",
                                  Client::Tests::PlainBmd(Client::Tests::BmdContent(boneless), 0x0a));
    Client::Tests::WriteSceneFile(folder.Path(), "Monster/fauna.OZT", Client::Tests::PlainOzt(2, 2));
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Assets::FaunaModels fauna;
    auto& table = fauna.TextureTable();
    table.Bind(store);
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, table.Slots(), &table};
    const auto prepared = fauna.Prepare(0x1f, context);
    ASSERT_TRUE(prepared.HasValue()) << prepared.Error();
    const Client::Models::ModelId model{0x171};
    const auto slot = fauna.MeshTextures(model).front();

    fauna.ReleaseTheCreatureModels();

    EXPECT_EQ(fauna.MeshTextures(model).front(), slot);
    EXPECT_EQ(table.References(slot), 1);
    EXPECT_TRUE(store.Find(slot));
}

TEST(FaunaModelsTest, MissingRequiredMonsterStopsBeforeTexturesOrFalsePreparation)
{
    Client::Tests::TemporaryFolder folder{"fauna-missing"};
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{Client::Render::TextureSlot{0x500}};
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, slots};
    const auto result = models.Prepare(0x1f, context);
    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(models.Find(Client::Models::ModelId{0x171}), nullptr);
    EXPECT_EQ(store.loadCalls, 0);
    EXPECT_EQ(slots.Next().value, 0x500);
}
} // namespace

namespace
{
TEST(FaunaModelsTest, AFailedTextureReplacementLeavesTheResidentWithItsOwner)
{
    Client::Tests::TemporaryFolder folder{"fauna-failed-replacement"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::WriteSceneFile(folder.Path(), "Monster/resident.OZT", Client::Tests::PlainOzt(8, 8));
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Assets::FaunaModels fauna;
    auto& table = fauna.TextureTable();
    table.Bind(store);
    const auto slot = table.Slots().Next();
    const Client::Data::Textures::TextureSetEntry entry{"Monster/resident.tga", slot.value, {}};
    const auto loaded = Client::Data::Textures::LoadTextureSet(folder.Path(), std::span(&entry, 1));
    ASSERT_TRUE(loaded.HasValue());
    ASSERT_TRUE(table.Upload(loaded.Value().front()).HasValue());
    table.Slots().SetName(slot, "resident.tga.extra");
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, table.Slots(), &table};

    store.failNextLoad = true;
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    const auto bindings = fauna.MeshTextures(Client::Models::ModelId{0x171});
    ASSERT_FALSE(bindings.empty());
    EXPECT_EQ(bindings.front(), Client::Render::UnboundModelTextureSlot);
    EXPECT_EQ(table.Slots().NameOf(slot), "resident.tga.extra");
    EXPECT_EQ(table.Slots().Next().value, slot.value + 1);
    EXPECT_EQ(table.References(slot), 1);
    ASSERT_TRUE(store.Find(slot));
    EXPECT_EQ(store.Find(slot)->texture.width, 8);

    fauna.Release();
    EXPECT_EQ(table.References(slot), 1);
    table.Slots().SetNext(slot);
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    EXPECT_EQ(fauna.MeshTextures(Client::Models::ModelId{0x171}).front(), slot);
    EXPECT_EQ(table.Slots().NameOf(slot), "fauna.tga");
    EXPECT_EQ(table.References(slot), 1);
    ASSERT_TRUE(store.Find(slot));
    EXPECT_EQ(store.Find(slot)->texture.width, 2);
}

TEST(FaunaModelsTest, AFailedEmptySlotDoesNotOwnALaterUpload)
{
    Client::Tests::TemporaryFolder folder{"fauna-empty-texture-slot"};
    WriteMonster(folder.Path(), 32);
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Assets::FaunaModels fauna;
    auto& table = fauna.TextureTable();
    const auto slot = table.Slots().Next();
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, table.Slots(), &table};
    store.failNextLoad = true;
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    EXPECT_TRUE(table.Slots().NameOf(slot).empty());
    EXPECT_EQ(table.Slots().Next().value, slot.value + 1);
    EXPECT_EQ(fauna.MeshTextures(Client::Models::ModelId{0x171}).front(), Client::Render::UnboundModelTextureSlot);

    const Client::Data::Textures::TextureSetEntry entry{"Monster/fauna.tga", slot.value, {}};
    const auto loaded = Client::Data::Textures::LoadTextureSet(folder.Path(), std::span(&entry, 1));
    ASSERT_TRUE(loaded.HasValue());
    table.Slots().SetName(slot, "later.tga");
    ASSERT_TRUE(table.Upload(loaded.Value().front()).HasValue());

    fauna.Release();
    EXPECT_EQ(table.References(slot), 1);
    EXPECT_EQ(table.Slots().NameOf(slot), "later.tga");
    EXPECT_TRUE(store.Find(slot));
}

TEST(FaunaModelsTest, AMapTransitionSharesMonsterReferencesAndACachedMonsterSeesAReusedSlot)
{
    Client::Tests::TemporaryFolder folder{"fauna-map-textures"};
    WriteMonster(folder.Path(), 32);
    auto object = Client::Tests::SampleModel();
    object.meshes.front().textureName = "fauna.tga";
    Client::Tests::WriteSceneFile(folder.Path(), "Object2/Object41.bmd",
                                  Client::Tests::PlainBmd(Client::Tests::BmdContent(object), 0x0a));
    Client::Tests::WriteSceneFile(folder.Path(), "Object2/fauna.OZT", Client::Tests::PlainOzt(2, 2));
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots initial{{0x69}};
    Client::Assets::FaunaModels fauna;
    auto& table = fauna.TextureTable();
    Client::Assets::WorldModels world;
    ASSERT_TRUE(world.Load(folder.Path(), 1, store, log, &initial, nullptr, &table).HasValue());
    fauna.Bind(&world);
    Client::Assets::FaunaModelLoadContext context{folder.Path(), store, log, *world.TextureSlots(), &table};
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    const auto slot = fauna.MeshTextures(Client::Models::ModelId{0x171}).front();
    EXPECT_EQ(slot.value, 0x41c);
    EXPECT_EQ(table.References(slot), 2);
    world.Release();
    EXPECT_EQ(table.References(slot), 1);
    EXPECT_TRUE(store.Find(slot));
    ASSERT_TRUE(world.Load(folder.Path(), 1, store, log, &initial, nullptr, &table).HasValue());
    EXPECT_EQ(world.MeshTextures(Client::Models::ModelId{40}).front(), slot);
    // 0x60d550 searches [0, next): the name at next = 0x41c falls outside and is uploaded again. 0x63bfcf drops that
    // old reference before overwriting, even with the BMD cached.
    EXPECT_EQ(table.References(slot), 1);
    EXPECT_EQ(store.loadCalls, 2);
    ASSERT_TRUE(fauna.TextureMetadataOf(slot.value));
    fauna.Release();
    EXPECT_EQ(table.References(slot), 0);
    EXPECT_FALSE(store.Find(slot));
    world.Release();
    EXPECT_FALSE(store.Find(slot));
}
} // namespace

namespace
{
using GoldenFaunaModels = Client::Tests::GoldenDataTest;
TEST_F(GoldenFaunaModels, BothRealMonsterResourcesPrepareTheirMeshesTexturesAndActionTables)
{
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{{0x41c}};
    Client::Assets::FaunaModels fauna;
    Client::Assets::FaunaModelLoadContext context{m_dataRoot, store, log, slots};
    ASSERT_TRUE(fauna.Prepare(0x1f, context).HasValue());
    ASSERT_TRUE(fauna.Prepare(0x21, context).HasValue());
    for (const std::uint16_t model : {std::uint16_t{0x171}, std::uint16_t{0x173}})
    {
        ASSERT_NE(fauna.Find(Client::Models::ModelId{model}), nullptr);
        EXPECT_FALSE(fauna.Find(Client::Models::ModelId{model})->meshes.empty());
        ASSERT_NE(fauna.SkeletonOf(Client::Models::ModelId{model}), nullptr);
        EXPECT_GE(fauna.SkeletonOf(Client::Models::ModelId{model})->actions.size(), 7U);
        EXPECT_EQ(fauna.MeshTextures(Client::Models::ModelId{model}).size(),
                  fauna.Find(Client::Models::ModelId{model})->meshes.size());
    }
    EXPECT_GT(store.Size(), 0U);
}
} // namespace

// 0x612d90 and 0x612270 with the lab's Data (P-C176): each number the cases of 0x5141e0 and their event creators ask
// for loads its Monster{n + 1}.bmd with meshes, textures and the actions its tables write; 0x31 (Monster50) is
// missing and fails (P-C173). Each NPC with a case loads, BloodCastle01 too (Q-C108).
namespace
{
using GoldenMonsterModels = Client::Tests::GoldenDataTest;

struct GoldenLoad
{
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Models::ModelTextureSlots slots{{0x41c}};
};

TEST_F(GoldenMonsterModels, EveryMonsterOfTheCasesLoadsWithItsActionTables)
{
    auto load = std::make_unique<GoldenLoad>();
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{m_dataRoot, load->store, load->log, load->slots};
    std::set<std::int32_t> numbers;
    const auto collect = [&numbers](const Client::Monsters::MonsterKind& kind)
    {
        for (const Client::Monsters::MonsterStep& step : kind.steps)
            if (step.kind == Client::Monsters::MonsterStepKind::LoadMonster)
            {
                numbers.insert(static_cast<std::int32_t>(step.value));
                // 0x51443f adds rand() % 2.
                if (step.plusRandom)
                    numbers.insert(static_cast<std::int32_t>(step.value) + 1);
            }
    };
    for (const auto& kind : Client::Monsters::MainMonsterKinds())
        collect(kind);
    collect(Client::Monsters::DefaultMonsterKind());
    for (const auto& event : Client::Monsters::EventMonsterKinds())
        collect(event.kind);
    ASSERT_FALSE(numbers.empty());
    for (const std::int32_t number : numbers)
    {
        SCOPED_TRACE(number);
        const auto loaded = models.LoadMonster(number, Client::Maps::MapId{0}, context);
        if (number == 0x31)
        {
            ASSERT_FALSE(loaded.HasValue());
            EXPECT_NE(loaded.Error().find("Monster50.bmd"), std::string::npos) << loaded.Error();
            continue;
        }
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const auto model = static_cast<std::uint16_t>(Client::Assets::FirstMonsterModel + number);
        ASSERT_NE(models.Find(Client::Models::ModelId{model}), nullptr);
        ASSERT_NE(models.SkeletonOf(Client::Models::ModelId{model}), nullptr);
        if (models.Find(Client::Models::ModelId{model})->meshes.empty())
            continue;
        EXPECT_EQ(models.MeshTextures(Client::Models::ModelId{model}).size(),
                  models.Find(Client::Models::ModelId{model})->meshes.size());
        EXPECT_FALSE(models.SkeletonOf(Client::Models::ModelId{model})->actions[6].repeats);
    }
    // 0x613137: Monster01 with the bull's five .wav files, its sounds and the head bone at 0x14.
    EXPECT_EQ(models.SkeletonOf(Client::Models::ModelId{0x152})->headBone, 0x14);
    EXPECT_EQ(models.SoundActions(0x152)[4], 4);
    // 0x612ea3: 3 multiplies actions 0 to 5 by 1.2 (0.25 · 1.2).
    EXPECT_EQ(models.SkeletonOf(Client::Models::ModelId{0x155})->actions[0].speed, 0.25f * 1.2f);
    EXPECT_EQ(models.SkeletonOf(Client::Models::ModelId{0x155})->actions[6].speed, 0.55f);
    EXPECT_EQ(models.SkeletonOf(Client::Models::ModelId{0x155})->headBone, 0x10);
    // 0x5149ce..0x514a45: the Drakans' creation takes the shine off meshes 0, 3 and 4 of Monster55 (0x188).
    const auto drakan = models.MeshTraitsOf(Client::Models::ModelId{0x188});
    ASSERT_GE(drakan.size(), 5u);
    for (std::size_t mesh = 0; mesh < drakan.size(); ++mesh)
        EXPECT_EQ(drakan[mesh].shines, mesh != 0 && mesh != 3 && mesh != 4) << mesh;
    // 0x613f97: 0x1b leaves +0x88 at 1.
    EXPECT_EQ(models.ModelByte(0x16d, 0x88), std::optional<std::uint8_t>{std::uint8_t{1}});
    // 0x50c21c..0x50c281: +0x376 0x4d copies bone 24 of Monster56 (0x189) and bones 23 and 14 of Monster57 (0x18a).
    EXPECT_GT(models.SkeletonOf(Client::Models::ModelId{0x189})->bones.size(), 24u);
    EXPECT_GT(models.SkeletonOf(Client::Models::ModelId{0x18a})->bones.size(), 23u);
    // 0x50c762 and 0x50c83b: 0x2a (Monster32, 0x171) hangs from bone 0x3d and the statues (Monster61, 0x18e) from 1.
    EXPECT_GT(models.SkeletonOf(Client::Models::ModelId{0x171})->bones.size(), 0x3du);
    EXPECT_GT(models.SkeletonOf(Client::Models::ModelId{0x18e})->bones.size(), 1u);
}

TEST_F(GoldenMonsterModels, EveryNpcOfTheCasesLoads)
{
    auto load = std::make_unique<GoldenLoad>();
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{m_dataRoot, load->store, load->log, load->slots};
    for (std::uint16_t model = 0x1cb; model <= 0x208; model = static_cast<std::uint16_t>(model + 1))
    {
        SCOPED_TRACE(model);
        const auto loaded = models.LoadNpc(model, context);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        if (Client::Assets::NpcModelCaseOf(model).ops.empty())
            continue;
        const auto* skeleton = models.SkeletonOf(Client::Models::ModelId{model});
        ASSERT_NE(skeleton, nullptr);
        for (const auto& action : skeleton->actions)
            EXPECT_EQ(action.speed, Client::Assets::NpcActionSpeed);
    }
    // 0x6122c4: Female01 and its parts from 0x1da to 0x1e3, each with its textures.
    for (const int part : {0x1da, 0x1db, 0x1dc, 0x1dd, 0x1de, 0x1df, 0x1e2, 0x1e3})
    {
        const auto model = static_cast<std::uint16_t>(part);
        ASSERT_NE(models.Find(Client::Models::ModelId{model}), nullptr) << part;
        EXPECT_EQ(models.MeshTextures(Client::Models::ModelId{model}).size(),
                  models.Find(Client::Models::ModelId{model})->meshes.size());
    }
    // 0x612590: the blacksmith asks for nBlackSmith.wav with one buffer and no flags.
    const auto sounds = models.SoundFiles();
    EXPECT_TRUE(
        std::any_of(sounds.begin(), sounds.end(), [](const Client::Assets::FaunaResourceSound& sound)
                    { return sound.id == 0xa0 && sound.path == "Sound\\nBlackSmith.wav" && sound.buffers == 1; }));
}

// NPC\BloodCastle01.bmd hangs bones 43 and 44 from 45, which comes after them (Q-C108): 0x4eb860 poses in order, so
// they take the bone 45 the previous pose left in the buffer. A new buffer (zeros, like MonsterDrawing's) leaves them
// at zero.
TEST_F(GoldenMonsterModels, TheBloodCastleNpcHangsTwoBonesFromThePreviousPose)
{
    auto load = std::make_unique<GoldenLoad>();
    Client::Assets::FaunaModels models;
    Client::Assets::FaunaModelLoadContext context{m_dataRoot, load->store, load->log, load->slots};
    ASSERT_TRUE(models.LoadNpc(0x1f3, context).HasValue());
    const Client::Models::Skeleton* skeleton = models.SkeletonOf(Client::Models::ModelId{0x1f3});
    ASSERT_NE(skeleton, nullptr);
    ASSERT_GT(skeleton->bones.size(), 45u);
    EXPECT_EQ(skeleton->bones[43].parent, 45);
    EXPECT_EQ(skeleton->bones[44].parent, 45);
    std::vector<Client::Math::BoneTransform> bones(skeleton->bones.size(), Client::Math::BoneTransform(0.0f));

    ASSERT_TRUE(Client::Models::PoseSkeleton(*skeleton, {}, {}, {}, bones));
    EXPECT_EQ(bones[43], Client::Math::BoneTransform(0.0f));
    EXPECT_NE(bones[45], Client::Math::BoneTransform(0.0f));

    const Client::Math::BoneTransform previous = bones[45];
    ASSERT_TRUE(Client::Models::PoseSkeleton(*skeleton, {}, {}, {}, bones));
    EXPECT_NE(bones[43], Client::Math::BoneTransform(0.0f));
    EXPECT_EQ(bones[45], previous);
}

// Q-C857: the Breeder (0x1f6) calls 0x60d5f0 in its case (0x612b47) and again in the tail (0x612b8b), which finds
// each name and adds a reference to it; the blacksmith (0x1ce) only goes through the tail.
TEST_F(GoldenMonsterModels, TheNpcTailAddsASecondReferenceToTheTexturesOfItsCase)
{
    auto load = std::make_unique<GoldenLoad>();
    Client::Assets::FaunaModels models;
    models.TextureTable().Bind(load->store);
    auto context = models.LoadContextOf(m_dataRoot, load->log);
    ASSERT_TRUE(context.has_value());
    ASSERT_TRUE(models.LoadNpc(0x1f6, *context).HasValue());
    ASSERT_TRUE(models.LoadNpc(0x1ce, *context).HasValue());
    ASSERT_FALSE(models.MeshTextures(Client::Models::ModelId{0x1f6}).empty());
    for (const auto slot : models.MeshTextures(Client::Models::ModelId{0x1f6}))
        EXPECT_EQ(models.TextureTable().References(slot), 2) << slot.value;
    ASSERT_FALSE(models.MeshTextures(Client::Models::ModelId{0x1ce}).empty());
    for (const auto slot : models.MeshTextures(Client::Models::ModelId{0x1ce}))
        EXPECT_EQ(models.TextureTable().References(slot), 1) << slot.value;
}
} // namespace
