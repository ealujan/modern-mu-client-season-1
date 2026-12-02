#include "Actors/Drawing/ItemDrawing.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterClass.h"
#include "Maps/MapId.h"
#include "Math/HalfLifeMath.h"
#include "Math/X87.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteVertex.h"
#include "Tables/PlayerModels.h"
#include "Models/ObjectState.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Skinning.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/PartCloth.h"
#include "Data/Models/Model.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Models/MeshTraits.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Models/TextureMetadata.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Client::Actors::Drawing
{
namespace
{
constexpr float DrawnAlpha = std::bit_cast<float>(0x3c23d70au); // 0.01f (0x6b88d4)
constexpr std::uint16_t KalimaGate = 0xc5;
constexpr std::uint32_t RiderFlag = 0x4000;
constexpr std::size_t HelmPart = 1;
constexpr Kernel::CharacterClass MaskedClass = Kernel::CharacterClass::DarkLord;
// The records of 0x5769ad8 that 0x60dbe0 zeroes (0x60dc75).
constexpr std::int32_t ZeroedModelRecords = 0x449d;
constexpr std::uint8_t NpcKind = 4;
constexpr float OuterSpan = std::bit_cast<float>(0x3dcccccdu);   // 0.1 (0x6b87b8)
constexpr float OutlineStep = std::bit_cast<float>(0x3d23d70au); // 0.04 (0x6b8aec)
constexpr float InnerStep = std::bit_cast<float>(0x3ca3d70au);   // 0.02 (0x6b8b90)
// The last two arguments of 0x60cf70 at 0x50d4e0: the mode (1 under the mouse) and 2.
constexpr std::uint32_t OutlinedMode = 1;
constexpr std::uint32_t PartFlags = 2;

Core::Unexpected<std::string> Cut(const char* address, const char* what, std::uint16_t type)
{
    return Core::Unexpected(std::format("{}: {} (type {:#x}) is not ported", address, what, type));
}

// 0x60cf9f..0x60cfc1
std::uint16_t LeveledModelOf(std::uint16_t model, std::uint8_t level)
{
    constexpr std::uint16_t LeveledModel = 0x1e1e;
    if (model == LeveledModel && level == 0)
        return 0x223a;
    if (model == LeveledModel && level == 2)
        return 0x223b;
    return model;
}

// 0x50d44b..0x50d46d: sin([0x5767b88] · 0.001f) · 0.1f + 0.7f in the x87, stored as a float.
Core::Expected<float, std::string> MaskedClassLight(const ItemDrawContext& context)
{
    if (context.special == nullptr || !context.special->worldClock)
        return Core::Unexpected(std::string("0x50d44b: the class 4 helm needs the world clock (0x5767b88)"));
    const auto sine = Math::Detail::SineProductPC53(
        static_cast<double>(*context.special->worldClock) * static_cast<double>(0.001f), 0.1f);
    if (!sine)
        return Core::Unexpected(
            std::format("0x50d45f: FSIN outside its domain with the world clock {}", *context.special->worldClock));
    return static_cast<float>(*sine + static_cast<double>(0.7f));
}
// What a part draw reads of the models: the record that 0x4561d0 wrote (PartCloth::ModelOf) in place of `model`'s,
// and the rest from `models`.
class WrittenRecord final : public Models::IModelLibrary
{
public:
    WrittenRecord(const Models::IModelLibrary& models, std::uint16_t model, const Data::Models::Model* written)
        : m_models(models), m_model(model), m_written(written)
    {
    }

    [[nodiscard]] const Data::Models::Model* Find(Models::ModelId model) const override
    {
        return m_written != nullptr && model.Value() == m_model ? m_written : m_models.Find(model);
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Models::ModelId model) const override
    {
        return m_models.SkeletonOf(model);
    }
    [[nodiscard]] std::span<const Render::TextureSlot> MeshTextures(Models::ModelId model) const override
    {
        return m_models.MeshTextures(model);
    }
    [[nodiscard]] std::span<const Models::MeshTraits> MeshTraitsOf(Models::ModelId model) const override
    {
        return m_models.MeshTraitsOf(model);
    }
    [[nodiscard]] std::optional<Models::TextureMetadata> TextureMetadataOf(std::uint32_t selector) const override
    {
        return m_models.TextureMetadataOf(selector);
    }
    [[nodiscard]] std::optional<Render::TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        return m_models.TextureSlotOf(selector);
    }
    [[nodiscard]] std::optional<glm::vec2> TextureSize(Render::TextureSlot slot) const override
    {
        return m_models.TextureSize(slot);
    }

private:
    const Models::IModelLibrary& m_models;
    std::uint16_t m_model;
    const Data::Models::Model* m_written;
};

// 0x60d18b..0x60d425, between 0x4ebc80 and 0x60b3d0: in an original frame, one frame of the part's cloth; between
// frames, the cloth as it was left.
Core::Expected<PartClothFrame, std::string> WearTheCloth(PartCloth& cloth, const Models::IModelLibrary& models,
                                                         std::uint16_t model, std::span<Models::SkinnedMesh> meshes,
                                                         const ItemPartOwner& owner, const ItemDrawContext& context)
{
    const Models::ClothBody body{.bones = owner.bones,
                                 .angles = owner.transform.angles,
                                 .scale = owner.transform.scale,
                                 .position = owner.transform.position};
    if (!context.originalFrame)
        return cloth.DrawCurrent(meshes, body);
    // 0x60d34a: mesh 2's texture in the record's table, 0x1428's.
    constexpr std::size_t GridMesh = 2;
    const std::span<const Render::TextureSlot> textures = models.MeshTextures(Models::ModelId{model});
    const Render::TextureSlot texture = GridMesh < textures.size() ? textures[GridMesh] : Render::TextureSlot{0};
    return cloth.Frame(model, *models.Find(Models::ModelId{model}), texture, meshes, body, *owner.clothWorld,
                       static_cast<std::uint8_t>(context.map));
}
} // namespace

Core::Expected<void, std::string> DrawItemPart(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                               const ItemPartOwner& owner, const ItemPart& part,
                                               Core::Duration frameClock, const ItemDrawContext& context,
                                               const std::function<void(const glm::vec3&)>& onPartBox)
{
    if (!(owner.alpha > DrawnAlpha))
        return {};
    const auto level = static_cast<std::uint8_t>(part.level & 15);
    const std::uint16_t model = LeveledModelOf(part.model, level);
    if (models.Find(Models::ModelId{model}) == nullptr)
    {
        if (onPartBox)
            onPartBox(owner.transform.position);
        return {};
    }
    DrawnObject object;
    object.model = model;
    object.transform = owner.transform;
    object.state = Models::ObjectState{
        .blendMesh = owner.blendMesh,
        .light = owner.blendMeshLight != nullptr ? *owner.blendMeshLight : 1.0f,
        .uv = owner.uv,
        .hiddenMesh = owner.hiddenMesh,
    };
    object.color = owner.light;
    object.alpha = owner.alpha;
    object.vertexLight = owner.vertexLight;
    object.stateFlags = owner.stateFlags;
    object.skin = part.skin;
    // 0x60d18b: the callers without the part's record pass NULL and skip its cloth.
    PartCloth* cloth = part.record && owner.cloths != nullptr && owner.clothWorld != nullptr
                           ? &owner.cloths->PartAt(*part.record)
                           : nullptr;
    const WrittenRecord before(models, model, cloth != nullptr ? cloth->ModelOf(model) : nullptr);
    if (!owner.outline.empty() && (owner.stateFlags & RiderFlag) == 0)
    {
        if (owner.type == KalimaGate && owner.hiddenMesh != Models::NoHiddenMesh)
            return Cut("0x60ce4e", "the +0x58 texture of the outline of a part of the 0xc5", owner.type);
        if (owner.type == KalimaGate)
            DrawObjectOutlineOfTheFirstMesh(batch, before, object, frameClock, owner.bones, owner.outline);
        else
            DrawObjectOutline(batch, before, object, frameClock, owner.bones, owner.outline);
    }
    object.state.hiddenMesh = Models::NoHiddenMesh;
    std::vector<Models::SkinnedMesh> meshes = SkinObjectMeshes(before, object, owner.bones, owner.boneScale);
    if (onPartBox)
        onPartBox(owner.transform.position);
    if (cloth != nullptr)
    {
        if (auto worn = WearTheCloth(*cloth, before, model, meshes, owner, context); !worn.HasValue())
            return Core::Unexpected(worn.Error());
        else if (worn.Value() == PartClothFrame::Released)
            owner.cloths->ReleaseForThePart(*part.record);
    }
    const WrittenRecord after(models, model, cloth != nullptr ? cloth->ModelOf(model) : nullptr);
    ItemDrawContext resources = context;
    ItemSpecialDrawContext special;
    if (context.special != nullptr)
    {
        special = *context.special;
        special.objectLight = owner.storedLight;
        special.publishedObject = &object;
        resources.special = &special;
    }
    resources.poseBones = [bones = owner.bones]() { return bones; };
    auto drawn =
        DrawItemFromMeshes(batch, after, object, frameClock, meshes, level, part.excellent, part.ancient, resources);
    if (owner.blendMeshLight != nullptr)
        *owner.blendMeshLight = object.state.light;
    return drawn;
}

Core::Expected<void, std::string> DrawWornParts(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                const ItemPartOwner& owner, const WornParts& parts,
                                                std::uint8_t characterClass, Core::Duration frameClock,
                                                const ItemDrawContext& context,
                                                const std::function<void(const glm::vec3&)>& onPartBox)
{
    for (std::size_t k = parts.size(); k-- > 0;)
    {
        if (!parts[k])
            continue;
        ItemPart part = *parts[k];
        const auto model = static_cast<std::int16_t>(part.model);
        if (model < 0 || model >= ZeroedModelRecords)
            return Core::Unexpected(std::format("0x50d431: part {} of type {:#x} has the model {:#x}, outside the "
                                                "records 0x60dbe0 zeroes: the original writes +0x98 and 0x60cf70 "
                                                "reads and writes outside them (P-C352)",
                                                k, owner.type, part.model));
        part.skin = SkinIndexOf(characterClass);
        if (Kernel::BaseClassOf(characterClass) == MaskedClass && k == HelmPart)
        {
            const auto light = MaskedClassLight(context);
            if (!light.HasValue())
                return Core::Unexpected(light.Error());
            if (owner.blendMeshLight != nullptr)
                *owner.blendMeshLight = light.Value();
            // 0x50d470..0x50d4a4
            if (std::ranges::find(Tables::HelmsWithMask, part.model) != Tables::HelmsWithMask.end())
                part.model = static_cast<std::uint16_t>(part.model + Tables::MaskHelmOffset);
        }
        part.record = k;
        if (auto drawn = DrawItemPart(batch, models, owner, part, frameClock, context, onPartBox); !drawn.HasValue())
            return drawn;
    }
    return {};
}

WornParts WornPartsOf(const Kernel::ActorState& actor)
{
    WornParts parts{};
    if (actor.head != Kernel::NoItemModel)
        parts[0] = ItemPart{.model = actor.head};
    for (std::size_t k = 0; k < actor.body.size(); ++k)
    {
        const Kernel::ActorItemPart& part = actor.body[k];
        if (part.model != Kernel::NoItemModel)
            parts[k + 1] =
                ItemPart{.model = part.model, .level = part.level, .excellent = part.flags1b, .ancient = part.flags1c};
    }
    return parts;
}

// In maps 18 to 23, 0.1 / scale + 1 stored as a float and 0.04 / scale + 1.02 − 0.02 on the x87.
std::array<ObjectOutlinePass, 2> PartOutlinePassesOf(const Kernel::ActorState& actor, std::int32_t map)
{
    using Math::D;
    using Math::F32;
    if (Maps::IsChaosCastle(map))
    {
        const float outer = F32(D(OuterSpan) / D(actor.scale) + 1.0);
        const double inner = D(OutlineStep) / D(actor.scale) + D(std::bit_cast<float>(0x3f828f5cu)); // 1.02 (0x6ba764)
        return {{{outer, Render::Color{OuterSpan, std::bit_cast<float>(0x3c23d70au), 0.0f, 1.0f}},
                 {F32(inner - D(InnerStep)),
                  Render::Color{std::bit_cast<float>(0x3f333333u), std::bit_cast<float>(0x3d8f5c29u), 0.0f, 1.0f}}}};
    }
    const float inner = F32(D(actor.float94) - D(InnerStep));
    if (actor.byte88 == NpcKind)
        return {
            {{actor.float94, Render::Color{std::bit_cast<float>(0x3ca3d70au), OuterSpan, 0.0f, 1.0f}},
             {inner, Render::Color{std::bit_cast<float>(0x3e23d70au), std::bit_cast<float>(0x3f333333u), 0.0f, 1.0f}}}};
    return {{{actor.float94, Render::Color{OuterSpan, std::bit_cast<float>(0x3cf5c28fu), 0.0f, 1.0f}},
             {inner, Render::Color{std::bit_cast<float>(0x3f333333u), std::bit_cast<float>(0x3e4ccccdu), 0.0f, 1.0f}}}};
}

Core::Expected<void, std::string> DrawPlayerParts(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                  const DrawnCharacter& character, Kernel::ActorState& actor,
                                                  Core::Duration frameClock, const ItemDrawContext& context)
{
    const std::vector<Math::BoneTransform> body = PoseCharacterBody(models, character);
    if (body.empty())
        return {};
    // Between original frames the parts write copies: the +0x68 of the class 4 helm stays for the boots of the next
    // original frame, not of the next draw.
    float blendMeshLight = actor.blendMeshLight;
    glm::vec3 storedLight = actor.light;
    const std::array<ObjectOutlinePass, 2> outline = PartOutlinePassesOf(actor, character.map);
    ItemPartOwner owner;
    owner.type = Tables::PlayerSkeletonModel;
    owner.transform = character.object;
    owner.bones = body;
    owner.light = character.light;
    owner.alpha = character.alpha;
    owner.hiddenMesh = static_cast<std::int16_t>(actor.dword58);
    owner.blendMesh = static_cast<std::int16_t>(actor.dword64);
    owner.blendMeshLight = context.originalFrame ? &actor.blendMeshLight : &blendMeshLight;
    owner.storedLight = context.originalFrame ? &actor.light : &storedLight;
    owner.uv = {actor.textureU, actor.textureV};
    owner.stateFlags = actor.flags78;
    owner.vertexLight = actor.byteE8 != 0;
    if (character.outlined)
        owner.outline = outline;
    owner.cloths = character.cloth;
    owner.clothWorld = character.clothWorld;
    ItemSpecialDrawContext special = context.special != nullptr ? *context.special : ItemSpecialDrawContext{};
    special.flags = PartFlags;
    special.objectFlags = character.outlined ? OutlinedMode : 0;
    ItemDrawContext resources = context;
    resources.special = &special;
    resources.map = character.map;
    resources.ownerContext = &actor;
    return DrawWornParts(batch, models, owner, WornPartsOf(actor), actor.characterClass, frameClock, resources,
                         character.onPartBox);
}
} // namespace Client::Actors::Drawing
