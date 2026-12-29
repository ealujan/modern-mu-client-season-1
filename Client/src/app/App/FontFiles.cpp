#include "App/FontFiles.h"

#include "App/Config.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "Render/Text/FallbackFaces.h"

#include <array>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::App
{
Core::Expected<FontFiles, std::string> ChooseFontFiles(const ClientConfig& config, std::string_view face,
                                                       const SystemFontSearch& search)
{
    if (config.fontFile.has_value())
    {
        return FontFiles{.regular = *config.fontFile, .bold = config.boldFontFile};
    }
    if (!search)
    {
        return Core::Unexpected(std::string("falta [Video] FontFile en muret-client.ini: FreeType necesita la ruta de "
                                            "una fuente TrueType, y en este sistema el cliente no la busca"));
    }
    std::optional<std::filesystem::path> regular;
    if (!face.empty())
    {
        regular = search(face, false);
    }
    if (!regular.has_value())
    {
        return Core::Unexpected(
            std::string("falta [Video] FontFile en muret-client.ini: la cara que pide el texto 0 de "
                        "Text.bmd no está en las fuentes del sistema"));
    }
    std::optional<std::filesystem::path> bold = config.boldFontFile;
    if (!bold.has_value())
    {
        bold = search(face, true);
    }
    return FontFiles{.regular = std::move(*regular), .bold = std::move(bold)};
}

std::shared_ptr<const Render::Text::FallbackFaces> ReadFallbackFaces(const Gui::ISkinFiles& files, Core::Log& log)
{
    struct ShippedFace
    {
        std::string_view name;
        bool bold;
    };
    constexpr std::array ShippedFaces{ShippedFace{.name = "DejaVuSans.ttf", .bold = false},
                                      ShippedFace{.name = "DejaVuSans-Bold.ttf", .bold = true}};
    Render::Text::FallbackFaces faces;
    for (const ShippedFace& shipped : ShippedFaces)
    {
        const std::string path = std::format("skins/{}/{}", Gui::Season1Skin, shipped.name);
        std::optional<std::string> file = files.Read(path);
        if (!file.has_value())
        {
            log.Warning("the font {} is missing: a letter that the game's font lacks may not be drawn", path);
            continue;
        }
        faces.push_back(Render::Text::FallbackFace{.file = std::move(*file), .bold = shipped.bold});
    }
    return std::make_shared<const Render::Text::FallbackFaces>(std::move(faces));
}

std::string FontOpenError(const ClientConfig& config, std::string_view error)
{
    if (config.fontFile.has_value())
    {
        return std::string(error);
    }
    return "la fuente del sistema para la cara del texto 0 de Text.bmd no se pudo abrir con FreeType: "
           "dé [Video] FontFile en muret-client.ini";
}
} // namespace Client::App
