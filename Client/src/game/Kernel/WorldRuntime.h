#pragma once

#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "Audio/SoundId.h"
#include "GameApi.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldTextQueue.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/MouseState.h"
#include "Kernel/HeldModules.h"
#include "Kernel/ModelSounds.h"
#include "Kernel/CameraTour.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/ObjectCollapse.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/HudState.h"
#include "Kernel/NamedBone.h"
#include "Kernel/PetStats.h"
#include "Kernel/QueuedHealthBar.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The globals that survive scene changes, which Session holds (Session/HeldModules.cpp): the current world, the shared
// speed state and what the wait of the world entry needs (06, "La entrada al mundo", steps 1 to 4 and 6). They start at
// 0, like the original's .bss; the access counts of the protection table, which the original keeps beside each entry,
// MuRet sets to 0 without having read them (CL7.P, P-C22 c).
namespace Client::Kernel
{
// .data[0x6c8c5c] = 1e 00 00 00; the weather's other four fields are in the .bss.
inline constexpr std::int32_t InitialLeafCount = 30;

struct GAME_API WorldRuntime : RuntimeModules
{
    WorldRuntime();
    WorldRuntime(const WorldRuntime& other);
    WorldRuntime(WorldRuntime&& other);
    WorldRuntime& operator=(const WorldRuntime& other);
    WorldRuntime& operator=(WorldRuntime&& other);
    ~WorldRuntime();

    // 0x41ed10: the request goes to Sound through the port, and lastSoundId keeps it (CL10).
    void RequestSound(Audio::SoundId id, std::optional<glm::vec3> origin = std::nullopt, bool loop = false)
    {
        lastSoundId = id;
        if (sounds != nullptr)
            sounds->Request(id, origin, loop);
    }
    void StopSound(Audio::SoundId id, bool rewind)
    {
        if (sounds != nullptr)
            sounds->Stop(id, rewind);
    }
    void SetSoundVolume(std::uint8_t level)
    {
        if (sounds != nullptr)
            sounds->SetEffectsVolume(level);
    }
    // Q-C180/Q-C27: the first data notice that asked for WM_DESTROY. It lasts even if Poll fails; main shows the modal
    // before closing. Unsupported-map and errors without a notice do not write it.
    std::optional<std::string>& fatalDataMessage;
    HudState& hud;
    MouseState& mouse;
    // The five mouse selectors start at -1 in the .data.
    std::array<std::int32_t, 5>& selectedTargets;
    ChosenNpc& chosenNpc;
    // 0x723c18: the 3D texts' queue (WorldTexts.h). 0x4381f0 fills it from the characters' body (0x4fd603, the 0xc5)
    // and its drawing (0x4383f0) empties it each game frame.
    WorldTextQueue& worldTexts;
    std::optional<Audio::SoundId>& lastSoundId;
    // 0x7d365a0, .bss 0. 0x6061c0 reads the retained count before 0x60657a; 0x6063d0 produces it only for Icarus,
    // Chaos Castle and the siege. Kalima keeps 0 after the successful pass's reset.
    std::int32_t& objectSelectionCount;
    // Crywolf's part that the load, its objects and its leaves read and write.
    CrywolfGlobals& crywolf;
    // The camera tour ([0x6e5904], Events/Crywolf/CameraTour.h).
    CameraTour& cameraTour;
    // The object collapse that the events' packets request (Events/ObjectCollapse.h).
    ObjectCollapse& objectCollapse;
    // 0x77f3b6b (.bss 0): the serial number entry, set by 94 with type 2 (0x4dd919) and cleared by SendMove (0x56b72a)
    // and its window's close button (0x5e74b6); 94 with another type leaves it as it is. Read by the WndProc's Enter
    // (0x4b5616 and 0x4b8888) and, with 0x6c7b8c at 0, its keys (Events/EventChipWindow.h).
    bool& serialEntry;
    CastleSiegeFlags& castleFlags;
    GuildBattle& guildBattle;
    // The NPC windows' grids (the shop's and the warehouse's, the chaos box and the trainer's box) and the chaos box's
    // mix state, which the inventory's moves, the tooltips and the windows read.
    NpcGrids& npcGrids;
    // The warehouse's lock and the move waiting for its password.
    WarehouseLock& warehouseLock;
    // DAT_07d3a101, the world loaded: at 0, the game step leaves at 0x636db5 and its drawing returns 0 at 0x6371a6,
    // without reading the counter. The selection's load of 54 (0x633f30, inside 0x633f20) and the game step with state
    // 0x3d (0x636dac) set it to 1, and only the F1 02 to 0 (0x4c2f39 with 2 and 0x4c38f9 with 1, which MuRet follows:
    // ApplyReturnToSelection). The login also sets it to 1 when it loads 55 (0x6349ab); MuRet does not write it there
    // because the game, its only ported reader, always comes after 0x633f20.
    bool& drawingEnabled;
    // DAT_006d5dc8 written by a packet: the F1 02 with 1 sets 4 (0x4c363f) while the network is read, and the
    // original's next step is already the selection's. MuRet leaves it here and the SceneManager takes it after the
    // Poll (main.cpp) and enters it on its next step. Empty, nobody asked for it.
    std::optional<Kernel::SceneId>& orderedScene;
    // DAT_07d3a13e: whether the world's load (0x6356f0) already set up the counter and uploaded its textures. The
    // selection clears it just before going to scene 3 (0x633efe, 0x634469, 0x634631) and 0x6356f0 sets it
    // (0x635980). Nothing else writes it.
    std::uint8_t& loadingOnceFlag;
    // 0x723960: what the A9 writes for each pet (0x421db0 and 0x4221d0, Protocol/Pets/PetInfo.h), by type: 0 the
    // raven and 1 the horse. 0x420cd0 zeroes the three. The horse's level ([0x72397c]) is read by 0x4225d0 (the low
    // byte) and 0x422930; the raven's ([0x723968]) by the leadership requirement of 0x1a5 (0x5bf027) and 0x422930.
    std::array<PetStats, PetStatsCount>& pets;
    // 0x723914, 0x723918 and 0x72391c: which item the pets' tooltip (0x422990) asked the A9 for.
    PetTooltipQuery& petTooltipQuery;
    // [0x5767964] (.bss, 0): the place of the last one that hit. The 18 with actions 0x78 and 0x79 (0x4cb849), the
    // 0x19 (0x4cce7d) and the 0x69 (0x4cc2e1) write it with the source, but only if they find the target (0x4cce68,
    // 0x4cc2c0), and the 0x1A (0x4cedf7) always; the place they write is 400 if they do not find whom they look for.
    // Only the D7 that hits the hero with the shield reads it (0x4cb32f, Actors::RaiseTheShield).
    std::int32_t& lastAttacker;
    // [0x5767948]: one state for H3's shot and H4's skills.
    std::uint32_t& lastShotSkill;
    // +0xaa..+0xbc of [0x5769ad8]'s models: what 0x612c80 wrote from each monster's creation (0x612d90,
    // MonsterSounds.h), which 0x4f4a10 and 0x4f5660 read (CL9 milestone 3, phase 2c). Never cleared: nothing else
    // writes those WORDs, and a model that is freed keeps its own.
    ModelSoundTable& modelSounds;
    // 0x7239a8: the health bars' queue, a std::deque of 0x1000-byte blocks that 0x42a2b0 fills from the characters'
    // step (the 0x1a8 with +0x93 below 5) and 0x42a4d0 empties half at a time in the HUD (Scenes/HealthBars.h). Only
    // those two and its static constructor (0x4293d0) touch it: a map change does not clear it.
    std::deque<QueuedHealthBar>& healthBars;
    // [0x6e5640]: the characters' named bones (0x401000). 0x4011c0 removes the one of the same character and name
    // before adding the new one; 0x401410 (from 0x401040, at 0x512870, 0x510ff0 and 0x510f70) removes all of a
    // character's. In what order their reader walks them, unread (CL11).
    std::vector<NamedBone>& namedBones;
    // The music and the WAVs a map or a model registers; the requests go through `sounds`.
    Audio::IPlayback*& audio;
    Kernel::ISoundRequests*& sounds;
    Audio::MusicPlayer& music;

private:
    explicit WorldRuntime(std::unique_ptr<Session::RuntimeStates> states);
};
} // namespace Client::Kernel
