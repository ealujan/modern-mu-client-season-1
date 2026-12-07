#include "FrontEnd/LoginModels.h"

#include "Tables/ItemCode.h"
#include "Crt/CrtRandom.h"
#include "Pets/DarkSpirit.h"
#include "Assets/ModelTable.h"

#include "Core/IClock.h"
#include "Data/Models/Model.h"
#include "Kernel/CharacterAppearance.h"
#include "Kernel/CharacterClass.h"
#include "Models/MeshTraits.h"
#include "Models/ObjectState.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace Client::FrontEnd
{
namespace
{
namespace ItemModels = Tables::ItemModels;

// 0x606660 with the 0xa2 and its case of 0x6068d5 (0x400ccccd, and +0x64 at 1).
constexpr float LogoScale = 2.2f;
constexpr std::int16_t LogoBlendMesh = 1;
// +0xd8 of 0x606660 (0x3e23d70a).
constexpr float ObjectSpeed = 0.16f;

// 0x633920: phase 0 lasts 40 steps, and in phase 1 the camera changes route every 128.
constexpr int FirstPhaseSteps = 40;
constexpr int RouteSteps = 128;
// 0x604ab0: 0x6b8b90 and 0x6b8b94.
constexpr float LogoLightPerStep = 0.02f;
constexpr float LogoLightAfterTheFade = 1.5f;

// 0x5ffce0: 0x6b87b8.
constexpr float TerrainLightShare = 0.1f;

// 0x517270 in scene 2.
constexpr std::uint8_t LoginClass = Kernel::ClassNumberOf(Kernel::CharacterClass::DarkLord);
constexpr std::uint8_t PartLevel = 7;
constexpr std::uint8_t WeaponLevel = 13;
constexpr std::array<std::uint16_t, Kernel::BodyPartCount> SetParts{0x102e, 0x122e, 0x142e, 0x162e, 0x182e};
constexpr std::uint16_t Mace = 0x620;
constexpr Tables::ModelSlot Cape = ItemModels::CapeOfLord;
constexpr Tables::ModelSlot DarkHorse = ItemModels::DarkHorse;

// 0x634c60: ftol(T) % 2300 (0x8fc) and the remainder times 0.01 (0x6b88d4) on the x87.
constexpr std::int64_t ActionPeriodMs = 2300;
constexpr float WindowScale = 0.01f;
constexpr std::uint_fast32_t RandRange = 32768;
constexpr int RandChoices = 6;
constexpr int FirstChoice = 1;
constexpr int SecondChoice = 2;
constexpr std::uint8_t FirstAction = 0x54;
constexpr std::uint8_t SecondAction = 0x55;
} // namespace

void SingleModelLibrary::Set(std::uint16_t model, Data::Models::Model data, Models::Skeleton skeleton,
                             std::vector<Render::TextureSlot> meshTextures)
{
    m_model = model;
    m_loaded = Assets::MakeLoadedModel(std::move(data), std::move(skeleton));
    m_loaded.meshTextures = std::move(meshTextures);
}

void SingleModelLibrary::Clear()
{
    m_model.reset();
    m_loaded = {};
}

const Data::Models::Model* SingleModelLibrary::Find(Models::ModelId model) const
{
    return m_model == model.Value() ? &m_loaded.model : nullptr;
}

const Models::Skeleton* SingleModelLibrary::SkeletonOf(Models::ModelId model) const
{
    return m_model == model.Value() && m_loaded.skeleton.has_value() ? &*m_loaded.skeleton : nullptr;
}

std::span<const Render::TextureSlot> SingleModelLibrary::MeshTextures(Models::ModelId model) const
{
    return m_model == model.Value() ? std::span<const Render::TextureSlot>(m_loaded.meshTextures)
                                    : std::span<const Render::TextureSlot>{};
}

std::span<const Models::MeshTraits> SingleModelLibrary::MeshTraitsOf(Models::ModelId model) const
{
    return m_model == model.Value() ? std::span<const Models::MeshTraits>(m_loaded.meshes)
                                    : std::span<const Models::MeshTraits>{};
}

ModelObject LoginLogo()
{
    ModelObject logo;
    logo.model = LoginLogoModel;
    logo.transform.position = {10680.0f, 15550.0f, 1710.0f};
    logo.transform.angles = {10.0f, 0.0f, 36.0f};
    logo.transform.scale = LogoScale;
    logo.state.blendMesh = LogoBlendMesh;
    logo.speed = ObjectSpeed;
    return logo;
}

void AdvanceRoutes(LoginRoutes& routes)
{
    ++routes.count;
    const int limit = routes.phase == 0 ? FirstPhaseSteps : RouteSteps;
    if (routes.count < limit)
    {
        return;
    }
    routes.count = 0;
    if (routes.phase == 0)
    {
        routes.phase = 1;
    }
}

float LoginLogoLight(const LoginRoutes& routes)
{
    return routes.phase == 0 ? static_cast<float>(routes.count) * LogoLightPerStep : LogoLightAfterTheFade;
}

glm::vec3 UnlitObjectColor(const glm::vec3& terrainLight, const glm::vec3& objectLight)
{
    return (terrainLight * TerrainLightShare) + objectLight;
}

Kernel::CharacterAppearance LoginCharacter()
{
    Kernel::CharacterAppearance character;
    character.characterClass = LoginClass;
    for (std::size_t part = 0; part < Kernel::BodyPartCount; ++part)
    {
        character.bodyParts[part] = Kernel::WornItem{.model = SetParts[part], .level = PartLevel};
    }
    character.rightHand = Kernel::WornItem{.model = Mace, .level = WeaponLevel};
    character.leftHand = Kernel::WornItem{.model = Tables::Word(LoginRavenItem)};
    character.wings = Tables::Word(Cape);
    character.pet = Tables::Word(DarkHorse);
    return character;
}

Models::ObjectTransform LoginCharacterTransform()
{
    return Models::ObjectTransform{{10603.0f, 14112.0f, 580.0f}, {0.0f, 0.0f, 188.0f}, 1.6f, 0.0f};
}

Pets::DarkSpiritOwner LoginRavenOwner()
{
    return Pets::DarkSpiritOwner{.position = LoginCharacterTransform().position, .flags = 0};
}

namespace
{
// The window: ftol(T % 2300 · 0.01) at 0, with the product on the x87, not rounded to float before the ftol.
bool InTheActionWindow(Core::Duration frameClock)
{
    const std::int64_t remainder =
        std::chrono::duration_cast<std::chrono::milliseconds>(frameClock).count() % ActionPeriodMs;
    return static_cast<std::int64_t>(static_cast<double>(remainder) * static_cast<double>(WindowScale)) == 0;
}

// rand() % 6: 1 gives 0x54 and 2 gives 0x55.
std::optional<std::uint8_t> ActionOfRand(int rand)
{
    const int choice = rand % RandChoices;
    if (choice == FirstChoice)
    {
        return FirstAction;
    }
    if (choice == SecondChoice)
    {
        return SecondAction;
    }
    return std::nullopt;
}
} // namespace

std::optional<std::uint8_t> LoginCharacterActionAt(Core::Duration frameClock, std::mt19937& random)
{
    if (!InTheActionWindow(frameClock))
    {
        return std::nullopt;
    }
    return ActionOfRand(static_cast<int>(random() % RandRange));
}

std::optional<std::uint8_t> LoginCharacterActionAt(Core::Duration frameClock, Crt::CrtRandom& random)
{
    if (!InTheActionWindow(frameClock))
    {
        return std::nullopt;
    }
    return ActionOfRand(random.Next());
}
} // namespace Client::FrontEnd
