#include "Session/ViewportHooks.h"
#include "Kernel/HelperTable.h"

#include "Core/Expected.h"
#include "Kernel/ActorState.h"
#include "Kernel/JointRequest.h"
#include "Kernel/ModelEffectArguments.h"
#include "Kernel/WorldState.h"
#include "Combat/BlastEffectCalls.h"
#include "CastleSiege/CastleBattleActors.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/DrawTailState.h"
#include "Pets/HelperTable.h"
#include "Monsters/MonsterCreation.h"
#include "Session/RuntimeStates.h"
#include "Social/PersonalShopTitles.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Kernel/WorldEntryResources.h"
#include "Actors/TransitionHero.h"
#include "Session/WorldTransitionSupport.h"
#include "Pets/TransitionRaven.h"
#include "Effects/ModelEffects.h"
#include "Models/Cloth.h"
#include "Kernel/PersonalShopState.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Client::Session
{
namespace
{
// The −1 key of the effects the viewport creates.
constexpr std::uint16_t NoEffectKey = 0xffff;
} // namespace

ViewportHooks::ViewportHooks(const Kernel::WorldEntryResources& resources) : m_resources(resources) {}

Core::Expected<void, std::string> ViewportHooks::StartTheTeleportAction(Kernel::ActorState& actor) const
{
    return Session::StartTheTeleportAction(actor, m_resources);
}

void ViewportHooks::CreateTheArrivalEffect(Kernel::ActorState& actor) const
{
    static_cast<void>(
        m_resources.world.Map().effects.Create(Kernel::ModelEffectArguments{.type = Effects::ArrivalEffect,
                                                                            .position = actor.position,
                                                                            .angles = actor.angles,
                                                                            .light = actor.light,
                                                                            .owner = &actor,
                                                                            .key = NoEffectKey,
                                                                            .scale = 0.0f}));
}

// 0x530860(0x610, position, position, angles, 8, player, 20, −1, 0, 0, −1).
Core::Expected<void, std::string> ViewportHooks::CreateTheKalimaBeam(Kernel::ActorState& actor) const
{
    constexpr std::int32_t KalimaBeamJoint = 0x610, KalimaBeamSubtype = 8, NoKey = -1, NoTarget = -1;
    constexpr float KalimaBeamWidth = 20.0f;
    const auto beam = Joints::CreateFaunaJoint(m_resources.world.DrawTail().joints,
                                               {KalimaBeamJoint, actor.position, actor.position, actor.angles,
                                                KalimaBeamSubtype, &actor, KalimaBeamWidth, NoKey, 0, 0, NoTarget},
                                               m_resources.cloth.random, Kernel::JointOwnerKind::Actor);
    if (!beam.HasValue())
        return Core::Unexpected(beam.Error());
    return {};
}

Core::Expected<void, std::string> ViewportHooks::RefreshTheSiegePanel() const
{
    return CastleSiege::RefreshTheSiegePanel(m_resources.world.States().castleSiege, m_resources.world.GuildDirectory(),
                                             m_resources.world.CurrentMap());
}

std::uint8_t ViewportHooks::PublishedHeroClass() const
{
    return Actors::PublishedHero(m_resources).characterClass;
}

Core::Expected<std::size_t, std::string> ViewportHooks::CreateMonster(std::int32_t type, std::uint8_t x, std::uint8_t y,
                                                                      std::int32_t key) const
{
    return Monsters::CreateMonster(type, x, y, key, m_resources);
}

// 0x518cf0(0xec, +0x10, +0x1c, +0xf4, 0, the character, −1, 0, 0, 0, 0), without a rand().
Core::Expected<void, std::string> ViewportHooks::CreateTheMagicCircle(Kernel::ActorState& actor) const
{
    constexpr std::int16_t MagicCircle = 0xec;
    const auto circle = Combat::CreateBlastEffectOutsideTheStep({.type = MagicCircle,
                                                                 .position = actor.position,
                                                                 .angles = actor.angles,
                                                                 .light = actor.light,
                                                                 .subtype = 0,
                                                                 .key = NoEffectKey},
                                                                &actor, m_resources.world, m_resources.cloth.random);
    if (!circle.HasValue())
        return Core::Unexpected(circle.Error());
    return {};
}

Core::Expected<void, std::string> ViewportHooks::DressThePublishedHero() const
{
    return Actors::DressTransitionHero(Actors::PublishedHero(m_resources), m_resources);
}

Core::Expected<void, std::string> ViewportHooks::SetTheCastleGateState(Kernel::ActorState& actor, bool open) const
{
    return CastleSiege::SetTheCastleGateState(actor, open, m_resources);
}

void ViewportHooks::ReleaseThePublishedHerosRaven() const
{
    Actors::PublishedHero(m_resources).darkSpirit.reset();
}

Core::Expected<void, std::string> ViewportHooks::RecreateTheRaven(Kernel::ActorState& actor) const
{
    return Session::RecreateTransitionRaven(actor, m_resources);
}

void ViewportHooks::TurnOffTheHelpersOf(std::size_t rider) const
{
    Kernel::TurnOffHelpersOf(m_resources.world.Helpers(), rider);
}

Core::Expected<void, std::string> ViewportHooks::CreateTheHelper(std::uint16_t type, const glm::vec3& position,
                                                                 std::size_t rider) const
{
    const auto created =
        Pets::CreateHelper(m_resources.world, Tables::ModelSlot{type}, position, rider, &m_resources.cloth.random);
    if (!created.HasValue())
        return Core::Unexpected(created.Error());
    return {};
}

Core::Expected<void, std::string> ViewportHooks::ReplaceTheRaven(Kernel::ActorState& actor,
                                                                 const Kernel::WorldEntryResources& resources) const
{
    return Pets::ReplaceTheRaven(actor, resources);
}

ViewportLeaveHooks::ViewportLeaveHooks(Kernel::WorldState& world) : m_world(world) {}

void ViewportLeaveHooks::ForgetTheSwitchHolder(std::uint16_t key) const
{
    CastleSiege::ForgetTheSwitchHolder(m_world.States().castleSiege, key);
}

void ViewportLeaveHooks::RemoveTheShopTitle(std::int32_t key) const
{
    Kernel::PersonalShopState& shops = m_world.PersonalShop();
    if (const std::optional<std::size_t> owner = Social::ShopTitleWithKey(shops, key))
        Social::RemoveShopTitle(shops, *owner);
}
} // namespace Client::Session
