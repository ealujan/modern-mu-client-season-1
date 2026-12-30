#pragma once

#include "GameApi.h"
#include "Kernel/ActorState.h"
#include "Kernel/CursorItem.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/TextEncodings.h"
#include "Kernel/WorldMap.h"
#include "Maps/MapId.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace Client::Session
{
struct RuntimeStates;
} // namespace Client::Session

// The state every module reads: the actor pool and the hero in it, the player's own record and inventory, what the
// last map load left and the modules' states the world holds (Session/RuntimeStates.h, which Session defines and builds
// in Session/HeldModules.cpp). WorldState forwards to it.
namespace Client::Kernel
{
inline constexpr std::size_t ActorPoolSize = 401;

class GAME_API GameContext
{
public:
    GameContext();
    ~GameContext();
    GameContext(const GameContext&) = delete;
    GameContext& operator=(const GameContext&) = delete;
    GameContext(GameContext&&) = delete;
    GameContext& operator=(GameContext&&) = delete;

    [[nodiscard]] std::span<Kernel::ActorState, ActorPoolSize> Actors();
    [[nodiscard]] std::span<const Kernel::ActorState, ActorPoolSize> Actors() const;
    // Actors()[HeroIndex()], with no check, as the original reads it: actor 0 until the F3 03 names the hero.
    [[nodiscard]] Kernel::ActorState& Hero();
    [[nodiscard]] const Kernel::ActorState& Hero() const;
    // DAT_0743a170, the published hero, as a pool place: WinMain leaves it at 0 (0x4bafdf) and the F3 03 reply moves
    // it to HeroSlot's only after dressing it with 0x512a30 (0x4c4725). Nothing else writes it: on a second reply,
    // until then it is the previous hero, and after the return to the selection it stays on the game's place (Q-C213).
    [[nodiscard]] std::size_t HeroIndex() const;
    void SetHero(std::size_t index);
    // DAT_057678b0: the pool place the F3 03 reply picks for the hero, rand() % 400 (0x4c44d4, the only write; 06,
    // "La entrada al mundo", row 3). Each reply draws it again.
    [[nodiscard]] std::int32_t& HeroSlot();
    [[nodiscard]] const std::int32_t& HeroSlot() const;
    // 0x77f36d0, layer 1 of the hero's cell, in the .bss: 0 at start. MoveHero writes it (0x59e2ba), after the
    // counter. The objects' step (the roofs of 0x604ab0, 0x604bc4 and 0x604c06) and the leaves' (0x637082..0x6370e5)
    // read it, among others.
    [[nodiscard]] std::int32_t& HeroCellLayer();
    [[nodiscard]] const std::int32_t& HeroCellLayer() const;
    [[nodiscard]] Kernel::OwnCharacterRecord& OwnCharacter();
    [[nodiscard]] const Kernel::OwnCharacterRecord& OwnCharacter() const;
    // How many accesses hold the own record open ([0x7681eb4], 0xf08 bytes).
    [[nodiscard]] std::uint8_t& OwnRecordDepth();
    [[nodiscard]] const std::uint8_t& OwnRecordDepth() const;
    // How many accesses hold each Skill.bmd entry open, by skill.
    [[nodiscard]] std::array<std::uint8_t, 256>& SkillDepths();
    [[nodiscard]] const std::array<std::uint8_t, 256>& SkillDepths() const;
    [[nodiscard]] Kernel::CursorItem& Cursor();
    [[nodiscard]] const Kernel::CursorItem& Cursor() const;
    [[nodiscard]] Kernel::OwnInventory& Inventory();
    [[nodiscard]] const Kernel::OwnInventory& Inventory() const;
    [[nodiscard]] Kernel::WorldMap& Map();
    [[nodiscard]] const Kernel::WorldMap& Map() const;
    // DAT_006c9dd0, the current world. Whoever calls 0x61a560 writes it just before (05, "La carpeta de cada mapa"):
    // the login with 55 (06, "El login, al entrar") and the selection with 54 in 0x633f20 (06, "Al entrar"). That 54
    // stays in the world's load and in scene 5's wait, which runs with what the selection left until the F3 03 reply
    // writes the game's (06, "La entrada al mundo", step 1 and row 1).
    // The −1 before the first write is the one MuRet already used; the original's initial value is unread. With −1,
    // 0x511290 does not add the pet's shift (06, CL7.3 B).
    [[nodiscard]] Maps::MapId& CurrentMap();
    [[nodiscard]] const Maps::MapId& CurrentMap() const;
    // The composition root writes them at the start (App::GameClientOptions::encodings).
    [[nodiscard]] Kernel::TextEncodings& Encodings();
    [[nodiscard]] const Kernel::TextEncodings& Encodings() const;
    [[nodiscard]] Session::RuntimeStates& States();
    [[nodiscard]] const Session::RuntimeStates& States() const;

private:
    // On the heap: with the pool inside, a local WorldState (main.cpp, the tests) passed 900 KB and overflowed the
    // 1 MB stack of MSVC's Debug on Windows.
    std::unique_ptr<std::array<Kernel::ActorState, ActorPoolSize>> m_actors =
        std::make_unique<std::array<Kernel::ActorState, ActorPoolSize>>();
    std::size_t m_hero = 0;
    std::int32_t m_heroSlot = 0;
    std::int32_t m_heroCellLayer = 0;
    Kernel::OwnCharacterRecord m_own;
    std::uint8_t m_ownRecordDepth = 0;
    std::array<std::uint8_t, 256> m_skillDepths{};
    Kernel::CursorItem m_cursor;
    Kernel::OwnInventory m_inventory;
    Maps::MapId m_currentMap = Maps::NoMap;
    Kernel::TextEncodings m_encodings;
    std::unique_ptr<Session::RuntimeStates> m_states;
    Kernel::WorldMap m_map;
};
} // namespace Client::Kernel
