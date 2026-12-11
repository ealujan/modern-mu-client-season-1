#include "Assets/WorldModels.h"
#include "Models/IModelLibrary.h"
#include "Models/MeshTraits.h"
#include "Assets/ModelTable.h"
#include "Assets/ModelTextureTable.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Data/Models/Model.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "Maps/WorldFolder.h"
#include "Maps/MapId.h"
#include "Render/ITextureStore.h"
#include "Models/ModelTextureSlots.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"
#include "Assets/LorenciaModelFiles.h"
#include "Models/TextureMetadata.h"
#include "Assets/WorldSpecialModels.h"
#include "Assets/ModelIds.h"
#include "Assets/TextureSlots.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Assets
{
struct WorldModelTextureRequests
{
    Models::ModelTextureRequests requests;
    std::map<std::uint16_t, std::vector<std::optional<std::size_t>>> bindings;
};

namespace
{
// 0x60d5f0(k, "Object<N>\\", 0x2901, 0x2600, 1): repeating and with GL_NEAREST.
constexpr Data::Textures::Sampling WorldModelSampling{Data::Textures::Filter::Nearest, Data::Textures::Wrap::Repeat};

constexpr std::uint8_t LorenciaMap = Maps::LowByte(Maps::LorenciaMap);
constexpr std::uint8_t CastleSiegeMap = Maps::LowByte(Maps::CastleSiegeMap);
constexpr Render::TextureSlot SpecialModelsFirstSlot = TextureSlots::Gates;

// "Object56" for map 55: the Object<N> folder of its number (Maps::WorldFolderNumber).
std::string ObjectFolder(std::uint8_t map)
{
    return "Object" + std::to_string(Maps::WorldFolderNumber(map)) + "\\";
}

struct TextureUploadState
{
    std::string residentName;
    bool failed = false;
};
} // namespace

Core::Expected<void, std::string> WorldModels::Load(const std::filesystem::path& dataRoot, std::uint8_t map,
                                                    Render::ITextureStore& textures, Core::Log& log,
                                                    const Models::ModelTextureSlots* gameSlots,
                                                    const Models::IModelLibrary* globalModels,
                                                    ModelTextureTable* sharedTextures)
{
    Release();
    const WorldSpecialModelSet specials = SpecialWorldModelsOf(map);
    if (specials.kind == WorldSpecialKind::BloodCastle && globalModels == nullptr)
    {
        // A structural dependency, checked before loading or requesting a texture: these models are global, loaded by
        // 0x615700. A missing optional Gate file does not mean a missing service.
        return Core::Unexpected(std::string("0x6179f0: falta la biblioteca global de Gate01/02 (0x616304/0x61631a)"));
    }
    m_globalModels = globalModels;
    m_sharedTextures = sharedTextures;
    if (m_sharedTextures != nullptr)
    {
        m_sharedTextures->Bind(textures);
        if (gameSlots != nullptr)
            m_sharedTextures->Seed(*gameSlots, globalModels);
    }
    m_folder = ObjectFolder(map);
    const auto* previousSlots = m_sharedTextures != nullptr ? &m_sharedTextures->Slots() : gameSlots;
    m_slots.emplace(previousSlots != nullptr ? previousSlots->ContinuedAt(SpecialModelsFirstSlot)
                                             : Models::ModelTextureSlots(SpecialModelsFirstSlot));
    TextureSlots()->SetNext(SpecialModelsFirstSlot);
    m_requestStart = TextureSlots()->ToLoad().size();
    std::size_t missing = 0;
    WorldModelTextureRequests textureRequests;
    if (auto loaded = LoadSpecials(dataRoot, specials, log, missing, textureRequests); !loaded.HasValue())
        return loaded;
    LoadObjects(dataRoot, map, log, missing, textureRequests);
    if (auto configured = ConfigureActions(map, specials); !configured.HasValue())
        return configured;
    if (map == CastleSiegeMap)
    {
        if (auto spearman = LoadTheSpearman(dataRoot, log, missing, textureRequests); !spearman.HasValue())
            return spearman;
    }
    log.Debug("los objetos de {}: {} modelos y {} que no están", m_folder, m_models.Count(), missing);
    if (m_models.Empty())
        log.Warning("no hay ningún modelo de los objetos del mundo en Data\\{}: el mundo va sin ellos", m_folder);
    UploadTextures(dataRoot, textures, log, textureRequests);
    if (m_sharedTextures != nullptr)
        PublishTheSharedSlots();
    return {};
}

void WorldModels::PublishTheSharedSlots()
{
    m_sharedTextures->Slots() = std::move(*m_slots);
    m_slots.reset();
    std::set<std::uint16_t> firstReferences;
    for (const auto slot : m_uploaded)
        firstReferences.insert(slot.value);
    ForEachBinding(
        [&](Render::TextureSlot slot)
        {
            if (slot != Render::UnboundModelTextureSlot && firstReferences.erase(slot.value) == 0)
                m_sharedTextures->Acquire(slot);
        });
}

void WorldModels::LoadFile(const std::filesystem::path& dataRoot, const Data::Models::ModelFile& file, Core::Log& log,
                           std::size_t& missing)
{
    auto loaded = Data::Models::LoadModelFile(dataRoot, file);
    if (!loaded.HasValue())
    {
        if (loaded.Error().kind == Data::Models::ModelLoadErrorKind::Missing)
            ++missing;
        else
            log.Warning("un objeto del mundo no se puede leer y no se dibuja: {}", loaded.Error().path);
        return;
    }
    auto skeleton = Models::MakeSkeleton(loaded.Value());
    if (!skeleton.HasValue())
    {
        log.Warning("el objeto {} del mundo no tiene un esqueleto que se pueda posar", file.model);
        return;
    }
    if (m_models.Find(file.model) == nullptr)
        m_models.Insert(file.model, std::move(loaded).Value(), std::move(skeleton).Value());
}

void WorldModels::AssignSpecialTexture(const Data::Models::ModelFile& file, const WorldSpecialModelSet& specials,
                                       WorldModelTextureRequests& textureRequests)
{
    LoadedModel* model = m_models.Find(file.model);
    if (model == nullptr)
        return;
    const auto folder = specials.textureFolder.empty() ? file.folder : specials.textureFolder;
    model->meshTextures = TextureSlots()->Assign(model->model, folder, WorldModelSampling, &textureRequests.requests,
                                                 &textureRequests.bindings[file.model]);
}

Core::Expected<void, std::string> WorldModels::LoadSpecials(const std::filesystem::path& dataRoot,
                                                            const WorldSpecialModelSet& specials, Core::Log& log,
                                                            std::size_t& missing,
                                                            WorldModelTextureRequests& textureRequests)
{
    if (specials.kind == WorldSpecialKind::Exile)
    {
        // 0x617633..0x6176a4: it loads the seven first; with all of them missing, each assignment reads zero meshes and
        // does not reach GL. A real mesh reaches the invalid wrap 0x2600 of 0x617699 (GL_NEAREST as a wrap, a Webzen
        // bug GL ignores, Q-C441); map 5 is out of scope (P-C12).
        for (const Data::Models::ModelFile& file : specials.files)
            LoadFile(dataRoot, file, log, missing);
        for (const Data::Models::ModelFile& file : specials.files)
        {
            const Data::Models::Model* found = m_models.ModelOf(file.model);
            if (found != nullptr && !found->meshes.empty())
                return Core::Unexpected(
                    std::string("0x617699: el wrap 0x2600 de los especiales de Object6 no está portado"));
        }
        return {};
    }
    if (specials.kind == WorldSpecialKind::Noria)
    {
        LoadFile(dataRoot, specials.files.front(), log, missing);
        AssignSpecialTexture(specials.files.front(), specials, textureRequests);
        const auto warps = specials.files.subspan(1);
        for (const Data::Models::ModelFile& file : warps)
            LoadFile(dataRoot, file, log, missing);
        for (const Data::Models::ModelFile& file : warps)
            AssignSpecialTexture(file, specials, textureRequests);
        return {};
    }
    for (const Data::Models::ModelFile& file : specials.files)
    {
        LoadFile(dataRoot, file, log, missing);
        AssignSpecialTexture(file, specials, textureRequests);
    }
    if (specials.kind == WorldSpecialKind::BloodCastle)
    {
        for (std::uint16_t gate = 0x10c; gate <= 0x10d; ++gate)
        {
            // 0x60d617..0x60d61b: a Gate without meshes requests no texture and does not advance the cursor.
            if (const Data::Models::Model* model = m_globalModels->Find(Models::ModelId{gate}); model != nullptr)
                m_globalBindings[gate] =
                    TextureSlots()->Assign(*model, "Monster\\", WorldModelSampling, &textureRequests.requests,
                                           &textureRequests.bindings[gate]);
        }
    }
    return {};
}

void WorldModels::LoadObjects(const std::filesystem::path& dataRoot, std::uint8_t map, Core::Log& log,
                              std::size_t& missing, WorldModelTextureRequests& textureRequests)
{
    TextureSlots()->SetNext(WorldModelsFirstSlot);
    if (map == LorenciaMap)
    {
        for (const Data::Models::ModelFile& file : LorenciaModelFiles())
            LoadFile(dataRoot, file, log, missing);
    }
    else
    {
        for (std::size_t model = 0; model < WorldModelCount; ++model)
            LoadFile(dataRoot, {static_cast<std::uint16_t>(model), m_folder, "Object", static_cast<int>(model + 1)},
                     log, missing);
    }
    TextureSlots()->SetNext(WorldModelsFirstSlot);
    for (auto& [model, loaded] : m_models)
    {
        if (model < WorldModelCount)
            loaded.meshTextures = TextureSlots()->Assign(loaded.model, m_folder, WorldModelSampling,
                                                         &textureRequests.requests, &textureRequests.bindings[model]);
    }
}

Core::Expected<void, std::string> WorldModels::ConfigureActions(std::uint8_t map, const WorldSpecialModelSet& specials)
{
    constexpr std::uint8_t DungeonMap = Maps::LowByte(Maps::DungeonMap);
    constexpr std::size_t DungeonAction = 1;
    if (map == DungeonMap)
    {
        Models::Skeleton* model = m_models.SkeletonOf(Tables::Word(DungeonModel));
        if (model == nullptr || model->actions.size() <= DungeonAction)
            return Core::Unexpected(std::string("0x61a13c: falta la segunda acción del modelo 40 de Dungeon"));
        // 0x61a136: 40*0xe0+0x30 is the action array; +0x14 is action 1's speed.
        model->actions[DungeonAction].speed = 0.4f;
    }
    if (specials.kind != WorldSpecialKind::Kalima)
        return {};
    struct Setting
    {
        std::uint16_t model;
        bool repeats;
        std::optional<float> speed;
        const char* address;
    };
    constexpr std::array<Setting, 4> Settings{{{0x122, true, 0.13f, "0x618c54"},
                                               {0x123, true, 0.13f, "0x618c76"},
                                               {0x126, false, std::nullopt, "0x618c94"},
                                               {0x127, true, std::nullopt, "0x618ca3"}}};
    for (const Setting& setting : Settings)
    {
        Models::Skeleton* model = m_models.SkeletonOf(setting.model);
        if (model == nullptr || model->actions.empty())
            return Core::Unexpected(std::string(setting.address) + ": falta la primera acción del especial de Kalima " +
                                    std::to_string(setting.model));
        Models::ActionInfo& action = model->actions.front();
        action.repeats = setting.repeats;
        if (setting.speed)
            action.speed = *setting.speed;
    }
    return {};
}

// 0x42aa6b: the load of map 30 (0x42a760) calls 0x612d90(0x4d) after 0x616ec0. 0x60da30 reads
// Data\Monster\Monster78.bmd into model 0x19f; without meshes, 0x612dee leaves without textures or actions. With them,
// 0x60d5f0(0x19f, "Monster\\", 0x2901, 0x2600, 1) follows the global cursor after the objects, the seven speeds of
// 0x612e5a (0.25, 0.2, 0.34, 0.33, 0.33, 0.5 and 0.55) and action 6 that does not repeat (+0x60 at 1). GameScene
// reserves the two .wav of case 0x4d and publishes the sound table after the load.
Core::Expected<void, std::string> WorldModels::LoadTheSpearman(const std::filesystem::path& dataRoot, Core::Log& log,
                                                               std::size_t& missing,
                                                               WorldModelTextureRequests& textureRequests)
{
    constexpr int SpearmanFile = 78;
    constexpr std::array<float, 7> Speeds{0.25f, 0.2f, 0.34f, 0.33f, 0.33f, 0.5f, 0.55f};
    constexpr std::size_t NotRepeated = 6;
    LoadFile(dataRoot, {SpearmanModel, "Monster\\", "Monster", SpearmanFile}, log, missing);
    LoadedModel* model = m_models.Find(SpearmanModel);
    if (model == nullptr || model->model.meshes.empty())
        return {};
    model->meshTextures = TextureSlots()->Assign(model->model, "Monster\\", WorldModelSampling,
                                                 &textureRequests.requests, &textureRequests.bindings[SpearmanModel]);
    Models::Skeleton& skeleton = *model->skeleton;
    if (skeleton.actions.size() < Speeds.size())
        return Core::Unexpected(std::string("0x612e5a: Monster78 no tiene las siete acciones de los monstruos"));
    for (std::size_t action = 0; action < Speeds.size(); ++action)
        skeleton.actions[action].speed = Speeds[action];
    skeleton.actions[NotRepeated].repeats = false;
    return {};
}

void WorldModels::UploadTextures(const std::filesystem::path& dataRoot, Render::ITextureStore& textures, Core::Log& log,
                                 const WorldModelTextureRequests& textureRequests)
{
    m_store = &textures;
    std::size_t skipped = 0;
    auto& slots = *TextureSlots();
    const auto requests = slots.ToLoad().subspan(m_requestStart);
    std::vector<bool> failed(requests.size());
    std::map<std::uint16_t, TextureUploadState> uploads;
    for (std::size_t index = 0; index < requests.size(); ++index)
    {
        const auto& entry = requests[index];
        const Render::TextureSlot slot{entry.slot};
        auto [tracked, first] = uploads.try_emplace(entry.slot);
        auto& state = tracked->second;
        const auto& names = textureRequests.requests.names[index];
        if (first && (m_sharedTextures == nullptr || m_sharedTextures->Metadata(entry.slot)))
            state.residentName = names.previous;
        auto loaded = Data::Textures::LoadTextureSet(dataRoot, std::span(&entry, 1));
        if (!loaded.HasValue())
        {
            ++skipped;
            state.failed = true;
            failed[index] = true;
            log.Warning("una textura de un objeto del mundo no carga y se saltea: {}",
                        Data::Textures::Describe(loaded.Error()));
            continue;
        }
        if (const auto uploaded = m_sharedTextures != nullptr ? m_sharedTextures->Upload(loaded.Value().front())
                                                              : textures.Load(loaded.Value());
            !uploaded.HasValue())
        {
            ++skipped;
            state.failed = true;
            failed[index] = true;
            log.Warning("una textura de un objeto del mundo no sube y se saltea: {}", uploaded.Error());
            continue;
        }
        state.residentName = names.requested;
        m_uploaded.push_back(slot);
        m_textureMetadata.insert_or_assign(entry.slot, Models::TextureMetadata(loaded.Value().front().texture));
    }
    if (skipped != 0)
    {
        // 0x63bfcf/0x63bb7a replace the physical texture only after reading it.
        for (const auto& [slot, state] : uploads)
            if (state.failed)
                slots.SetName(Render::TextureSlot{slot}, state.residentName);
        for (const auto& [model, requestsByMesh] : textureRequests.bindings)
        {
            auto& slotsByMesh = BindingsOf(model);
            for (std::size_t mesh = 0; mesh < requestsByMesh.size(); ++mesh)
                if (const auto request = requestsByMesh[mesh]; request && failed[*request])
                    slotsByMesh[mesh] = Render::UnboundModelTextureSlot;
        }
    }
    log.Debug("las texturas de {}: {} subidas y {} salteadas", m_folder, m_uploaded.size(), skipped);
}

void WorldModels::Release()
{
    // Before UploadTextures the bindings are provisional: they have not acquired references yet.
    if (m_sharedTextures != nullptr && m_store != nullptr)
    {
        ForEachBinding(
            [&](Render::TextureSlot slot)
            {
                if (slot.value != 0x12e && slot != Render::UnboundModelTextureSlot)
                    m_sharedTextures->Release(slot);
            });
    }
    else if (m_store != nullptr)
    {
        for (const Render::TextureSlot slot : m_uploaded)
        {
            m_store->Release(slot);
        }
    }
    m_uploaded.clear();
    m_store = nullptr;
    m_sharedTextures = nullptr;
    m_slots.reset();
    m_models.Clear();
    m_globalBindings.clear();
    m_textureMetadata.clear();
    m_globalModels = nullptr;
}

const Data::Models::Model* WorldModels::Find(Models::ModelId model) const
{
    if (const Data::Models::Model* own = m_models.ModelOf(model.Value()))
        return own;
    return m_globalModels != nullptr ? m_globalModels->Find(model) : nullptr;
}

const Models::Skeleton* WorldModels::SkeletonOf(Models::ModelId model) const
{
    if (const Models::Skeleton* own = m_models.SkeletonOf(model.Value()))
        return own;
    return m_globalModels != nullptr ? m_globalModels->SkeletonOf(model) : nullptr;
}

std::span<const Render::TextureSlot> WorldModels::MeshTextures(Models::ModelId model) const
{
    if (const LoadedModel* own = m_models.Find(model.Value()))
        return own->meshTextures;
    if (const auto bound = m_globalBindings.find(model.Value()); bound != m_globalBindings.end())
        return bound->second;
    return m_globalModels != nullptr ? m_globalModels->MeshTextures(model) : std::span<const Render::TextureSlot>{};
}

std::span<const Models::MeshTraits> WorldModels::MeshTraitsOf(Models::ModelId model) const
{
    if (const LoadedModel* own = m_models.Find(model.Value()))
        return own->meshes;
    return m_globalModels != nullptr ? m_globalModels->MeshTraitsOf(model) : std::span<const Models::MeshTraits>{};
}

std::uint64_t WorldModels::SerialOf(Models::ModelId model) const
{
    if (const LoadedModel* own = m_models.Find(model.Value()))
        return own->serial;
    return m_globalModels != nullptr ? m_globalModels->SerialOf(model) : 0;
}

std::vector<Render::TextureSlot>& WorldModels::BindingsOf(std::uint16_t model)
{
    if (LoadedModel* own = m_models.Find(model))
        return own->meshTextures;
    return m_globalBindings.at(model);
}

void WorldModels::ForEachBinding(const std::function<void(Render::TextureSlot)>& visit) const
{
    for (const auto& [model, loaded] : m_models)
        for (const Render::TextureSlot slot : loaded.meshTextures)
            visit(slot);
    for (const auto& [model, bindings] : m_globalBindings)
        for (const Render::TextureSlot slot : bindings)
            visit(slot);
}

std::optional<Models::TextureMetadata> WorldModels::TextureMetadataOf(std::uint32_t selector) const
{
    if (m_sharedTextures != nullptr)
        return m_sharedTextures->Metadata(selector);
    const auto found = m_textureMetadata.find(selector);
    if (found != m_textureMetadata.end())
        return found->second;
    return m_globalModels != nullptr ? m_globalModels->TextureMetadataOf(selector) : std::nullopt;
}

std::optional<Render::TextureSlot> WorldModels::TextureSlotOf(std::uint32_t selector) const
{
    if (m_sharedTextures != nullptr)
        return m_sharedTextures->Metadata(selector)
                   ? std::optional(Render::TextureSlot{static_cast<std::uint16_t>(selector)})
                   : std::nullopt;
    for (const Render::TextureSlot slot : m_uploaded)
    {
        if (slot.value == selector)
            return slot;
    }
    return m_globalModels != nullptr ? m_globalModels->TextureSlotOf(selector) : std::nullopt;
}

std::optional<glm::vec2> WorldModels::TextureSize(Render::TextureSlot slot) const
{
    const auto metadata = TextureMetadataOf(slot.value);
    return metadata ? std::optional(metadata->size) : std::nullopt;
}

std::size_t WorldModels::Count() const
{
    return m_models.Count();
}

Models::ModelTextureSlots* WorldModels::TextureSlots()
{
    return m_slots ? &*m_slots : m_sharedTextures != nullptr ? &m_sharedTextures->Slots() : nullptr;
}

const Models::ModelTextureSlots* WorldModels::TextureSlots() const
{
    return m_slots ? &*m_slots : m_sharedTextures != nullptr ? &m_sharedTextures->Slots() : nullptr;
}
} // namespace Client::Assets
