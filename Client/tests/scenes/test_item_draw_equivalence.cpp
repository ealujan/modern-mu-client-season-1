#include "Actors/Drawing/CharacterDrawing.h"

#include "Assets/PlayerSkeleton.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Models/ModelTextures.h"
#include "Tables/PlayerModels.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterAppearance.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Models/IModelLibrary.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/Pass3D.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Camera/SceneCameras.h"

#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Tasks 1 and 4 of docs/superpowers/plans/2026-11-23-item-glow-unification.md: one worn part drawn as a player draws it
// (DrawPlayerParts) and by the full port (DrawWornParts) over the same pose, and the first thing that differs. Task 1
// found five differences while players went on the first port; since Task 4 no row differs. The traced character's
// parts keep the first port's triangles, which GoldenCharacterDrawing checks against the selection's trace.
namespace
{
using Client::Actors::Drawing::DrawnCharacter;
using Client::Actors::Drawing::ItemDrawContext;
using Client::Actors::Drawing::ItemPart;
using Client::Actors::Drawing::ItemPartOwner;
using Client::Actors::Drawing::ItemSpecialDrawContext;
using Client::Actors::Drawing::ObjectOutlinePass;
using Client::Actors::Drawing::WornParts;
using Client::Crt::CrtRandom;
using Client::Data::Models::LoadModelFile;
using Client::Data::Models::Model;
using Client::Data::Models::ModelFile;
using Client::Kernel::BodyPart;
using Client::Kernel::CharacterAppearance;
using Client::Kernel::WornItem;
using Client::Models::IModelLibrary;
using Client::Models::Skeleton;
using Client::Render::ModelBatch;
using Client::Render::ModelDrawCommand;
using Client::Render::ModelDrawState;
using Client::Render::ModelVertex;
using Client::Render::TextureSlot;

constexpr std::uint16_t ArmorMale17 = 0x1212 + 16;
constexpr std::uint16_t ArmorMale10 = 0x1212 + 9;
constexpr std::uint16_t ArmorChrome = 0x1221;
constexpr std::uint16_t ArmorClass = 0x221a;
constexpr std::uint8_t SecondClassBit = 8;
constexpr std::size_t ArmorPart = 2;

// The clock of the selection trace, where the ancient pulse is at its floor (0.0029), and one where it is not (0.9).
constexpr std::int64_t TraceClock = 26437420;
constexpr std::int64_t PulseOnClock = 1571;

class PartModels final : public IModelLibrary
{
public:
    [[nodiscard]] bool Load(const std::filesystem::path& dataRoot, std::uint16_t model)
    {
        return LoadOne(dataRoot, Client::Tables::PlayerSkeletonModel) && LoadOne(dataRoot, model);
    }

    [[nodiscard]] const Model* Find(Client::Models::ModelId model) const override
    {
        const auto found = m_models.find(model.Value());
        return found == m_models.end() ? nullptr : &found->second;
    }

    [[nodiscard]] const Skeleton* SkeletonOf(Client::Models::ModelId model) const override
    {
        const auto found = m_skeletons.find(model.Value());
        return found == m_skeletons.end() ? nullptr : &found->second;
    }

    [[nodiscard]] std::span<const TextureSlot> MeshTextures(Client::Models::ModelId model) const override
    {
        const auto found = m_slots.find(model.Value());
        return found == m_slots.end() ? std::span<const TextureSlot>{} : std::span<const TextureSlot>(found->second);
    }

private:
    static std::optional<ModelFile> FileOf(std::uint16_t model)
    {
        for (const std::span<const ModelFile> table :
             {Client::Tables::PlayerModelFiles(), Client::Tables::ItemModelFiles()})
        {
            for (const ModelFile& file : table)
            {
                if (file.model == model)
                    return file;
            }
        }
        return std::nullopt;
    }

    bool LoadOne(const std::filesystem::path& dataRoot, std::uint16_t model)
    {
        if (m_models.contains(model))
            return true;
        const std::optional<ModelFile> file = FileOf(model);
        if (!file)
        {
            ADD_FAILURE() << "no table has model " << model;
            return false;
        }
        auto loaded = LoadModelFile(dataRoot, *file);
        if (!loaded.HasValue())
        {
            ADD_FAILURE() << "model " << model << " did not load";
            return false;
        }
        Model read = std::move(loaded).Value();
        auto skeleton = model == Client::Tables::PlayerSkeletonModel ? Client::Assets::MakePlayerSkeleton(read)
                                                                     : Client::Models::MakeSkeleton(read);
        if (!skeleton.HasValue())
        {
            ADD_FAILURE() << "the skeleton of model " << model;
            return false;
        }
        std::vector<TextureSlot> slots;
        for (std::size_t index = 0; index < read.meshes.size(); ++index)
        {
            const auto fixed = Client::Data::Models::SkinSlotOf(read.meshes[index].textureName);
            slots.push_back(TextureSlot{fixed.value_or(static_cast<std::uint16_t>(0x700 + index))});
        }
        m_slots.emplace(model, std::move(slots));
        m_skeletons.emplace(model, std::move(skeleton).Value());
        m_models.emplace(model, std::move(read));
        return true;
    }

    std::map<std::uint16_t, Model> m_models;
    std::map<std::uint16_t, Skeleton> m_skeletons;
    std::map<std::uint16_t, std::vector<TextureSlot>> m_slots;
};

struct ItemDrawCase
{
    const char* name = "";
    std::uint16_t model = ArmorMale17;
    std::uint8_t level = 0;
    bool excellent = false;
    bool ancient = false;
    std::uint8_t characterClass = 0;
    std::uint8_t detail = 4;
    bool outlined = false;
    float alpha = 1.0f;
    std::int64_t clock = TraceClock;
};

enum class Aspect : std::uint8_t
{
    Same,
    Count,
    State,
    Position,
    Uv,
    Color,
    Random,
};

void PrintTo(const ItemDrawCase& drawn, std::ostream* out)
{
    *out << drawn.name;
}

std::ostream& operator<<(std::ostream& out, Aspect aspect)
{
    constexpr std::array<const char*, 7> Names{"same", "count", "state", "position", "uv", "color", "random"};
    return out << Names[static_cast<std::size_t>(aspect)];
}

struct Drawn
{
    ModelBatch batch;
    std::uint32_t random = 0;
};

struct Found
{
    Aspect aspect = Aspect::Same;
    std::size_t vertex = 0;
};

constexpr float PositionError = 0.001f;
constexpr float UvError = 0.0001f;
constexpr float ColorError = 0.0001f;

std::vector<ModelDrawState> StatePerVertex(const ModelBatch& batch)
{
    std::vector<ModelDrawState> states(batch.Vertices().size());
    for (const ModelDrawCommand& command : batch.Commands())
    {
        for (std::size_t k = 0; k < command.vertexCount; ++k)
            states[command.firstVertex + k] = command.state;
    }
    return states;
}

bool Near(float a, float b, float error)
{
    return std::fabs(a - b) <= error;
}

// With `colors` false, only the triangles and their UVs, as the GL trace golden compares them.
Found FirstDifference(const Drawn& first, const Drawn& full, bool colors = true)
{
    const auto a = first.batch.Vertices();
    const auto b = full.batch.Vertices();
    const auto statesA = StatePerVertex(first.batch);
    const auto statesB = StatePerVertex(full.batch);
    for (std::size_t k = 0; k < std::min(a.size(), b.size()); ++k)
    {
        if (statesA[k].texture != statesB[k].texture || statesA[k].blend != statesB[k].blend)
            return {Aspect::State, k};
        const ModelVertex& x = a[k];
        const ModelVertex& y = b[k];
        for (int axis = 0; axis < 3; ++axis)
        {
            if (!Near(x.position[axis], y.position[axis], PositionError))
                return {Aspect::Position, k};
        }
        if (!Near(x.uv.x, y.uv.x, UvError) || !Near(x.uv.y, y.uv.y, UvError))
            return {Aspect::Uv, k};
        if (colors &&
            (!Near(x.color.red, y.color.red, ColorError) || !Near(x.color.green, y.color.green, ColorError) ||
             !Near(x.color.blue, y.color.blue, ColorError) || !Near(x.color.alpha, y.color.alpha, ColorError)))
            return {Aspect::Color, k};
    }
    if (a.size() != b.size())
        return {Aspect::Count, std::min(a.size(), b.size())};
    if (first.random != full.random)
        return {Aspect::Random, 0};
    return {};
}

DrawnCharacter CharacterOf(const ItemDrawCase& drawn)
{
    DrawnCharacter character;
    CharacterAppearance appearance;
    appearance.characterClass = drawn.characterClass;
    appearance.bodyParts[static_cast<std::size_t>(BodyPart::Armor)] =
        WornItem{drawn.model, drawn.level, drawn.excellent, drawn.ancient};
    character.appearance = appearance;
    character.object = Client::Models::ObjectTransform{{12880.0f, 15046.0f, 163.0f}, {0.0f, 0.0f, 100.0f}, 0.9f, 0.0f};
    character.alpha = drawn.alpha;
    character.outlined = drawn.outlined;
    return character;
}

Client::Render::Pass3D TestPass()
{
    return Client::Render::MakePass3D(Client::Core::PixelSize{1024, 768}, Client::Camera::WorldViewport,
                                      Client::Camera::SelectionCamera());
}

// The item globals of one draw at `drawn`'s clock: the CRT, the pulses (0x7d36ba8 and 0x6c9de4), the ancient choices
// and the options' detail.
struct ItemFrame
{
    explicit ItemFrame(const ItemDrawCase& drawn)
    {
        const auto worldClock = static_cast<float>(drawn.clock);
        Client::Actors::Drawing::UpdateGameItemGlowPulse(render, worldClock);
        special.flags = 2;
        special.worldClock = worldClock;
        special.random = &random;
        special.pulse = &render.specialPulse;
        context.special = &special;
        context.glowPulse = render.glowPulse;
        context.selections = &render.selections;
        context.glowDetail = drawn.detail;
    }
    ItemFrame(const ItemFrame&) = delete;
    ItemFrame& operator=(const ItemFrame&) = delete;
    ItemFrame(ItemFrame&&) = delete;
    ItemFrame& operator=(ItemFrame&&) = delete;
    ~ItemFrame() = default;

    CrtRandom random;
    Client::Actors::Drawing::GameItemRenderState render;
    ItemSpecialDrawContext special;
    ItemDrawContext context;
};

// A player as 0x511290 leaves the fields 0x60cf70 reads, wearing only `appearance`'s parts.
Client::Kernel::ActorState PlayerWearing(const CharacterAppearance& appearance)
{
    Client::Kernel::ActorState actor;
    actor.type = Client::Tables::PlayerSkeletonModel;
    actor.characterClass = appearance.characterClass;
    actor.byte88 = 1;
    actor.dword58 = -1;
    actor.dword64 = -1;
    actor.float94 = 1.2f;
    actor.byteE8 = 1;
    actor.blendMeshLight = 1.0f;
    actor.head = Client::Kernel::NoItemModel;
    for (std::size_t k = 0; k < appearance.bodyParts.size(); ++k)
    {
        const WornItem& worn = appearance.bodyParts[k];
        actor.body[k] = {.model = worn.model == 0 ? Client::Kernel::NoItemModel : worn.model,
                         .level = worn.level,
                         .flags1b = worn.excellent ? std::uint8_t{1} : std::uint8_t{0},
                         .flags1c = worn.ancient ? std::uint8_t{1} : std::uint8_t{0}};
    }
    return actor;
}

// What a player draws for `character`'s parts at `clock`: DrawPlayerParts with the CRT and the item globals of `frame`.
Drawn DrawPlayer(const PartModels& models, const DrawnCharacter& character, std::int64_t clock, ItemFrame& frame)
{
    Drawn result;
    result.batch.Begin(TestPass());
    Client::Kernel::ActorState actor = PlayerWearing(character.appearance);
    const auto done = Client::Actors::Drawing::DrawPlayerParts(result.batch, models, character, actor,
                                                               std::chrono::milliseconds{clock}, frame.context);
    EXPECT_TRUE(done.HasValue()) << (done.HasValue() ? std::string{} : done.Error());
    result.random = frame.random.State();
    return result;
}

// What the worn parts draw (DrawWornParts) does for one armor, with the outline of a player (+0x88 in 1, +0x94 in
// 1.2) and its per-vertex light (+0xe8 in 1).
Drawn DrawFull(const PartModels& models, const ItemDrawCase& drawn)
{
    Drawn result;
    result.batch.Begin(TestPass());
    const DrawnCharacter character = CharacterOf(drawn);
    const auto body = Client::Actors::Drawing::PoseCharacterBody(models, character);
    const Client::Core::Duration clock = std::chrono::milliseconds{drawn.clock};
    constexpr float PlayerOutlineScale = 1.2f;
    const auto inner = static_cast<float>(static_cast<double>(PlayerOutlineScale) -
                                          static_cast<double>(std::bit_cast<float>(0x3ca3d70au)));
    const std::array<ObjectOutlinePass, 2> passes{
        {{PlayerOutlineScale,
          Client::Render::Color{std::bit_cast<float>(0x3dcccccdu), std::bit_cast<float>(0x3cf5c28fu), 0.0f, 1.0f}},
         {inner,
          Client::Render::Color{std::bit_cast<float>(0x3f333333u), std::bit_cast<float>(0x3e4ccccdu), 0.0f, 1.0f}}}};
    float blendMeshLight = 1.0f;
    ItemPartOwner owner;
    owner.transform = character.object;
    owner.bones = body;
    owner.light = character.light;
    owner.alpha = character.alpha;
    owner.blendMeshLight = &blendMeshLight;
    owner.vertexLight = true;
    if (drawn.outlined)
        owner.outline = passes;
    WornParts parts{};
    parts[ArmorPart] = ItemPart{.model = drawn.model,
                                .level = drawn.level,
                                .excellent = drawn.excellent ? std::uint8_t{1} : std::uint8_t{0},
                                .ancient = drawn.ancient ? std::uint8_t{1} : std::uint8_t{0}};
    ItemFrame frame(drawn);
    const auto done = Client::Actors::Drawing::DrawWornParts(result.batch, models, owner, parts, drawn.characterClass,
                                                             clock, frame.context, {});
    EXPECT_TRUE(done.HasValue()) << (done.HasValue() ? std::string{} : done.Error());
    result.random = frame.random.State();
    return result;
}

class ItemDrawEquivalence : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<ItemDrawCase>
{
};

TEST_P(ItemDrawEquivalence, APlayerDrawsItsPartAsTheFullPort)
{
    const ItemDrawCase& drawn = GetParam();
    PartModels models;
    ASSERT_TRUE(models.Load(m_dataRoot, drawn.model));
    ItemFrame frame(drawn);
    const Drawn player = DrawPlayer(models, CharacterOf(drawn), drawn.clock, frame);
    const Drawn full = DrawFull(models, drawn);
    const Found found = FirstDifference(player, full);
    EXPECT_EQ(found.aspect, Aspect::Same) << "first difference at vertex " << found.vertex << " of "
                                          << player.batch.Vertices().size() << " and " << full.batch.Vertices().size();
}

class TracedCharacterParts : public Client::Tests::GoldenDataTest
{
};

// The selection trace's character (GoldenCharacterDrawing): the Male17 parts at level 13 and the pants 02, at the five
// swaps' clocks and body frames. A player draws the triangles and the UVs the first port drew there, which the trace
// golden checks against the original's GL; only the colors move (the per-vertex light of +0xe8).
TEST_F(TracedCharacterParts, KeepTheTrianglesAndTheUVsOfTheFirstPort)
{
    constexpr std::array<std::uint16_t, 5> Parts{0x1012 + 16, 0x1212 + 16, 0x1412 + 1, 0x1612 + 16, 0x1812 + 16};
    constexpr std::array<float, 5> BodyFrames{1.740f, 3.320f, 4.900f, 6.740f, 1.580f};
    constexpr std::array<std::int64_t, 5> Clocks{26437420, 26438716, 26440046, 26441452, 26442812};
    constexpr std::uint8_t TracedLevel = 13;
    constexpr std::uint8_t TracedAction = 3;
    PartModels models;
    for (const std::uint16_t model : Parts)
        ASSERT_TRUE(models.Load(m_dataRoot, model));
    const int keys = models.SkeletonOf(Client::Tables::PlayerSkeletonModelId)->actions[TracedAction].keyCount;
    for (std::size_t f = 0; f < Clocks.size(); ++f)
    {
        SCOPED_TRACE(f);
        DrawnCharacter character;
        character.appearance.bodyParts = {WornItem{Parts[0], TracedLevel}, WornItem{Parts[1], TracedLevel},
                                          WornItem{Parts[2], 0}, WornItem{Parts[3], TracedLevel},
                                          WornItem{Parts[4], TracedLevel}};
        character.body = {TracedAction, std::fmod(BodyFrames[f] + 1.0f, static_cast<float>(keys)), TracedAction,
                          static_cast<std::int16_t>(std::floor(BodyFrames[f]))};
        character.object =
            Client::Models::ObjectTransform{{12880.0f, 15046.0f, 163.0f}, {0.0f, 0.0f, 100.0f}, 0.9f, 0.0f};
        Drawn first;
        first.batch.Begin(TestPass());
        Client::Actors::Drawing::DrawCharacter(first.batch, models, character, std::chrono::milliseconds{Clocks[f]},
                                               Client::Actors::Drawing::CharacterDrawPass::Parts);
        first.random = CrtRandom{}.State();
        ItemFrame frame(ItemDrawCase{.clock = Clocks[f]});
        const Drawn player = DrawPlayer(models, character, Clocks[f], frame);

        const Found found = FirstDifference(first, player, false);

        ASSERT_FALSE(player.batch.Vertices().empty());
        EXPECT_EQ(found.aspect, Aspect::Same) << "first difference at vertex " << found.vertex;
    }
}

INSTANTIATE_TEST_SUITE_P(
    WornArmor, ItemDrawEquivalence,
    ::testing::Values(ItemDrawCase{.name = "Level0"}, ItemDrawCase{.name = "Level1", .level = 1},
                      ItemDrawCase{.name = "Level2", .level = 2}, ItemDrawCase{.name = "Level3", .level = 3},
                      ItemDrawCase{.name = "Level4", .level = 4}, ItemDrawCase{.name = "Level5", .level = 5},
                      ItemDrawCase{.name = "Level6", .level = 6}, ItemDrawCase{.name = "Level7", .level = 7},
                      ItemDrawCase{.name = "Level8", .level = 8}, ItemDrawCase{.name = "Level9", .level = 9},
                      ItemDrawCase{.name = "Level10", .level = 10}, ItemDrawCase{.name = "Level11", .level = 11},
                      ItemDrawCase{.name = "Level12", .level = 12}, ItemDrawCase{.name = "Level13", .level = 13},
                      ItemDrawCase{.name = "Level14", .level = 14}, ItemDrawCase{.name = "Level15", .level = 15},
                      ItemDrawCase{.name = "Level13OddClock", .level = 13, .clock = TraceClock + 1},
                      ItemDrawCase{.name = "Level13ExcellentDetail0", .level = 13, .excellent = true, .detail = 0},
                      ItemDrawCase{.name = "Level9Detail1", .level = 9, .detail = 1},
                      ItemDrawCase{.name = "Level0ExcellentDetail0", .excellent = true, .detail = 0},
                      ItemDrawCase{.name = "Level0Excellent", .excellent = true},
                      ItemDrawCase{.name = "AncientPulseAtTheFloor", .ancient = true},
                      ItemDrawCase{.name = "AncientPulseOn", .ancient = true, .clock = PulseOnClock},
                      ItemDrawCase{.name = "Level13Outlined", .level = 13, .outlined = true},
                      ItemDrawCase{.name = "Level0HalfAlpha", .alpha = 0.5f},
                      ItemDrawCase{.name = "Level0Alpha001", .alpha = 0.01f},
                      ItemDrawCase{.name = "Male10Level0", .model = ArmorMale10},
                      ItemDrawCase{.name = "ArmorChromeLevel0", .model = ArmorChrome},
                      ItemDrawCase{.name = "ClassArmorClass0", .model = ArmorClass},
                      ItemDrawCase{.name = "ClassArmorClass1", .model = ArmorClass + 1, .characterClass = 1},
                      ItemDrawCase{
                          .name = "ClassArmorSecondClass", .model = ArmorClass + 5, .characterClass = SecondClassBit}),
    [](const ::testing::TestParamInfo<ItemDrawCase>& param) { return std::string(param.param.name); });
} // namespace
