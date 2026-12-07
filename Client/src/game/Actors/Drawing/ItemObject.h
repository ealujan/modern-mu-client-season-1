#pragma once

#include "Core/IClock.h"
#include "GameApi.h"
#include "Models/ObjectState.h"
#include "Tables/ModelSlot.h"

#include <cstddef>

// 0x607b60: the object an item's model starts with, wherever an item is built as a model: on the floor (0x608350), in
// what hangs from a character (0x509340), in the UI (0x5e0720) and in the effects that carry an item (0x52d3e0).
namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Actors::Drawing
{
struct ItemObject
{
    // 0x607beb..0x607bfd and 0x607f14..0x607f52.
    float scale = 0.8f;
    // Without the lights 0x60b3d0 writes after it.
    Models::ObjectState state;
};

// How many rand() 0x607b60 draws for `model`: one for Sword15 and Staff08, two for Staff06 and Shield15, none for the
// rest.
[[nodiscard]] GAME_API std::size_t ItemObjectRandomCount(Tables::ModelSlot model);

// 0x607b60 for `model` at `clock`, with `randoms` as the rand() it draws, in order.
[[nodiscard]] GAME_API ItemObject ItemObjectOf(Tables::ModelSlot model, Core::Duration clock,
                                               Models::ObjectRandoms randoms);

// ItemObjectOf with its ItemObjectRandomCount(model) rand() drawn from `random`.
[[nodiscard]] GAME_API ItemObject DrawItemObject(Tables::ModelSlot model, Core::Duration clock, Crt::CrtRandom& random);
} // namespace Client::Actors::Drawing
