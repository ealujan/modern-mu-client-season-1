#include "Main/AudioDevice.h"

#include "App/Config.h"
#include "Audio/Sdl/SdlAudio.h"
#include "Core/Log.h"
#include "Sound/SoundCatalog.h"

#include <memory>
#include <utility>

namespace Client::Main
{
std::unique_ptr<Audio::Sdl::SdlAudio> OpenAudio(const App::ClientConfig& config, Core::Log& log)
{
    auto created =
        Audio::Sdl::SdlAudio::Create(*config.dataPath, Sound::GameSoundCatalog(), config.soundOnOff, config.musicOnOff);
    if (!created.HasValue())
    {
        log.Warning("{}", created.Error());
        return nullptr;
    }
    std::unique_ptr<Audio::Sdl::SdlAudio> audio = std::move(created).Value();
    if (const auto driver = audio->DriverName(); !driver.empty())
    {
        log.Info("el audio usa el controlador SDL {}", driver);
    }
    return audio;
}
} // namespace Client::Main
