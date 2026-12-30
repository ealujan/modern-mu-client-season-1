#include "Main/InterfaceHost.h"

#include "Assets/ArtSampling.h"

#include "App/SceneStartup.h"
#include "App/SkinBuild.h"
#include "App/Startup.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiDevTools.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/ITextureStore.h"

#if MU_SKIN_FOLDER
#include "Core/PathText.h"

#include <filesystem>
#else
#include "Main/EmbeddedSkins.h"
#endif

#include <memory>
#include <optional>
#include <string>
#include <utility>

#ifndef MU_SKIN
#error "MU_SKIN comes from Main's CMake"
#endif

namespace Client::Main
{
#if MU_SKIN_FOLDER
// The repository's skins, where the build was configured (CMake's paths are UTF-8).
std::unique_ptr<Gui::ISkinFiles> OpenSkinFiles()
{
    return std::make_unique<Gui::FolderSkinFiles>(Core::PathFromUtf8(MU_SKIN_ROOT).value_or(std::filesystem::path()));
}
#else
std::unique_ptr<Gui::ISkinFiles> OpenSkinFiles()
{
    return std::make_unique<Gui::EmbeddedSkinFiles>(EmbeddedSkins());
}
#endif

std::optional<InterfaceHost> OpenInterfaceHost(const App::Startup& startup, const App::SceneStartup& scenes,
                                               Render::ITextureStore& textures, Core::IClock& clock, Core::Log& log,
                                               Core::PixelSize screen)
{
    InterfaceHost gui{.skins = OpenSkinFiles(), .host = nullptr, .tools = nullptr};
    std::string skin = startup.commandLine.skin.value_or(MU_SKIN);
    log.Info("the interface's windows come from the skin {}", skin);
    if (!Gui::HasSkin(*gui.skins, skin))
    {
        log.Warning("the skins have no folder skins/{}: every window comes from season1", skin);
    }
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = textures,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = startup.config.dataPath.value_or(""),
                                                      .skins = *gui.skins,
                                                      .skin = std::move(skin),
                                                      .fonts = App::FontFactory(startup.config, scenes.fonts),
                                                      .letters = App::SizedFontFactory(startup.config, scenes.fonts),
                                                      .artSampling = Assets::SamplingOfArt},
                                     screen);
    if (!host.HasValue())
    {
        log.Error("{}", host.Error());
        return std::nullopt;
    }
    gui.host = std::move(host).Value();
    // Before the first window opens, so that none opens twice.
    gui.host->SetLanguage(startup.config.language);
    // constexpr: a player's build does not even name the tools' constructor.
    if constexpr (App::SkinFolderBuild)
    {
        gui.tools = std::make_unique<Gui::GuiDevTools>(*gui.host, *gui.skins, clock, log);
    }
    return gui;
}
} // namespace Client::Main
