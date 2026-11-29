#pragma once

#include <cstddef>
#include <span>
#include <string>

// The SHA-256 of the originals a project's copies come from.
namespace Client::Project
{
// Lowercase hex.
[[nodiscard]] std::string Sha256Hex(std::span<const std::byte> bytes);
} // namespace Client::Project
