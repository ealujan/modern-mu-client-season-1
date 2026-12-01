#pragma once

#include "Tables/AddedEmotes.h"
#include "Tables/DialogTable.h"
#include "Tables/MonsterSkillTable.h"
#include "Tables/MoveRequirements.h"
#include "Tables/NpcNames.h"

#include <vector>

// The tables main.cpp copies from GameData into the session's states.
namespace Client::Tables
{
struct TablesState
{
    // 0x723c68 (+8, the list; +0xc, the count): movereq.bmd's destinations, which 0x448440 reads at load (0x61ccb0)
    // and the /move window walks in its step (0x448580) and drawing (0x448fa0).
    std::vector<MoveRequirement> moves{};
    // 0x7688ac0: Dialog.bmd's 200 dialogs. Empty, showing one aborts.
    DialogTable dialogs{};
    // 0x7681eb8 (CL9 milestone 2): NpcName(%s).txt's 512 names, which 0x54ebb0 looks up (the quest window's title,
    // 0x41be2c) and the creation's tail (0x5140c0) copies to the name. main.cpp copies them at 0x61ed05; without the
    // file they stay at 0.
    std::vector<NpcNameRecord> npcNames = std::vector<NpcNameRecord>(NpcNameCount);
    // MuRet's own emotes: the chat looks for their triggers and an action reply for the elf's.
    std::vector<AddedEmote> addedEmotes{};
    // [0x7437670]: the monsters' skills from MonsterSkill.bmd (0x54a440), which 0x4f92f0 reads (CL9 milestone 3,
    // phase 2c). Without the file, the .bss.
    MonsterSkillTable monsterSkills{};
};
} // namespace Client::Tables
