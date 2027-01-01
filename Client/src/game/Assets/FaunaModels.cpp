#include "Assets/FaunaModels.h"

#include "Audio/Playback.h"
#include "Models/IModelLibrary.h"
#include "Models/MeshTraits.h"
#include "Sound/MonsterSounds.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "Maps/MapId.h"
#include "Render/ITextureStore.h"
#include "Models/ModelTextureSlots.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"
#include "Assets/ConstructedBmdPrefix.h"
#include "Assets/ModelTable.h"
#include "Assets/ModelTextureTable.h"
#include "Assets/MonsterModelTable.h"
#include "Models/TextureMetadata.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Assets
{
namespace
{
constexpr std::int32_t IcarusMonster = 0x1f;
constexpr std::int32_t KalimaMonster = 0x21;
// The sounds of a model nobody loaded: the 0x5769ad8 record at 0 (0x60dbe0, 0x60dc80), not −1.
constexpr std::array<std::int16_t, 10> NoSounds{};
constexpr Data::Textures::Sampling MonsterSampling{Data::Textures::Filter::Nearest, Data::Textures::Wrap::Repeat};
// The slot the BMD destructor does not release (0x4f07b0..0x4f07c3).
constexpr std::uint16_t KeptSlot = 0x12e;
// 0x612230 releases the NPC models up to 0x207 (0x612249).
constexpr std::uint16_t LastNpcModel = 0x207;

Data::Textures::Sampling SamplingOf(std::uint32_t filter, std::uint32_t wrap)
{
    constexpr std::uint32_t GlLinear = 0x2601;
    constexpr std::uint32_t GlRepeat = 0x2901;
    return {filter == GlLinear ? Data::Textures::Filter::Linear : Data::Textures::Filter::Nearest,
            wrap == GlRepeat ? Data::Textures::Wrap::Repeat : Data::Textures::Wrap::Clamp};
}

// A 0x41eac0 request as MuRet stores it.
FaunaResourceSound SoundOf(const ModelSoundFile& sound)
{
    return {sound.id, sound.path, sound.buffers, sound.flags};
}

Core::Expected<void, std::string> SetSpeed(Models::Skeleton& skeleton, std::uint8_t action, float speed,
                                           std::uint16_t model, std::string_view address)
{
    if (action >= skeleton.actions.size())
        return Core::Unexpected(std::format("{}: 0x612d90 escribe la velocidad de la acción {} del modelo {:#x}, que "
                                            "tiene {}: el original escribe fuera de su arreglo",
                                            address, action, model, skeleton.actions.size()));
    skeleton.actions[action].speed = speed;
    return {};
}
} // namespace
FaunaModels::~FaunaModels()
{
    Release();
}
void FaunaModels::Bind(const Models::IModelLibrary* base)
{
    m_base = base;
}
Core::Expected<void, std::string> FaunaModels::InitializePrefix(std::uint16_t constructedBeforeBase)
{
    return m_prefix.Initialize(constructedBeforeBase);
}
const Models::Skeleton* FaunaModels::PrefixModel() const
{
    return m_prefix.BorrowForSetAction();
}
std::optional<std::uint16_t> FaunaModels::PrefixOffset() const
{
    return m_prefix.Offset();
}
Core::Expected<void, std::string> FaunaModels::Prepare(std::int32_t monster, FaunaModelLoadContext& context)
{
    if (monster != IcarusMonster && monster != KalimaMonster)
        return Core::Unexpected(std::string("612d90: familia de recurso de fauna no admitida"));
    // The texture folder only changes with 0x46..0x48 and 0x4a: the one of 0x1f and 0x21 is the monsters' on every map.
    constexpr Maps::MapId AnyMap = Maps::LorenciaMap;
    return LoadMonster(monster, AnyMap, context);
}

bool FaunaModels::HasActions(std::uint16_t model) const
{
    const auto* skeleton = SkeletonOf(Models::ModelId{model});
    return skeleton != nullptr && !skeleton->actions.empty();
}

bool FaunaModels::HasMeshes(std::uint16_t model) const
{
    const auto* found = Find(Models::ModelId{model});
    return found != nullptr && !found->meshes.empty();
}

void FaunaModels::RegisterModelSounds(std::uint16_t model, Audio::IPlayback* audio)
{
    auto found = m_modelSoundRegistrations.find(model);
    if (audio == nullptr || found == m_modelSoundRegistrations.end() || found->second.registered)
        return;
    for (const FaunaResourceSound& sound : found->second.sounds)
        audio->RegisterSound(sound.id, sound.path);
    found->second.registered = true;
}

void FaunaModels::SetLoaded(Entry& entry, Data::Models::Model model, Models::Skeleton skeleton)
{
    LoadedModel loaded = MakeLoadedModel(std::move(model), std::move(skeleton));
    entry.model = std::move(loaded.model);
    entry.skeleton = std::move(*loaded.skeleton);
    entry.meshes = std::move(loaded.meshes);
    entry.serial = loaded.serial;
}

void FaunaModels::AssignTextures(Entry& entry, std::string_view folder, FaunaModelLoadContext& context)
{
    const auto first = context.slots.ToLoad().size();
    Models::ModelTextureRequests textureRequests;
    std::vector<std::optional<std::size_t>> requestsByMesh;
    entry.textures = context.slots.Assign(entry.model, folder, MonsterSampling, &textureRequests, &requestsByMesh);
    m_store = &context.textures;
    m_sharedTextures = context.sharedTextures;
    if (m_sharedTextures != nullptr)
        m_sharedTextures->Bind(context.textures);
    std::vector<Render::TextureSlot> uploadedHere;
    const auto requests = context.slots.ToLoad().subspan(first);
    for (std::size_t index = 0; index < requests.size(); ++index)
    {
        const auto& request = requests[index];
        const Render::TextureSlot slot{request.slot};
        const auto restoreResident = [&]
        {
            // 0x63bfcf/0x63bb7a replace the physical texture only after reading it.
            const bool resident = m_sharedTextures == nullptr || m_sharedTextures->Metadata(slot.value).has_value();
            context.slots.SetName(slot, resident ? textureRequests.names[index].previous : std::string_view{});
            for (std::size_t mesh = 0; mesh < requestsByMesh.size(); ++mesh)
                if (requestsByMesh[mesh] == index)
                    entry.textures[mesh] = Render::UnboundModelTextureSlot;
        };
        auto texture = Data::Textures::LoadTextureSet(context.dataRoot, std::span(&request, 1));
        if (!texture.HasValue())
        {
            restoreResident();
            context.log.Warning("una textura de un monstruo se saltea: {}", Data::Textures::Describe(texture.Error()));
            continue;
        }
        auto uploaded = m_sharedTextures != nullptr ? m_sharedTextures->Upload(texture.Value().front())
                                                    : context.textures.Load(texture.Value());
        if (!uploaded.HasValue())
        {
            restoreResident();
            context.log.Warning("una textura de un monstruo no sube: {}", uploaded.Error());
            continue;
        }
        m_uploaded.push_back(slot);
        uploadedHere.push_back(slot);
        m_metadata.insert_or_assign(request.slot, Models::TextureMetadata(texture.Value().front().texture));
    }
    // 0x60d645: a match by name adds a reference.
    if (m_sharedTextures != nullptr)
        for (const auto slot : entry.textures)
        {
            const auto uploaded = std::find(uploadedHere.begin(), uploadedHere.end(), slot);
            if (uploaded != uploadedHere.end())
                uploadedHere.erase(uploaded);
            else if (slot != Render::UnboundModelTextureSlot)
                m_sharedTextures->Acquire(slot);
        }
}

Core::Expected<void, std::string> FaunaModels::LoadFixedTexture(const Data::Textures::TextureSetEntry& texture,
                                                                FaunaModelLoadContext& context)
{
    auto loaded = Data::Textures::LoadTextureSet(context.dataRoot, std::span(&texture, 1));
    if (!loaded.HasValue())
        return Core::Unexpected(std::format("0x612d90: {} (el original cierra con un archivo que falta, Q-C23)",
                                            Data::Textures::Describe(loaded.Error())));
    auto uploaded = m_sharedTextures != nullptr ? m_sharedTextures->Upload(loaded.Value().front())
                                                : context.textures.Load(loaded.Value());
    if (!uploaded.HasValue())
        return Core::Unexpected(uploaded.Error());
    m_uploaded.push_back(Render::TextureSlot{texture.slot});
    m_metadata.insert_or_assign(texture.slot, Models::TextureMetadata(loaded.Value().front().texture));
    return {};
}

// 0x613127: the third switch. What it writes into another model (0xc and 0xd both do) only counts if that model is
// already loaded: its own case writes the same when it loads.
Core::Expected<void, std::string> FaunaModels::ApplyTheModelCase(std::int32_t number, Entry& entry,
                                                                 FaunaModelLoadContext& context)
{
    const auto model = static_cast<std::uint16_t>(FirstMonsterModel + number);
    for (const MonsterModelOp& op : MonsterModelCaseOf(number).ops)
    {
        Entry* target = &entry;
        if (op.model != 0 && op.model != model)
        {
            const auto other = m_models.find(op.model);
            if (other == m_models.end())
                continue;
            target = &other->second;
        }
        if (auto applied = ApplyModelOp(op, *target, model, context); !applied.HasValue())
            return applied;
    }
    return {};
}

Core::Expected<void, std::string> FaunaModels::ApplyModelOp(const MonsterModelOp& op, Entry& target,
                                                            std::uint16_t model, FaunaModelLoadContext& context)
{
    switch (op.kind)
    {
    case MonsterModelOpKind::Sound:
        AddModelSound(model, SoundOf({static_cast<std::int32_t>(op.value), op.path}), context);
        break;
    case MonsterModelOpKind::SoundTable:
        target.sounds = op.sounds;
        break;
    case MonsterModelOpKind::Speed:
        if (auto set = SetSpeed(target.skeleton, op.index, std::bit_cast<float>(op.value), model, "0x613130");
            !set.HasValue())
            return set;
        break;
    case MonsterModelOpKind::HeadBone:
        target.skeleton.headBone = static_cast<std::int16_t>(op.value);
        break;
    case MonsterModelOpKind::ModelByte:
        target.bytes.insert_or_assign(op.index, static_cast<std::uint8_t>(op.value));
        break;
    case MonsterModelOpKind::MeshShine:
        if (op.index < target.meshes.size())
            target.meshes[op.index].shines = op.value != 0;
        break;
    case MonsterModelOpKind::JpegTexture:
    case MonsterModelOpKind::TgaTexture:
    {
        const Data::Textures::TextureSetEntry texture{op.path, static_cast<std::uint16_t>(op.value),
                                                      SamplingOf(op.filter, op.wrap)};
        if (auto loaded = LoadFixedTexture(texture, context); !loaded.HasValue())
            return loaded;
        break;
    }
    }
    return {};
}

void FaunaModels::AddModelSound(std::uint16_t model, const FaunaResourceSound& sound, FaunaModelLoadContext& context)
{
    m_sounds.push_back(sound);
    auto& registration = m_modelSoundRegistrations[model];
    registration.sounds.push_back(sound);
    if (context.audio != nullptr)
    {
        context.audio->RegisterSound(sound.id, sound.path);
        registration.registered = true;
    }
}

Core::Expected<void, std::string> FaunaModels::ApplyMonsterTables(std::int32_t number, Entry& entry,
                                                                  FaunaModelLoadContext& context)
{
    Models::Skeleton& skeleton = entry.skeleton;
    const auto model = static_cast<std::uint16_t>(FirstMonsterModel + number);
    // 0x612e5a..0x612e9f.
    for (const ActionSpeedStore& store : CommonMonsterSpeeds())
        if (auto set = SetSpeed(skeleton, store.action, std::bit_cast<float>(store.bits), model, "0x612e5a");
            !set.HasValue())
            return set;
    constexpr std::size_t NotRepeatedAction = 6;
    skeleton.actions[NotRepeatedAction].repeats = false;
    // 0x612ea3..0x612efb: actions 0 to 5 (0x10 · 6 = 0x60).
    constexpr std::size_t ScaledActions = 6;
    if (const auto factor = MonsterSpeedFactorOf(number))
        for (std::size_t action = 0; action < ScaledActions; ++action)
            skeleton.actions[action].speed *= *factor;
    // 0x612efd..0x613103.
    for (const ActionSpeedStore& store : EarlyMonsterSpeedsOf(number))
        if (auto set = SetSpeed(skeleton, store.action, std::bit_cast<float>(store.bits), model, "0x612f16");
            !set.HasValue())
            return set;
    // 0x613109..0x613123.
    if (MonsterFirstActionStops(number))
        skeleton.actions[1].repeats = false;
    return ApplyTheModelCase(number, entry, context);
}

Core::Expected<void, std::string> FaunaModels::LoadMonster(std::int32_t number, Maps::MapId map,
                                                           FaunaModelLoadContext& context)
{
    const auto model = static_cast<std::uint16_t>(FirstMonsterModel + number);
    // 0x612dbc/0x612dc7: with [0x6c9e0c] at 1, actions or meshes already present.
    if (HasActions(model) || HasMeshes(model))
    {
        RegisterModelSounds(model, context.audio);
        return {};
    }
    m_modelSoundRegistrations.erase(model);
    // 0x612de1: 0x60da30(0x152 + n, "Data\Monster\", "Monster", n + 1).
    auto loaded = Data::Models::LoadModelFile(context.dataRoot, {model, "Monster\\", "Monster", number + 1});
    if (!loaded.HasValue())
        return Core::Unexpected(std::format("0x612d90 no encuentra {} y el original cierra (0x612dd6..0x612de1, "
                                            "Q-C23, P-C173)",
                                            loaded.Error().path));
    auto skeleton = Models::MakeSkeleton(loaded.Value());
    if (!skeleton.HasValue())
        return Core::Unexpected(std::format("0x612de1: el hueso {} de Monster\\{} cuelga de uno que no existe",
                                            skeleton.Error().bone, Data::Models::ModelFileName("Monster", number + 1)));
    auto& entry = m_models[model];
    SetLoaded(entry, std::move(loaded).Value(), std::move(skeleton).Value());
    // 0x612dee: without meshes, no textures and no actions.
    if (entry.model.meshes.empty())
        return {};
    AssignTextures(entry, MonsterTextureFolderOf(number, map), context);
    if (auto applied = ApplyMonsterTables(number, entry, context); !applied.HasValue())
        return applied;
    // 0x613127: the case of the `number` switch with its sound table (0x612c80), also in the table of the attack steps
    // (WorldState::ModelSounds()).
    if (context.sounds != nullptr)
        Sound::WriteMonsterSounds(number, *context.sounds);
    return {};
}

Core::Expected<void, std::string> FaunaModels::LoadNpcModel(const NpcModelOp& op, FaunaModelLoadContext& context)
{
    auto loaded = Data::Models::LoadModelFile(context.dataRoot, {op.model, op.folder, op.name, op.number});
    if (!loaded.HasValue())
    {
        // 0x60da30 only closes the game for Monster, Player and PlayerTest: the others are skipped (Q-C23).
        if (loaded.Error().kind != Data::Models::ModelLoadErrorKind::Missing)
            context.log.Warning("un modelo de NPC no se puede leer y no se dibuja: {}", loaded.Error().path);
        return {};
    }
    auto skeleton = Models::MakeSkeleton(loaded.Value());
    if (!skeleton.HasValue())
        return Core::Unexpected(std::format("0x612270: el hueso {} de {} cuelga de uno que no existe",
                                            skeleton.Error().bone, Data::Models::ModelFileName(op.name, op.number)));
    auto& entry = m_models[op.model];
    SetLoaded(entry, std::move(loaded).Value(), std::move(skeleton).Value());
    entry.textures.clear();
    return {};
}

Core::Expected<void, std::string> FaunaModels::LoadNpc(std::uint16_t model, FaunaModelLoadContext& context)
{
    // 0x61228d..0x61229f: with [0x6c9e0c] at 1, only the actions.
    if (HasActions(model))
    {
        RegisterModelSounds(model, context.audio);
        return {};
    }
    m_modelSoundRegistrations.erase(model);
    for (const NpcModelOp& op : NpcModelCaseOf(model).ops)
    {
        switch (op.kind)
        {
        case NpcModelOpKind::Load:
            if (auto loaded = LoadNpcModel(op, context); !loaded.HasValue())
                return loaded;
            break;
        case NpcModelOpKind::Textures:
        {
            // 0x60d5f0 on a model without meshes requests nothing.
            const auto found = m_models.find(op.model);
            if (found != m_models.end() && !found->second.model.meshes.empty())
                AssignTextures(found->second, op.folder, context);
            break;
        }
        case NpcModelOpKind::Sound:
            AddModelSound(model, SoundOf(op.sound), context);
            break;
        }
    }
    // 0x612b4f..0x612b8b. A model of the borrowed library (a map object) without actions but with meshes would only
    // find its names in the table again: MuRet leaves it alone.
    const auto found = m_models.find(model);
    if (found == m_models.end())
        return {};
    for (Models::ActionInfo& action : found->second.skeleton.actions)
        action.speed = NpcActionSpeed;
    if (!found->second.model.meshes.empty())
        AssignTextures(found->second, NpcTextureFolder, context);
    return {};
}

std::optional<FaunaModelLoadContext> FaunaModels::LoadContextOf(const std::filesystem::path& dataRoot, Core::Log& log)
{
    Render::ITextureStore* store = m_textureTable.Store();
    if (store == nullptr)
        return std::nullopt;
    return FaunaModelLoadContext{dataRoot, *store, log, m_textureTable.Slots(), &m_textureTable};
}

std::optional<std::uint8_t> FaunaModels::ModelByte(std::uint16_t model, std::uint8_t offset) const
{
    const auto found = m_models.find(model);
    if (found == m_models.end())
        return std::nullopt;
    const auto byte = found->second.bytes.find(offset);
    return byte != found->second.bytes.end() ? std::optional(byte->second) : std::nullopt;
}

void FaunaModels::Release()
{
    if (m_sharedTextures != nullptr)
    {
        for (const auto& [model, entry] : m_models)
            for (const auto slot : entry.textures)
                if (slot.value != KeptSlot && slot != Render::UnboundModelTextureSlot)
                    m_sharedTextures->Release(slot);
    }
    else if (m_store != nullptr)
        for (const auto slot : m_uploaded)
            m_store->Release(slot);
    m_models.clear();
    m_metadata.clear();
    m_uploaded.clear();
    m_sounds.clear();
    m_modelSoundRegistrations.clear();
    m_store = nullptr;
    m_sharedTextures = nullptr;
    m_base = nullptr;
}

void FaunaModels::ReleaseTheCreatureModels()
{
    for (auto& [model, entry] : m_models)
    {
        if (model < FirstMonsterModel || model > LastNpcModel || entry.model.bones.empty())
            continue;
        if (m_sharedTextures != nullptr)
            for (const auto slot : entry.textures)
                if (slot.value != KeptSlot && slot != Render::UnboundModelTextureSlot)
                    m_sharedTextures->Release(slot);
        entry.model = {};
        entry.skeleton = {};
        entry.textures.clear();
        entry.meshes.clear();
        entry.serial = 0;
    }
}

void FaunaModels::ResetSoundRegistrationStamps()
{
    for (auto& [model, registration] : m_modelSoundRegistrations)
        registration.registered = false;
}
ModelTextureTable& FaunaModels::TextureTable()
{
    return m_textureTable;
}
const Data::Models::Model* FaunaModels::Find(Models::ModelId model) const
{
    const auto found = m_models.find(model.Value());
    return found != m_models.end() ? &found->second.model : m_base != nullptr ? m_base->Find(model) : nullptr;
}
Core::Expected<void, std::string> FaunaModels::SetActionSpeed(std::uint16_t model, std::uint8_t action, float speed,
                                                              std::string_view address)
{
    const auto found = m_models.find(model);
    if (found == m_models.end())
        return Core::Unexpected(
            std::format("{}: la velocidad de la acción {} del modelo {:#x}, que no está entre los de "
                        "la fauna (sin cargar, el original escribe con su arreglo de acciones, "
                        "+0x30, vacío)",
                        address, action, model));
    Models::Skeleton& skeleton = found->second.skeleton;
    if (action >= skeleton.actions.size())
        return Core::Unexpected(
            std::format("{}: la velocidad de la acción {} del modelo {:#x}, que tiene {}: el original "
                        "escribe fuera de su arreglo",
                        address, action, model, skeleton.actions.size()));
    skeleton.actions[action].speed = speed;
    return {};
}

std::uint64_t FaunaModels::SerialOf(Models::ModelId model) const
{
    const auto found = m_models.find(model.Value());
    return found != m_models.end() ? found->second.serial : m_base != nullptr ? m_base->SerialOf(model) : 0;
}

const Models::Skeleton* FaunaModels::SkeletonOf(Models::ModelId model) const
{
    const auto found = m_models.find(model.Value());
    return found != m_models.end() ? &found->second.skeleton : m_base != nullptr ? m_base->SkeletonOf(model) : nullptr;
}
std::span<const Render::TextureSlot> FaunaModels::MeshTextures(Models::ModelId model) const
{
    const auto found = m_models.find(model.Value());
    if (found != m_models.end())
        return found->second.textures;
    return m_base != nullptr ? m_base->MeshTextures(model) : std::span<const Render::TextureSlot>{};
}

std::span<const Models::MeshTraits> FaunaModels::MeshTraitsOf(Models::ModelId model) const
{
    const auto found = m_models.find(model.Value());
    if (found != m_models.end())
        return found->second.meshes;
    return m_base != nullptr ? m_base->MeshTraitsOf(model) : std::span<const Models::MeshTraits>{};
}
std::optional<Models::TextureMetadata> FaunaModels::TextureMetadataOf(std::uint32_t selector) const
{
    if (m_sharedTextures != nullptr)
        return m_sharedTextures->Metadata(selector);
    const auto found = m_metadata.find(selector);
    if (found != m_metadata.end())
        return found->second;
    return m_base != nullptr ? m_base->TextureMetadataOf(selector) : std::nullopt;
}
std::optional<Render::TextureSlot> FaunaModels::TextureSlotOf(std::uint32_t selector) const
{
    if (m_sharedTextures != nullptr)
        return m_sharedTextures->Metadata(selector)
                   ? std::optional(Render::TextureSlot{static_cast<std::uint16_t>(selector)})
                   : std::nullopt;
    if (m_base != nullptr)
        if (auto slot = m_base->TextureSlotOf(selector))
            return slot;
    const auto found = m_metadata.find(selector);
    return found != m_metadata.end() ? std::optional(Render::TextureSlot{static_cast<std::uint16_t>(selector)})
                                     : std::nullopt;
}
std::optional<glm::vec2> FaunaModels::TextureSize(Render::TextureSlot slot) const
{
    const auto metadata = TextureMetadataOf(slot.value);
    return metadata ? std::optional(metadata->size) : std::nullopt;
}
std::span<const FaunaResourceSound> FaunaModels::SoundFiles() const
{
    return m_sounds;
}
std::span<const std::int16_t, 10> FaunaModels::SoundActions(std::uint16_t model) const
{
    const auto found = m_models.find(model);
    return found != m_models.end() ? std::span<const std::int16_t, 10>(found->second.sounds)
                                   : std::span<const std::int16_t, 10>(NoSounds);
}

std::int16_t FaunaModels::PoseKey(std::uint16_t model) const
{
    const auto found = m_animationMetadata.find(model);
    return found != m_animationMetadata.end() ? found->second.key : std::int16_t{0};
}

float FaunaModels::PoseFrame(std::uint16_t model) const
{
    const auto found = m_animationMetadata.find(model);
    return found != m_animationMetadata.end() ? found->second.frame : 0.0f;
}

void FaunaModels::RecordAnimation(std::uint16_t model, float frame, std::int16_t key)
{
    m_animationMetadata[model] = {.frame = frame, .key = key};
}

void FaunaModels::RecordPoseKey(std::uint16_t model, std::int16_t key)
{
    m_animationMetadata[model].key = key;
}

const FaunaModels& FaunaModelsOrEmpty(const FaunaModels* models)
{
    static const FaunaModels Empty;
    return models != nullptr ? *models : Empty;
}
} // namespace Client::Assets
