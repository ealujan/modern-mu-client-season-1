#include "Actors/Drawing/ItemDrawing.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/ItemState.h"
#include "Kernel/StepTime.h"
#include "Maps/MapId.h"
#include "Math/HalfLifeMath.h"
#include "Math/X87.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteVertex.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Models/ObjectState.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Skinning.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/GameItemGlowEffects.h"
#include "Actors/Drawing/GameItemGlowSpecialDrawing.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldObject.h"
#include "Models/ItemGlow.h"
#include "Models/PassColors.h"
#include "Models/Shine.h"
#include "Actors/Drawing/PartCloth.h"
#include "Actors/Drawing/SkinnedMeshDraws.h"
#include "Data/Models/Model.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Models/MeshTraits.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Models/TextureMetadata.h"
#include "Render/TextureSlot.h"
#include "Tables/ItemCode.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ratio>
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
using Kernel::NpcKind;
namespace ItemModels = Tables::ItemModels;

const Kernel::StepTime& TimeOf(const ItemDrawContext& context)
{
    return context.time != nullptr ? *context.time : Kernel::OriginalStepTime();
}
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
    constexpr auto HeartModel = static_cast<std::uint16_t>(ItemModels::Heart);
    if (model == HeartModel && level == 0)
        return static_cast<std::uint16_t>(ItemModels::Event02);
    if (model == HeartModel && level == 2)
        return static_cast<std::uint16_t>(ItemModels::Event03);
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

// 0x60d18b..0x60d425, between 0x4ebc80 and 0x60b3d0: one frame of the part's cloth.
Core::Expected<PartClothFrame, std::string> WearTheCloth(PartCloth& cloth, const Models::IModelLibrary& models,
                                                         std::uint16_t model, std::span<Models::SkinnedMesh> meshes,
                                                         const ItemPartOwner& owner, const ItemDrawContext& context)
{
    const Models::ClothBody body{.bones = owner.bones,
                                 .angles = owner.transform.angles,
                                 .scale = owner.transform.scale,
                                 .position = owner.transform.position};
    // 0x60d34a: mesh 2's texture in the record's table, 0x1428's.
    constexpr std::size_t GridMesh = 2;
    const std::span<const Render::TextureSlot> textures = models.MeshTextures(Models::ModelId{model});
    const Render::TextureSlot texture = GridMesh < textures.size() ? textures[GridMesh] : Render::TextureSlot{0};
    return cloth.Frame(model, *models.Find(Models::ModelId{model}), texture, meshes, body, *owner.clothWorld,
                       static_cast<std::uint8_t>(context.map),
                       owner.time != nullptr ? *owner.time : Kernel::OriginalStepTime());
}

// 0x60b4aa..0x60b6d5 and the three tables 0x60ccfc/0x60cd1c/0x60cd30.
int ItemLevel(Tables::ModelSlot model, int level)
{
    if ((model >= ItemModels::WingsOfElf && model <= ItemModels::WingsOfDarkness) ||
        model == ItemModels::OrbOfSummoning || model == ItemModels::CapeOfLord || model == ItemModels::MagicBox02 ||
        model == ItemModels::Beer02 || model == ItemModels::MagicBox06 || model == ItemModels::QuestItem3rd00 ||
        model == ItemModels::QuestItem3rd01 || model == ItemModels::DarkLordSleeve || model == ItemModels::Zen)
        return 0;
    if (model == ItemModels::OrbOfTwistingSlash ||
        (model >= ItemModels::OrbOfRagefulBlow && model <= ItemModels::OrbOfGreaterFortitude) ||
        (model >= ItemModels::OrbOfFireSlash && model <= ItemModels::OrbOfDeathStab) ||
        model == ItemModels::RemedyOfLove || model == ItemModels::MagicBox04)
        return 9;
    if (model == ItemModels::JewelOfChaos || model == ItemModels::JewelOfBlessPlus1 ||
        model == ItemModels::JewelOfSoulPlus1 || model == ItemModels::JewelOfBless ||
        model == ItemModels::JewelOfSoul || model == ItemModels::JewelOfLife || model == ItemModels::JewelOfCreation ||
        model == ItemModels::HornOfDinorant || model == ItemModels::TransformationRing ||
        model == ItemModels::TearOfElf || model == ItemModels::SoulShardOfWizard ||
        model == ItemModels::JewelOfGuardian || model == ItemModels::Event02 || model == ItemModels::Event03 ||
        model == ItemModels::MagicBox07 || model == ItemModels::MagicRing00 || model == ItemModels::Heart)
        return 8;
    if (model == ItemModels::DevilsEye || model == ItemModels::DevilsKey || model == ItemModels::DevilsInvitation)
        return level * 2;
    if (model == ItemModels::MagicBox08)
        return level * 2 - 15;
    if (model == ItemModels::EventBloodCastle03)
        return level - 1;
    if (model == ItemModels::RingOfLordEvent00)
        return level + 7;
    if (model == ItemModels::MagicBox05)
        return level == 13 ? 13 : 9;
    if (model == ItemModels::Bolt || model == ItemModels::Arrow)
        return level == 0 ? 0 : level * 2 + 1;
    return level;
}

void PublishItemStore(const DrawnObject& object, const ItemDrawContext& context)
{
    if (context.special && context.special->publishedObject)
        *context.special->publishedObject = object;
    if (context.modelState && object.unlitMesh)
        context.modelState->unlitMeshes[static_cast<std::int16_t>(object.model)] =
            static_cast<std::int8_t>(*object.unlitMesh);
}

Core::Expected<Core::Duration, std::string> ItemFrameClock(Core::Duration clock, const ItemDrawContext& context)
{
    if (!context.special || !context.special->worldClock)
        return clock;
    const long double nanos = static_cast<long double>(*context.special->worldClock) * 1000000;
    if (!std::isfinite(nanos) || nanos >= 0x1p63L || nanos < -0x1p63L)
        return Core::Unexpected(std::string("60b3d0: reloj fuera del perfil portable"));
    return Core::Duration(static_cast<std::int64_t>(nanos));
}

// 0x60cbff..0x60cc1c: T is the float of the world clock; without it, the frame clock. The alpha is the pulse in a float
// (FST) and the rand() is decided by the x87's pulse, unrounded (FCOMP).
Core::Expected<void, std::string> DrawItemOptionPasses(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                       const DrawnObject& base, Core::Duration frameClock,
                                                       std::span<const Models::SkinnedMesh> meshes,
                                                       const Models::ItemGlow& glow, const ItemDrawContext& context)
{
    const double milliseconds = context.special && context.special->worldClock
                                    ? static_cast<double>(*context.special->worldClock)
                                    : std::chrono::duration<double, std::milli>(frameClock).count();
    const double pulse = Models::SetPulseAt(milliseconds);
    const auto theAncientsRand = [&](const Models::GlowPass& pass) -> Core::Expected<void, std::string>
    {
        if (pass.shine != Models::ShinePass::Chrome3 || !Models::SetPulseIsOff(pulse) ||
            !TimeOf(context).DrawnFrame()) // 0x60cc29
            return {};
        if (!context.special || !context.special->random)
            return Core::Unexpected(std::string("0x60cc29: falta el CRT del brillo ancient"));
        const auto selected = context.special->random->Next() % 100;
        if (!context.selections)
            return Core::Unexpected(std::string("0x60cc36: falta el estado por modelo del brillo ancient"));
        (*context.selections)[base.model] = selected;
        return {};
    };
    return DrawItemGlowPasses(batch, models, base, frameClock, meshes, glow.passes, static_cast<float>(pulse),
                              theAncientsRand);
}

// The object's state (+0x78) that 0x60c5d1..0x60c740 and 0x60cb48..0x60cb63 look at.
constexpr std::uint32_t PoisonFlag = 0x1;
constexpr std::uint32_t IceFlag = 0x2;
constexpr std::uint32_t LockedFlag = 0x20;
constexpr std::uint32_t StillFlag = 0x1000;
constexpr std::uint32_t HiddenFlag = 0x4000;

bool Has(std::uint32_t flags, std::uint32_t flag)
{
    return (flags & flag) == flag;
}

// 0x60c5d1..0x60c73b: the model's color (+0x48..+0x50) by the state, instead of the level's: 1 for the chrome shell,
// the poison green, and cyan with the ice; the still one blue; the ice or the locked one light blue.
std::optional<glm::vec3> StateColorOf(std::uint32_t flags)
{
    constexpr float Low = std::bit_cast<float>(0x3e99999au); // 0.3f
    if (Has(flags, HiddenFlag))
        return glm::vec3(1.0f);
    if (Has(flags, PoisonFlag))
        return Has(flags, IceFlag) ? glm::vec3(Low, 1.0f, 1.0f) : glm::vec3(Low, 1.0f, 0.5f);
    if (Has(flags, StillFlag))
        return glm::vec3(0.0f, 0.0f, 1.0f);
    if (Has(flags, IceFlag) || Has(flags, LockedFlag))
        return glm::vec3(Low, 0.5f, 1.0f);
    return std::nullopt;
}

// 0x60c5d1..0x60c740, before the level's color: with 0x4000 only the chrome shell; with 0x1000 and without the poison,
// the object's skull stack again (0x60c6a5..0x60c6d0) and then 0x609640 like the other states. Without any of them,
// the level's color and 0x609640.
Core::Expected<void, std::string> DrawTheItemBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                  DrawnObject& base, const glm::vec3& light, Core::Duration frameClock,
                                                  std::span<const Models::SkinnedMesh> meshes,
                                                  const ItemSpecialDrawContext& special, const ItemDrawContext& context)
{
    if (Has(base.stateFlags, HiddenFlag))
        return DrawChromeShellBody(batch, models, base, frameClock, meshes, base.color);
    const bool drawnFrame = TimeOf(context).DrawnFrame(); // 0x60c6a5
    if (Has(base.stateFlags, StillFlag) && !Has(base.stateFlags, PoisonFlag) && drawnFrame)
    {
        if (!context.stackTheSkull)
            return Core::Unexpected(
                std::format("0x60c6d0: el {:#x} con 0x1000 no tiene quien cree su 0x628/5", base.model));
        if (auto stacked = context.stackTheSkull(light); !stacked.HasValue())
            return stacked;
    }
    return DrawSpecialItemMeshes(batch, models, base, frameClock, meshes, special);
}

// Spear10.bmd, which 0x60b3d0 draws with Effect\Chrome01 before its passes (DrawChromeFirstBody).
constexpr auto ChromeFirstObject = static_cast<std::uint16_t>(ItemModels::BillOfBalrog);

// The glow's level, capped by the detail; the Apple up to the Large Mana Potion glow at 7.
int TheGlowLevel(Tables::ModelSlot model, std::uint8_t packedLevel, std::uint8_t detail)
{
    auto level = ItemLevel(model, packedLevel);
    if (detail < Models::DefaultGlowDetail)
        level = std::min(level, 2 * static_cast<int>(detail) + 5);
    if (model >= ItemModels::Apple && model <= ItemModels::LargeManaPotion && level > 0)
        level = 7;
    return level;
}

DrawnObject WithItsUnlitMesh(const DrawnObject& object, const ItemDrawContext& context)
{
    auto base = object;
    if (context.modelState)
    {
        const auto selected = context.modelState->unlitMeshes.find(static_cast<std::int16_t>(base.model));
        if (selected != context.modelState->unlitMeshes.end())
            base.unlitMesh = selected->second;
    }
    return base;
}

// The body's color: the state's, or the glow's factor with the pulse of levels 3 to 6.
void TintTheBase(DrawnObject& base, std::uint32_t stateFlags, float baseFactor, int level, float glowPulse)
{
    if (const std::optional<glm::vec3> stateColor = StateColorOf(stateFlags))
    {
        base.color = *stateColor;
        return;
    }
    base.color *= baseFactor;
    if (level >= 3 && level <= 4)
        base.color *= glm::vec3(glowPulse, glowPulse * 0.6f, glowPulse * 0.6f);
    else if (level >= 5 && level <= 6)
        base.color *= glm::vec3(glowPulse * 0.5f, glowPulse * 0.7f, glowPulse);
}
} // namespace

Core::Expected<void, std::string> DrawItemFromMeshes(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                     const DrawnObject& object, Core::Duration frameClock,
                                                     std::span<const Models::SkinnedMesh> meshes,
                                                     std::uint8_t packedLevel, std::uint8_t excellent,
                                                     std::uint8_t ancient, const ItemDrawContext& context)
{
    const std::uint8_t detail = context.glowDetail;
    const auto clock = ItemFrameClock(frameClock, context);
    if (!clock.HasValue())
        return Core::Unexpected(clock.Error());
    frameClock = clock.Value();
    const Tables::ModelSlot model{object.model};
    const int level = TheGlowLevel(model, packedLevel, detail);
    const bool hasExcellent = (excellent & Kernel::ExcellentBits) != 0 &&
                              !(model >= ItemModels::WingsOfElf && model <= ItemModels::WingsOfDarkness) &&
                              model != ItemModels::CapeOfLord;
    const bool hasAncient = (ancient & 3) == 1 || (ancient & 3) == 2;
    const auto glow = Models::ItemGlowOf(static_cast<std::uint8_t>(std::max(0, level)), hasExcellent && detail != 0,
                                         hasAncient && detail != 0);
    auto base = WithItsUnlitMesh(object, context);
    if (!base.vertexLight)
        base.color *= 0.1f; // 0x5ffce0 before the early RETs.
    const auto early = DrawEarlyItemGlow(batch, models, base, frameClock, meshes, level, packedLevel, context);
    if (!early.HasValue() || early.Value())
    {
        PublishItemStore(base, context);
        if (!early.HasValue())
            return Core::Unexpected(early.Error());
        return {};
    }
    base.color = object.color;
    std::optional<float> storedAlpha;
    const auto prepared =
        PrepareItemGlowEffects(base, frameClock, static_cast<std::uint8_t>(std::max(0, level)), context, storedAlpha);
    if (storedAlpha && context.storedAlpha)
        *context.storedAlpha = *storedAlpha;
    if (!prepared.HasValue())
        return prepared;
    TintTheBase(base, object.stateFlags, glow.baseFactor, level, context.glowPulse);
    auto special = context.special ? *context.special : ItemSpecialDrawContext{};
    special.publishedObject = &base;
    // 0x60cb48..0x60cb63: neither the excellent nor the ancient passes with 0x20 or 0x4000.
    const bool optionsFollow = !Has(object.stateFlags, LockedFlag) && !Has(object.stateFlags, HiddenFlag);
    // The passes that draw over the body go the body's way: with any of them, Spear10's chrome first, or the chrome
    // shell of 0x4000, the body stays on the CPU with them.
    const bool passesOverTheBody = optionsFollow && !glow.passes.empty();
    if (object.model == ChromeFirstObject || Has(object.stateFlags, HiddenFlag) || passesOverTheBody)
        DropTheSkin(special.skin);
    if (object.model == ChromeFirstObject)
        DrawChromeFirstBody(batch, models, base, frameClock, meshes);
    const auto rendered = DrawTheItemBody(batch, models, base, object.color, frameClock, meshes, special, context);
    if (storedAlpha)
        base.alpha = *storedAlpha;
    PublishItemStore(base, context);
    if (!rendered.HasValue())
        return rendered;
    if (!optionsFollow)
        return {};
    return DrawItemOptionPasses(batch, models, base, frameClock, meshes, glow, context);
}

namespace
{
DrawnObject ThePartObject(const ItemPartOwner& owner, const ItemPart& part, std::uint16_t model)
{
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
    return object;
}

// 0x60d04d..0x60d14c: the outline before the part, in the mode 1 and not on a rider (0x60cd74).
Core::Expected<void, std::string> OutlineThePart(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                 const DrawnObject& object, Core::Duration frameClock,
                                                 const ItemPartOwner& owner)
{
    if (owner.outline.empty() || (owner.stateFlags & RiderFlag) != 0)
        return {};
    if (owner.type == KalimaGate && owner.hiddenMesh != Models::NoHiddenMesh)
        return Cut("0x60ce4e", "the +0x58 texture of the outline of a part of the 0xc5", owner.type);
    if (owner.type == KalimaGate)
        DrawObjectOutlineOfTheFirstMesh(batch, models, object, frameClock, owner.bones, owner.outline);
    else
        DrawObjectOutline(batch, models, object, frameClock, owner.bones, owner.outline);
    return {};
}

// The context 0x60b3d0 gets from 0x60cf70: the caller's special context with the owner's light, the object it
// publishes and the part's skin, and the owner's bones.
ItemDrawContext PartContextOf(const ItemDrawContext& context, ItemSpecialDrawContext& special,
                              const ItemPartOwner& owner, DrawnObject& object, const MeshSkin* skin)
{
    ItemDrawContext resources = context;
    if (context.special != nullptr)
    {
        special = *context.special;
        special.objectLight = owner.storedLight;
        special.publishedObject = &object;
        special.skin = skin;
        resources.special = &special;
    }
    resources.poseBones = [bones = owner.bones]() { return bones; };
    return resources;
}

// The part's meshes on the owner's pose (0x4ebc80) in `meshes`, one per mesh of `before`'s model. With `palette`, the
// part goes as skinned draws: `skin` takes its meshes and leaves them unskinned on the CPU until a pass reads them
// there.
void SkinThePart(const Models::IModelLibrary& models, const WrittenRecord& before, const DrawnObject& object,
                 const ItemPartOwner& owner, PosePalette* palette, std::vector<Models::SkinnedMesh>& meshes,
                 std::optional<MeshSkin>& skin)
{
    if (palette == nullptr)
    {
        meshes = SkinObjectMeshes(before, object, owner.bones, owner.boneScale);
        return;
    }
    meshes.resize(models.Find(Models::ModelId{object.model})->meshes.size());
    skin.emplace(models, object.model, meshes, *palette, AroundBonesRecipe(owner.transform, owner.boneScale));
    SkinObjectMeshesInto(meshes, before, object, owner.bones, owner.boneScale, &*skin);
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
    DrawnObject object = ThePartObject(owner, part, model);
    // 0x60d18b: the callers without the part's record pass NULL and skip its cloth.
    PartCloth* cloth = part.record && owner.cloths != nullptr && owner.clothWorld != nullptr
                           ? &owner.cloths->PartAt(*part.record)
                           : nullptr;
    const WrittenRecord before(models, model, cloth != nullptr ? cloth->ModelOf(model) : nullptr);
    if (auto outlined = OutlineThePart(batch, before, object, frameClock, owner); !outlined.HasValue())
        return outlined;
    object.state.hiddenMesh = Models::NoHiddenMesh;
    PosePalette ownPalette(owner.bones);
    PosePalette& palette = owner.palette != nullptr ? *owner.palette : ownPalette;
    std::vector<Models::SkinnedMesh> meshes;
    std::optional<MeshSkin> skin;
    // The part goes as skinned draws when its cloth leaves its meshes and the caller's special context takes the skin.
    const bool skinned = (cloth == nullptr || cloth->LeavesTheMeshes(model)) && context.special != nullptr;
    SkinThePart(models, before, object, owner, skinned ? &palette : nullptr, meshes, skin);
    if (onPartBox)
        onPartBox(owner.transform.position);
    PartClothFrame frame = PartClothFrame::None;
    if (cloth != nullptr)
    {
        auto worn = WearTheCloth(*cloth, before, model, meshes, owner, context);
        if (!worn.HasValue())
            return Core::Unexpected(worn.Error());
        frame = worn.Value();
        if (frame == PartClothFrame::Released)
            owner.cloths->ReleaseForThePart(*part.record);
    }
    const Data::Models::Model* written = cloth != nullptr ? cloth->ModelOf(model) : nullptr;
    const WrittenRecord after(models, model, written);
    // A cloth frame or the record a grid wrote leaves the drawn meshes other than the library's on the pose.
    if (!skin && frame == PartClothFrame::None && written == nullptr)
        skin.emplace(models, model, meshes, palette, AroundBonesRecipe(owner.transform, owner.boneScale));
    ItemSpecialDrawContext special;
    const ItemDrawContext resources = PartContextOf(context, special, owner, object, skin ? &*skin : nullptr);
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
    // The parts are skinned on one pose: one palette for all of them.
    PosePalette palette(owner.bones);
    ItemPartOwner wearer = owner;
    if (wearer.palette == nullptr)
        wearer.palette = &palette;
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
        if (auto drawn = DrawItemPart(batch, models, wearer, part, frameClock, context, onPartBox); !drawn.HasValue())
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
std::array<ObjectOutlinePass, 2> PartOutlinePassesOf(const Kernel::ActorState& actor, Maps::MapId map)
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
    if (actor.kind == NpcKind)
        return {
            {{actor.float94, Render::Color{std::bit_cast<float>(0x3ca3d70au), OuterSpan, 0.0f, 1.0f}},
             {inner, Render::Color{std::bit_cast<float>(0x3e23d70au), std::bit_cast<float>(0x3f333333u), 0.0f, 1.0f}}}};
    return {{{actor.float94, Render::Color{OuterSpan, std::bit_cast<float>(0x3cf5c28fu), 0.0f, 1.0f}},
             {inner, Render::Color{std::bit_cast<float>(0x3f333333u), std::bit_cast<float>(0x3e4ccccdu), 0.0f, 1.0f}}}};
}

namespace
{
// The character as the owner of its 0x60cf70 calls (0x50d2aa..0x50d4f5): the place, the light, the alpha and the
// outline are `character`'s, posed in `body`; the fields 0x60cf70 reads are `actor`'s.
ItemPartOwner CharacterOwnerOf(const DrawnCharacter& character, Kernel::ActorState& actor,
                               std::span<const Math::BoneTransform> body, std::span<const ObjectOutlinePass> outline)
{
    ItemPartOwner owner;
    owner.type = Tables::Word(Tables::PlayerSkeletonModel);
    owner.transform = character.object;
    owner.bones = body;
    owner.light = character.light;
    owner.alpha = character.alpha;
    owner.hiddenMesh = static_cast<std::int16_t>(actor.dword58);
    owner.blendMesh = static_cast<std::int16_t>(actor.dword64);
    owner.blendMeshLight = &actor.blendMeshLight;
    owner.storedLight = &actor.light;
    owner.uv = {actor.textureU, actor.textureV};
    owner.stateFlags = actor.flags78;
    owner.vertexLight = actor.byteE8 != 0;
    if (character.outlined)
        owner.outline = outline;
    return owner;
}

// The globals of 0x60cf70's call from 0x50ba30: its mode (1 under the mouse) and its last argument `flags`.
ItemDrawContext CharacterContextOf(const DrawnCharacter& character, Kernel::ActorState& actor,
                                   const ItemDrawContext& context, ItemSpecialDrawContext& special, std::uint32_t flags)
{
    special = context.special != nullptr ? *context.special : ItemSpecialDrawContext{};
    special.flags = flags;
    special.objectFlags = character.outlined ? OutlinedMode : 0;
    ItemDrawContext resources = context;
    resources.special = &special;
    resources.map = Maps::MapId{character.map};
    resources.ownerContext = &actor;
    return resources;
}

// 0x50d2aa and 0x50d374: one 0x60cf70 on the posed body with the character as the owner, without a record.
Core::Expected<void, std::string> DrawTheWholeBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                   const DrawnCharacter& character, Kernel::ActorState& actor,
                                                   std::span<const Math::BoneTransform> body, const ItemPart& part,
                                                   Core::Duration frameClock, std::uint32_t flags,
                                                   const ItemDrawContext& context)
{
    const std::array<ObjectOutlinePass, 2> outline = PartOutlinePassesOf(actor, Maps::MapId{character.map});
    const ItemPartOwner owner = CharacterOwnerOf(character, actor, body, outline);
    ItemSpecialDrawContext special;
    const ItemDrawContext resources = CharacterContextOf(character, actor, context, special, flags);
    return DrawItemPart(batch, models, owner, part, frameClock, resources, character.onPartBox);
}

// 0x60cf99 leaves before 0x60cf70 skins on the body; this port poses it there, so without the alpha it does not pose.
std::vector<Math::BoneTransform> PoseTheVisibleBody(const Models::IModelLibrary& models,
                                                    const DrawnCharacter& character)
{
    if (!(character.alpha > DrawnAlpha))
        return {};
    std::vector<Math::BoneTransform> body = PoseCharacterBody(models, character);
    if (!body.empty() && character.onPose)
        character.onPose(Tables::Word(Tables::PlayerSkeletonModel), body, character.object, false);
    return body;
}
} // namespace

Core::Expected<void, std::string> DrawPlayerParts(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                  const DrawnCharacter& character, Kernel::ActorState& actor,
                                                  Core::Duration frameClock, const ItemDrawContext& context)
{
    const std::vector<Math::BoneTransform> body = PoseCharacterBody(models, character);
    if (body.empty())
        return {};
    const std::array<ObjectOutlinePass, 2> outline = PartOutlinePassesOf(actor, Maps::MapId{character.map});
    ItemPartOwner owner = CharacterOwnerOf(character, actor, body, outline);
    owner.cloths = character.cloth;
    owner.clothWorld = character.clothWorld;
    owner.time = character.time;
    ItemSpecialDrawContext special;
    const ItemDrawContext resources = CharacterContextOf(character, actor, context, special, PartFlags);
    return DrawWornParts(batch, models, owner, WornPartsOf(actor), actor.characterClass, frameClock, resources,
                         character.onPartBox);
}

Core::Expected<void, std::string> DrawSkeletonBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                   const DrawnCharacter& character, Kernel::ActorState& actor,
                                                   Core::Duration frameClock, std::uint16_t model, std::uint8_t level,
                                                   const ItemDrawContext& context)
{
    const std::vector<Math::BoneTransform> body = PoseTheVisibleBody(models, character);
    if (body.empty())
        return {};
    return DrawTheWholeBody(batch, models, character, actor, body, ItemPart{.model = model, .level = level}, frameClock,
                            PartFlags, context);
}

Core::Expected<void, std::string> DrawChaosCastleBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                      const Models::IModelLibrary& angelModels,
                                                      const DrawnCharacter& character, Kernel::ActorState& actor,
                                                      Core::Duration frameClock, std::uint32_t flags,
                                                      const ItemDrawContext& context)
{
    const std::vector<Math::BoneTransform> body = PoseTheVisibleBody(models, character);
    if (body.empty())
        return {};
    if (character.onPose && angelModels.Find(Tables::ModelIdOf(ChaosCastleBodyModel)) != nullptr)
        character.onPose(Tables::Word(ChaosCastleBodyModel), body, character.object, false);
    return DrawTheWholeBody(batch, angelModels, character, actor, body,
                            ItemPart{.model = Tables::Word(ChaosCastleBodyModel)}, frameClock, flags, context);
}
} // namespace Client::Actors::Drawing
