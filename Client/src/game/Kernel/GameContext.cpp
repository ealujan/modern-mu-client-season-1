#include "Kernel/GameContext.h"

#include "Kernel/TextEncodings.h"
#include "Kernel/ActorState.h"
#include "Kernel/CursorItem.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldMap.h"
#include "Maps/MapId.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Kernel
{
std::span<Kernel::ActorState, ActorPoolSize> GameContext::Actors()
{
    return *m_actors;
}

std::span<const Kernel::ActorState, ActorPoolSize> GameContext::Actors() const
{
    return *m_actors;
}

Kernel::ActorState& GameContext::Hero()
{
    return Actors()[HeroIndex()];
}

const Kernel::ActorState& GameContext::Hero() const
{
    return Actors()[HeroIndex()];
}

std::size_t GameContext::HeroIndex() const
{
    return m_hero;
}

void GameContext::SetHero(std::size_t index)
{
    m_hero = index;
}

std::int32_t& GameContext::HeroSlot()
{
    return m_heroSlot;
}

const std::int32_t& GameContext::HeroSlot() const
{
    return m_heroSlot;
}

std::int32_t& GameContext::HeroCellLayer()
{
    return m_heroCellLayer;
}

const std::int32_t& GameContext::HeroCellLayer() const
{
    return m_heroCellLayer;
}

std::uint8_t& GameContext::OwnRecordDepth()
{
    return m_ownRecordDepth;
}

const std::uint8_t& GameContext::OwnRecordDepth() const
{
    return m_ownRecordDepth;
}

std::array<std::uint8_t, 256>& GameContext::SkillDepths()
{
    return m_skillDepths;
}

const std::array<std::uint8_t, 256>& GameContext::SkillDepths() const
{
    return m_skillDepths;
}

Kernel::CursorItem& GameContext::Cursor()
{
    return m_cursor;
}

const Kernel::CursorItem& GameContext::Cursor() const
{
    return m_cursor;
}

Maps::MapId& GameContext::CurrentMap()
{
    return m_currentMap;
}

const Maps::MapId& GameContext::CurrentMap() const
{
    return m_currentMap;
}

Kernel::OwnCharacterRecord& GameContext::OwnCharacter()
{
    return m_own;
}

const Kernel::OwnCharacterRecord& GameContext::OwnCharacter() const
{
    return m_own;
}

Kernel::OwnInventory& GameContext::Inventory()
{
    return m_inventory;
}

const Kernel::OwnInventory& GameContext::Inventory() const
{
    return m_inventory;
}

Kernel::WorldMap& GameContext::Map()
{
    return m_map;
}

const Kernel::WorldMap& GameContext::Map() const
{
    return m_map;
}

Kernel::TextEncodings& GameContext::Encodings()
{
    return m_encodings;
}

const Kernel::TextEncodings& GameContext::Encodings() const
{
    return m_encodings;
}

Session::RuntimeStates& GameContext::States()
{
    return *m_states;
}

const Session::RuntimeStates& GameContext::States() const
{
    return *m_states;
}
} // namespace Client::Kernel
