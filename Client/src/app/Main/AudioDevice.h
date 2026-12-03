#pragma once

#include "App/Config.h"
#include "Audio/Sdl/SdlAudio.h"
#include "Core/Log.h"

#include <memory>

namespace Client::Main
{
// SDL's audio over the data folder, with the game's sounds and the config's sound and music switches; nullptr with the
// warning in the log, and the game goes on silent.
[[nodiscard]] std::unique_ptr<Audio::Sdl::SdlAudio> OpenAudio(const App::ClientConfig& config, Core::Log& log);
} // namespace Client::Main
