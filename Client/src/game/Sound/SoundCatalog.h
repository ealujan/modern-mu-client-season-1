#pragma once

#include "Audio/ISoundCatalog.h"
#include "Audio/SoundDefinition.h"
#include "GameApi.h"
#include "Maps/MapId.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Client::Sound
{
[[nodiscard]] GAME_API std::optional<Audio::SoundDefinition> FindSound(std::int32_t id);
[[nodiscard]] GAME_API std::optional<Audio::SoundDefinition> FindSound(std::int32_t id, std::string_view path);
[[nodiscard]] GAME_API std::span<const Audio::SoundDefinition> StartupSounds();
[[nodiscard]] GAME_API std::span<const Audio::SoundDefinition> WorldSoundsForMap(Maps::MapId map);
[[nodiscard]] GAME_API const Audio::ISoundCatalog& GameSoundCatalog();
} // namespace Client::Sound
