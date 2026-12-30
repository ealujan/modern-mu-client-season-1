#include "App/SceneStartup.h"

#include "App/Config.h"
#include "App/FontFiles.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FreeTypeRasterizer.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Tables/GameData.h"
#include "Tables/MendedNames.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::App
{
namespace
{
// Fonts that opened as the rasterizer interface, or the error naming the config's file (App/FontFiles.h).
template <typename Opened>
Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string> Wrapped(const ClientConfig& config,
                                                                                     Opened opened)
{
    if (!opened.HasValue())
    {
        return Core::Unexpected(FontOpenError(config, opened.Error()));
    }
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::move(opened).Value());
}
} // namespace

std::optional<SceneStartup> ReadSceneStartup(const ClientConfig& config, const SystemFontSearch& search, Core::Log& log)
{
    auto data = Tables::LoadGameData(*config.dataPath, config.dataText);
    if (!data.HasValue())
    {
        log.Error("{}", data.Error());
        return std::nullopt;
    }
    Tables::GameData& loaded = data.Value();
    if (loaded.items)
        Tables::MendTheNames(loaded.items->table);
    if (loaded.skills)
        Tables::MendTheNames(*loaded.skills);
    if (loaded.items && !loaded.items->checksumMatches)
    {
        log.Warning("Item.bmd: el checksum no coincide; se continúa con la tabla cargada");
    }
    // The face is a game text: it does not go to the log (App/FontFiles.h).
    const std::string_view face = loaded.text ? loaded.text->Record(0).value_or("") : "";
    auto fonts = ChooseFontFiles(config, face, search);
    if (!fonts.HasValue())
    {
        log.Error("{}", fonts.Error());
        return std::nullopt;
    }
    return SceneStartup{.data = std::move(data).Value(), .fonts = std::move(fonts).Value()};
}

Render::Frame::RasterizerFactory FontFactory(const ClientConfig& config, FontFiles files)
{
    return [&config, files = std::move(files)](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string> {
        return Wrapped(config,
                       Render::Text::FreeTypeRasterizer::Open(files.regular, files.bold, layout, files.fallbacks));
    };
}

Render::Text::SizedRasterizerFactory SizedFontFactory(const ClientConfig& config, FontFiles files)
{
    return [&config, files = std::move(files)](
               int pixelsPerEm) -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        return Wrapped(config, Render::Text::FreeTypeRasterizer::OpenAtEm(files.regular, files.bold, pixelsPerEm,
                                                                          files.fallbacks));
    };
}
} // namespace Client::App
