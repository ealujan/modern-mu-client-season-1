#pragma once

#include "Models/ModelId.h"

#include <cstdint>

// A row of the model table, as the original compares it: a stored word extended into a 32-bit register, with its sign
// or without it as each site reads it (ADR 0031). The items' slots are their codes plus 0x212 (Tables/ItemCode.h).
namespace Client::Tables
{
enum class ModelSlot : std::int32_t
{
};

[[nodiscard]] constexpr std::int32_t Number(ModelSlot slot) noexcept
{
    return static_cast<std::int32_t>(slot);
}

// The word a stored field keeps: the low 16 bits.
[[nodiscard]] constexpr std::uint16_t Word(ModelSlot slot) noexcept
{
    return static_cast<std::uint16_t>(Number(slot));
}

// The same word in a field that keeps it signed.
[[nodiscard]] constexpr std::int16_t SignedWord(ModelSlot slot) noexcept
{
    return static_cast<std::int16_t>(Word(slot));
}

// The reading with the sign (MOVSX): a stored 0xffff, no model, gives -1.
[[nodiscard]] constexpr ModelSlot SignedModelSlot(std::uint16_t word) noexcept
{
    return ModelSlot{static_cast<std::int16_t>(word)};
}

// A slot without a model: the stored word 0xffff (Kernel::NoItemModel) read without the sign, and with it.
inline constexpr ModelSlot NoModel{0xffff};
inline constexpr ModelSlot SignedNoModel{-1};

// The engine's key for the same slot: the low word the model library indexes by.
[[nodiscard]] constexpr Models::ModelId ModelIdOf(ModelSlot slot) noexcept
{
    return Models::ModelId{Word(slot)};
}
} // namespace Client::Tables
