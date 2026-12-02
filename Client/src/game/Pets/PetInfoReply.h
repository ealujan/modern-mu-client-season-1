#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Protocol::Pets
{
struct PetInfoReply;
} // namespace Client::Protocol::Pets

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Pets::In
{
// 0x4e4ca1: 0x421db0(type, kind, slot, level, experience), then 0x550d10 with the own record open. With the pet window
// open (0x420cc0), the hero's raven and the table with the horse's durability; otherwise the table with the label
// item's (0x787a518) unless the trainer is open and the slot is under 12, and with kind 0, 0xfe or 0xff, the hero's
// raven (slot 1) or the horse (slot 8: its level, its +8 on the hero and its option, 0x4225d0). A type of 3 or more,
// which the original writes outside 0x723960, is dropped whole (Q-C1208); without writing the table, only the 0x4221d0
// access. It cuts with the original's address at the raven's joints with 0xfe and 0xff (0x418390 and 0x418400, CL11)
// and where 0x550d10 cuts.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyPetInfo(const Protocol::Pets::PetInfoReply& reply,
                                                                      const Kernel::WorldEntryResources& resources);
} // namespace Client::Pets::In
