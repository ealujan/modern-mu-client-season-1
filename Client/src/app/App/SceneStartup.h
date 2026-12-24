#pragma once

#include "App/Config.h"
#include "App/FontFiles.h"
#include "Core/Log.h"
#include "Render/Frame/SceneText.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Tables/GameData.h"

#include <optional>

// What WinMain reads before scene 1 (0x61ee30): Text.bmd (0x4b9b9f), the tables and, with text 0 as the face, the font
// files (App::ChooseFontFiles). Main reads it with a data folder, before the window; an error stops it there.
namespace Client::App
{
struct SceneStartup
{
    Tables::GameData data;
    FontFiles fonts;
};

// `search` is the platform's system font search: without [Video] FontFile, the face is looked up there, and an empty
// one makes ChooseFontFiles' error say the client does not look the face up. Each error goes to the log.
[[nodiscard]] std::optional<SceneStartup> ReadSceneStartup(const ClientConfig& config, const SystemFontSearch& search,
                                                           Core::Log& log);

// The fonts of `files` for each screen width (Render/Frame/SceneText.h). If they do not open, FontOpenError's error:
// without [Video] FontFile, the path came from the search and does not go to the log. `config` outlives it.
[[nodiscard]] Render::Frame::RasterizerFactory FontFactory(const ClientConfig& config, FontFiles files);

// The fonts of `files` at the pixels per em a skin's mu-letter-size asks for (Gui/Season1/MuText.h), with
// FontFactory's errors.
[[nodiscard]] Render::Text::SizedRasterizerFactory SizedFontFactory(const ClientConfig& config, FontFiles files);
} // namespace Client::App
