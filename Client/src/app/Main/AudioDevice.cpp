#include "Main/AudioDevice.h"

#include "App/Config.h"
#include "Audio/Miniaudio/MiniaudioAudio.h"
#include "Core/Log.h"
#include "Sound/SoundCatalog.h"

#include <memory>
#include <utility>

namespace Client::Main
{
std::unique_ptr<Audio::Miniaudio::MiniaudioAudio> OpenAudio(const App::ClientConfig& config, Core::Log& log)
{
    auto created = Audio::Miniaudio::MiniaudioAudio::Create(*config.dataPath, Sound::GameSoundCatalog(),
                                                            config.soundOnOff, config.musicOnOff);
    if (!created.HasValue())
    {
        log.Warning("{}", created.Error());
        return nullptr;
    }
    std::unique_ptr<Audio::Miniaudio::MiniaudioAudio> audio = std::move(created).Value();
    audio->SetVolumes(config.volumes);
    if (const auto driver = audio->DriverName(); !driver.empty())
    {
        log.Info("el audio usa el controlador SDL {}", driver);
    }
    return audio;
}
} // namespace Client::Main
