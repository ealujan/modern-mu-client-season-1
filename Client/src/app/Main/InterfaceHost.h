#pragma once

#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiDevTools.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/ITextureStore.h"

#include <memory>
#include <optional>

// The game's one interface host (ADR 0036, spec 2026-12-12 § 5 and § 6): in a development build (MU_SKIN_FOLDER) the
// skins come from the repository's folder, --skin picks one and the skin tools are there; otherwise they come from
// inside the executable, and the skin is the build's.
namespace Client::Main
{
// Destroyed in reverse order: the tools, the host, then the files it read.
struct InterfaceHost
{
    std::unique_ptr<Gui::ISkinFiles> skins;
    std::unique_ptr<Gui::GuiHost> host;
    // Only in a development build.
    std::unique_ptr<Gui::GuiDevTools> tools;
};

// The files the skins come from in this build.
[[nodiscard]] std::unique_ptr<Gui::ISkinFiles> OpenSkinFiles();

// With a data folder, after the frame target, whose GUI draw list outlives the host. Every argument outlives it. An
// error goes to the log.
[[nodiscard]] std::optional<InterfaceHost> OpenInterfaceHost(const App::Startup& startup,
                                                             const App::SceneStartup& scenes,
                                                             Render::ITextureStore& textures, Core::IClock& clock,
                                                             Core::Log& log, Core::PixelSize screen);
} // namespace Client::Main
