#include "Kernel/WorldState.h"

#include "Kernel/GameContext.h"

#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"

#include "Crt/CrtRandom.h"
#include "Kernel/CursorItem.h"
#include "Kernel/PartyMembers.h"
#include "Maps/MapId.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Kernel/HelperTable.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/EffectSpawner.h"
#include "Kernel/StepTime.h"
#include "Kernel/JointRequest.h"
#include "Core/Expected.h"
#include "Kernel/TextEncodings.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldMap.h"
#include "Kernel/PoseBuffer.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <span>

namespace Client::Kernel
{
Kernel::GameContext& WorldState::Context()
{
    return m_context;
}

const Kernel::GameContext& WorldState::Context() const
{
    return m_context;
}

std::span<ActorState, ActorPoolSize> WorldState::Actors()
{
    return m_context.Actors();
}

std::span<const ActorState, ActorPoolSize> WorldState::Actors() const
{
    return m_context.Actors();
}

ActorState& WorldState::Hero()
{
    return m_context.Hero();
}

const ActorState& WorldState::Hero() const
{
    return m_context.Hero();
}

OwnCharacterRecord& WorldState::OwnCharacter()
{
    return m_context.OwnCharacter();
}

const OwnCharacterRecord& WorldState::OwnCharacter() const
{
    return m_context.OwnCharacter();
}

OwnInventory& WorldState::Inventory()
{
    return m_context.Inventory();
}

const OwnInventory& WorldState::Inventory() const
{
    return m_context.Inventory();
}

std::size_t WorldState::HeroIndex() const
{
    return m_context.HeroIndex();
}

void WorldState::SetHero(std::size_t index)
{
    m_context.SetHero(index);
}

std::int32_t& WorldState::HeroSlot()
{
    return m_context.HeroSlot();
}

const std::int32_t& WorldState::HeroSlot() const
{
    return m_context.HeroSlot();
}

std::int32_t& WorldState::HeroCellLayer()
{
    return m_context.HeroCellLayer();
}

const std::int32_t& WorldState::HeroCellLayer() const
{
    return m_context.HeroCellLayer();
}

std::uint8_t& WorldState::OwnRecordDepth()
{
    return m_context.OwnRecordDepth();
}

const std::uint8_t& WorldState::OwnRecordDepth() const
{
    return m_context.OwnRecordDepth();
}

std::array<std::uint8_t, 256>& WorldState::SkillDepths()
{
    return m_context.SkillDepths();
}

const std::array<std::uint8_t, 256>& WorldState::SkillDepths() const
{
    return m_context.SkillDepths();
}

Kernel::TextEncodings& WorldState::Encodings()
{
    return m_context.Encodings();
}

const Kernel::TextEncodings& WorldState::Encodings() const
{
    return m_context.Encodings();
}

CursorItem& WorldState::Cursor()
{
    return m_context.Cursor();
}

const CursorItem& WorldState::Cursor() const
{
    return m_context.Cursor();
}

Maps::MapId& WorldState::CurrentMap()
{
    return m_context.CurrentMap();
}

const Maps::MapId& WorldState::CurrentMap() const
{
    return m_context.CurrentMap();
}

Session::RuntimeStates& WorldState::States()
{
    return m_context.States();
}

const Session::RuntimeStates& WorldState::States() const
{
    return m_context.States();
}

WorldMap& WorldState::Map()
{
    return m_context.Map();
}

const WorldMap& WorldState::Map() const
{
    return m_context.Map();
}

HelperTable& WorldState::Helpers()
{
    return m_helpers;
}

const HelperTable& WorldState::Helpers() const
{
    return m_helpers;
}

SharedModelPlacement& WorldState::PlayerModel()
{
    return m_playerModel;
}

const SharedModelPlacement& WorldState::PlayerModel() const
{
    return m_playerModel;
}

void WorldState::PlacePlayerModel(const ActorState& actor)
{
    PlacePlayerModel(actor, actor.position);
}

void WorldState::PlacePlayerModel(const ActorState& actor, const glm::vec3& origin)
{
    if (!Tables::IsPlayerType(actor.type))
    {
        return;
    }
    m_playerModel.scale = actor.scale;
    m_playerModel.origin = origin;
    m_playerModel.action = actor.animation.action;
}

void WorldState::PlaceShadowModel(const ActorState& actor)
{
    SharedModelPlacement placement = ModelPlacement(Tables::PlayerShadowModel);
    placement.scale = actor.scale;
    placement.origin = actor.position;
    PlaceModel(Tables::PlayerShadowModel, placement);
}

void WorldState::PlaceModel(const ActorState& actor)
{
    PlaceModel(Tables::ModelSlot{actor.type},
               SharedModelPlacement{.scale = actor.scale, .origin = actor.position, .action = actor.animation.action});
}

void WorldState::PlaceModel(Tables::ModelSlot type, const SharedModelPlacement& placement)
{
    if (type == Tables::PlayerSkeletonModel)
    {
        m_playerModel = placement;
        return;
    }
    m_modelPlacements[type] = placement;
}

SharedModelPlacement WorldState::ModelPlacement(Tables::ModelSlot type) const
{
    if (type == Tables::PlayerSkeletonModel)
        return m_playerModel;
    const auto found = m_modelPlacements.find(type);
    return found != m_modelPlacements.end() ? found->second : SharedModelPlacement{};
}

PoseBuffer& WorldState::PoseCarry()
{
    return m_poseCarry;
}
const PoseBuffer& WorldState::PoseCarry() const
{
    return m_poseCarry;
}
Kernel::GameDrawTailState& WorldState::DrawTail()
{
    return *m_drawTail;
}
const Kernel::GameDrawTailState& WorldState::DrawTail() const
{
    return *m_drawTail;
}

void WorldState::LendEffectSpawner(const IEffectSpawner& spawner)
{
    m_effectSpawner = &spawner;
}

void WorldState::LendStepTime(const StepTime& time)
{
    m_time = &time;
}

const StepTime& WorldState::Time() const
{
    return m_time != nullptr ? *m_time : OriginalStepTime();
}

Core::Expected<std::optional<std::size_t>, std::string> WorldState::CreateJoint(std::span<JointState> joints,
                                                                                const JointRequest& request,
                                                                                Crt::CrtRandom& random,
                                                                                JointOwnerKind ownerKind) const
{
    if (m_effectSpawner == nullptr)
        return Core::Unexpected(std::string("0x530860: the joint creation is not lent"));
    return m_effectSpawner->SpawnJoint(joints, request, random, ownerKind);
}

Core::Expected<std::optional<std::size_t>, std::string>
WorldState::CreateJoint(const JointRequest& request, Crt::CrtRandom& random, JointOwnerKind ownerKind) const
{
    return CreateJoint(m_drawTail->joints, request, random, ownerKind);
}

// The original copies from chars[chosen] what 0x4c20a0 set with the list (0x4c21dd..0x4c220c): 0x517270's class,
// skin 0 (0x4c21d9; the creation's is the preview's, which nothing writes), the level of [0xc] and the ten name bytes
// with +0x1e3's zero. MuRet takes them from the entry.
void WorldState::PrepareSelectedActor(const Protocol::FrontEnd::CharacterEntry& chosen, Crt::CrtRandom& random)
{
    {
        OwnCharacterRecord& own = m_context.OwnCharacter();
        const Models::LogicalAccess access(m_context.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
        own.level = chosen.level;
        own.characterClass = Protocol::FrontEnd::CharacterClassOf(chosen.classByte);
        own.skin = 0;
        // 0x634433..0x63444e: a strcpy from +0x1d9. It copies up to the first zero, included, and the rest of the
        // record stays as it was.
        std::size_t length = 0;
        while (length < chosen.name.size() && chosen.name[length] != std::byte{0})
        {
            own.name[length] = chosen.name[length];
            ++length;
        }
        own.name[length] = std::byte{0};
    }
    LoadingOnceFlag() = 0;
}
} // namespace Client::Kernel
