#include "Models/IModelLibrary.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Actors/Drawing/GameHanging.h"

#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Assets/PlayerSkeleton.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Models/ModelTextures.h"
#include "Tables/PlayerModels.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterAppearance.h"
#include "Kernel/PoseBuffer.h"
#include "Math/HalfLifeMath.h"
#include "Particles/Sprites.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/Pass3D.h"
#include "Render/TextureSlot.h"
#include "Camera/SceneCameras.h"

#include "support/GlTrace.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The selection's character as CharacterSelectScene draws it (DrawCharacter's shadow, its parts with
// Client::Actors::Drawing::DrawPlayerParts and what hangs) against the selection's trace (MU_CLIENT_GL_TRACE_DIR and
// MU_CLIENT_GOLDEN_DIR): the trace's character (the Male17 parts of level 13, pants 02, Sword17 of level 13 in the
// right hand and Helper02) in the five swaps, with their frames, their clocks and their place (06). Each block the
// original sent to GL for that character (each mesh and each glow pass) must be in MuRet's batch as a stretch of
// consecutive triangles, with the same positions and UVs, and the batch has nothing else: one to one.
namespace
{
using Client::Actors::Drawing::CharacterDrawPass;
using Client::Actors::Drawing::DrawCharacter;
using Client::Actors::Drawing::DrawnCharacter;
using Client::Assets::MakePlayerSkeleton;
using Client::Camera::SelectionCamera;
using Client::Camera::WorldViewport;
using Client::Core::PixelSize;
using Client::Data::Models::LoadModelFile;
using Client::Data::Models::Model;
using Client::Data::Models::ModelFile;
using Client::Kernel::CharacterAppearance;
using Client::Kernel::WornItem;
using Client::Models::AnimationState;
using Client::Models::IModelLibrary;
using Client::Models::MakeSkeleton;
using Client::Models::ObjectTransform;
using Client::Models::Skeleton;
using Client::Render::MakePass3D;
using Client::Render::ModelBatch;
using Client::Render::ModelVertex;
using Client::Render::TextureSlot;
using Client::Tables::ItemModelFiles;
using Client::Tables::PlayerModelFiles;
using Client::Tests::GlTrace;
using Client::Tests::GlTraceBlock;
using Client::Tests::ReadGlTrace;

constexpr std::string_view SelectionTrace = "character-selection-Frame_003207.txt";

// The trace's character (06 § «El personaje, vértice a vértice»): the parts, their level and what it carries.
constexpr std::uint16_t HelmMale17 = 0x1012 + 16;
constexpr std::uint16_t ArmorMale17 = 0x1212 + 16;
constexpr std::uint16_t PantMale02 = 0x1412 + 1;
constexpr std::uint16_t GloveMale17 = 0x1612 + 16;
constexpr std::uint16_t BootMale17 = 0x1812 + 16;
constexpr std::uint16_t Sword17 = 0x212 + 16;
constexpr std::uint16_t Helper02 = 0x1c13;
constexpr std::uint8_t TracedLevel = 13;

// The frames of the body and of the pet and the clock of each swap (06).
constexpr std::array<float, 5> BodyFrames = {1.740f, 3.320f, 4.900f, 6.740f, 1.580f};
constexpr std::array<float, 5> PetFrames = {1.5f, 2.0f, 2.5f, 3.0f, 3.5f};
constexpr std::array<std::int64_t, 5> Clocks = {26437420, 26438716, 26440046, 26441452, 26442812};

// How far a vertex and a UV may differ from the trace's (like the other goldens).
constexpr float MaxError = 0.005f;
constexpr float MaxUvError = 0.001f;

// The character's models, loaded from the Data folder without their textures.
class TracedModels final : public IModelLibrary
{
public:
    [[nodiscard]] bool Load(const std::filesystem::path& dataRoot)
    {
        for (const std::uint16_t model : {std::uint16_t{0x20a}, std::uint16_t{0x20b}, HelmMale17, ArmorMale17,
                                          PantMale02, GloveMale17, BootMale17, Sword17, Helper02})
        {
            const std::optional<ModelFile> file = FileOf(model);
            if (!file)
            {
                ADD_FAILURE() << "ninguna tabla tiene el modelo " << model;
                return false;
            }
            auto loaded = LoadModelFile(dataRoot, *file);
            if (!loaded.HasValue())
            {
                ADD_FAILURE() << "no cargó el modelo " << model;
                return false;
            }
            Model read = std::move(loaded).Value();
            auto skeleton = model == 0x20a ? MakePlayerSkeleton(read) : MakeSkeleton(read);
            if (!skeleton.HasValue())
            {
                ADD_FAILURE() << "el esqueleto del modelo " << model;
                return false;
            }
            m_skeletons.emplace(model, std::move(skeleton).Value());
            m_models.emplace(model, std::move(read));
        }
        return true;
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

    [[nodiscard]] std::span<const TextureSlot> MeshTextures(Client::Models::ModelId /*model*/) const override
    {
        return {};
    }

private:
    static std::optional<ModelFile> FileOf(std::uint16_t model)
    {
        for (const std::span<const ModelFile> table : {PlayerModelFiles(), ItemModelFiles()})
        {
            for (const ModelFile& file : table)
            {
                if (file.model == model)
                {
                    return file;
                }
            }
        }
        return std::nullopt;
    }

    std::map<std::uint16_t, Model> m_models;
    std::map<std::uint16_t, Skeleton> m_skeletons;
};

CharacterAppearance TracedAppearance()
{
    CharacterAppearance appearance;
    appearance.bodyParts = {WornItem{HelmMale17, TracedLevel}, WornItem{ArmorMale17, TracedLevel},
                            WornItem{PantMale02, 0}, WornItem{GloveMale17, TracedLevel},
                            WornItem{BootMale17, TracedLevel}};
    appearance.rightHand = WornItem{Sword17, TracedLevel};
    appearance.pet = Helper02;
    appearance.scale = 0.9f;
    return appearance;
}

// The trace's character as 0x511290 leaves the fields 0x60cf70 reads, wearing TracedAppearance's parts.
Client::Kernel::ActorState TracedActor()
{
    Client::Kernel::ActorState actor;
    actor.type = 0x20a;
    actor.byte88 = 1;
    actor.dword58 = -1;
    actor.dword64 = -1;
    actor.float94 = 1.2f;
    actor.byteE8 = 1;
    actor.blendMeshLight = 1.0f;
    actor.head = Client::Kernel::NoItemModel;
    const CharacterAppearance appearance = TracedAppearance();
    for (std::size_t k = 0; k < appearance.bodyParts.size(); ++k)
    {
        actor.body[k].model = appearance.bodyParts[k].model;
        actor.body[k].level = appearance.bodyParts[k].level;
    }
    actor.word376 = Client::Kernel::NoItemModel;
    actor.hands[0] = {.model = appearance.rightHand->model, .level = appearance.rightHand->level, .bone = 0x21};
    actor.hands[1] = {.model = Client::Kernel::NoItemModel, .bone = 0x2a};
    actor.wings.model = Client::Kernel::NoItemModel;
    actor.pet.model = *appearance.pet;
    return actor;
}

// As the original stores it: the table's frame plus 1, modulo the keys, and its integer part as the previous one.
AnimationState StateAt(std::uint8_t action, float frame, int keyCount)
{
    return {action, std::fmod(frame + 1.0f, static_cast<float>(keyCount)), action,
            static_cast<std::int16_t>(std::floor(frame))};
}

// Whether the batch's vertices from `start` are the block's, in order. The UVs are compared only in what goes with a
// texture: a block without glTexCoord (the shadow, 0x4eff40) carries in the trace the last one that was left.
bool SameRun(std::span<const ModelVertex> vertices, const std::vector<bool>& textured, std::size_t start,
             const GlTraceBlock& block)
{
    if (start + block.vertices.size() > vertices.size())
    {
        return false;
    }
    for (std::size_t k = 0; k < block.vertices.size(); ++k)
    {
        const ModelVertex& mine = vertices[start + k];
        if (glm::distance(mine.position, block.vertices[k].position) > MaxError)
        {
            return false;
        }
        if (textured[start + k] && (std::fabs(mine.uv.x - block.vertices[k].texCoord.x) > MaxUvError ||
                                    std::fabs(mine.uv.y - block.vertices[k].texCoord.y) > MaxUvError))
        {
            return false;
        }
    }
    return true;
}

// Whether each vertex of the batch goes in a textured stretch.
std::vector<bool> TexturedVertices(const ModelBatch& batch)
{
    std::vector<bool> textured(batch.Vertices().size(), false);
    for (const Client::Render::ModelDrawCommand& command : batch.Commands())
    {
        std::fill_n(textured.begin() + static_cast<std::ptrdiff_t>(command.firstVertex),
                    static_cast<std::ptrdiff_t>(command.vertexCount), command.state.texture.has_value());
    }
    return textured;
}

class GoldenCharacterDrawing : public Client::Tests::GoldenAndGlTraceTest
{
};

TEST_F(GoldenCharacterDrawing, MatchesTheCharacterOfTheSelection)
{
    const auto path = TraceFile(SelectionTrace);
    ASSERT_TRUE(path.has_value());
    auto read = ReadGlTrace(*path);
    ASSERT_TRUE(read.HasValue()) << read.Error();
    const GlTrace trace = std::move(read).Value();
    TracedModels models;
    ASSERT_TRUE(models.Load(m_dataRoot));
    const int bodyKeys = models.SkeletonOf(Client::Models::ModelId{0x20a})->actions[3].keyCount;
    const int petKeys = models.SkeletonOf(Client::Models::ModelId{Helper02})->actions[0].keyCount;
    ASSERT_EQ(trace.frames.size(), BodyFrames.size());
    // What the trace sends per frame: four blocks per visible mesh of the Male17 and of the sword (the base and the
    // three passes of level 13) and one per mesh of the pants and of the pet. And the shadow (0x20b), one block, before
    // the parts.
    std::size_t expectedBlocks = 1;
    for (const auto& [model, perMesh] :
         {std::pair{HelmMale17, 4}, std::pair{ArmorMale17, 4}, std::pair{PantMale02, 1}, std::pair{GloveMale17, 4},
          std::pair{BootMale17, 4}, std::pair{Sword17, 4}, std::pair{Helper02, 1}})
    {
        for (const auto& mesh : models.Find(Client::Models::ModelId{model})->meshes)
        {
            const bool hidden = Client::Data::Models::SkinSlotOf(mesh.textureName) ==
                                std::optional<std::uint16_t>{Client::Data::Models::HiddenTextureSlot};
            expectedBlocks += hidden ? 0u : static_cast<std::size_t>(perMesh);
        }
    }

    for (std::size_t f = 0; f < BodyFrames.size(); ++f)
    {
        DrawnCharacter character;
        character.appearance = TracedAppearance();
        character.body = StateAt(3, BodyFrames[f], bodyKeys);
        character.pet = StateAt(0, PetFrames[f], petKeys);
        character.object = ObjectTransform{{12880.0f, 15046.0f, 163.0f}, {0.0f, 0.0f, 100.0f}, 0.9f, 0.0f};
        ModelBatch batch;
        batch.Begin(MakePass3D(PixelSize{1024, 768}, WorldViewport, SelectionCamera()));

        const std::chrono::milliseconds clock{Clocks[f]};
        Client::Kernel::ActorState actor = TracedActor();
        Client::Crt::CrtRandom random;
        Client::Actors::Drawing::GameItemRenderState render;
        Client::Actors::Drawing::UpdateGameItemGlowPulse(render, static_cast<float>(Clocks[f]));
        Client::Actors::Drawing::ItemSpecialDrawContext special;
        special.worldClock = static_cast<float>(Clocks[f]);
        special.random = &random;
        special.pulse = &render.specialPulse;
        Client::Actors::Drawing::ItemDrawContext context;
        context.special = &special;
        context.glowPulse = render.glowPulse;
        context.selections = &render.selections;

        DrawCharacter(batch, models, character, clock, CharacterDrawPass::Shadow);
        const auto parts = Client::Actors::Drawing::DrawPlayerParts(batch, models, character, actor, clock, context);
        ASSERT_TRUE(parts.HasValue()) << parts.Error();
        // What hangs as the tail draws it between original frames: the sword and Helper02 at the trace's frames.
        actor.position = character.object.position;
        actor.scale = character.object.scale;
        actor.alpha = character.alpha;
        actor.drawnLight = character.light;
        actor.pet.animation = character.pet;
        const std::vector<Client::Math::BoneTransform> body =
            Client::Actors::Drawing::PoseCharacterBody(models, character);
        Client::Kernel::PoseBuffer carry;
        Client::Particles::FrameSprites sprites;
        const Client::Actors::Drawing::GameHangingPass pass{.batch = batch,
                                                            .models = models,
                                                            .body = body,
                                                            .random = random,
                                                            .carry = &carry,
                                                            .sprites = &sprites,
                                                            .itemContext = &context,
                                                            .frameClock = clock,
                                                            .worldClock = static_cast<float>(Clocks[f]),
                                                            .originalFrame = false};
        const auto hung = Client::Actors::Drawing::DrawGameHanging(actor, pass);
        ASSERT_TRUE(hung.HasValue()) << hung.Error();

        const std::span<const ModelVertex> vertices = batch.Vertices();
        ASSERT_FALSE(vertices.empty());
        const std::vector<bool> textured = TexturedVertices(batch);
        std::vector<bool> covered(vertices.size(), false);
        std::size_t blocks = 0;
        // Where each block of the trace starts in the batch, in the trace's order.
        std::vector<std::size_t> starts;
        for (const GlTraceBlock& block : trace.frames[f].blocks)
        {
            if (block.mode != "GL_TRIANGLES" || block.vertices.empty())
            {
                continue;
            }
            for (std::size_t start = 0; start + block.vertices.size() <= vertices.size(); start += 3)
            {
                if (!covered[start] && SameRun(vertices, textured, start, block))
                {
                    std::fill(covered.begin() + static_cast<std::ptrdiff_t>(start),
                              covered.begin() + static_cast<std::ptrdiff_t>(start + block.vertices.size()), true);
                    ++blocks;
                    starts.push_back(start);
                    break;
                }
            }
        }
        const auto uncovered = static_cast<std::size_t>(std::count(covered.begin(), covered.end(), false));
        EXPECT_EQ(uncovered, 0u) << "frame " << f << ": vértices del lote que no son de ningún bloque de la traza";
        EXPECT_EQ(blocks, expectedBlocks) << "frame " << f;
        // And in the original's order: what is additive does not write the depth, so the order shows.
        const auto unordered = std::ranges::is_sorted_until(starts);
        EXPECT_EQ(unordered, starts.end())
            << "frame " << f << ": el bloque " << (unordered - starts.begin()) << " de la traza va antes en el lote";
        RecordProperty("blocks" + std::to_string(f), static_cast<int>(blocks));
    }
}
} // namespace
