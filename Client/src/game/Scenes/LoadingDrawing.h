#pragma once

#include "Assets/SceneTextures.h"
#include "FrontEnd/LoadingViews.h"
#include "GameApi.h"
#include "Render/SpriteBatch.h"

// The loading screens drawn from their views, as their Render drew them (front end Task 7): ported drawing, until the
// loading documents draw it (front end Task 8). The caller sets the center canvas.
namespace Client::Scenes
{
// The normal blend (0x620a00(1)), the five images in 0x65f200's order and the bar with the advance.
GAME_API void DrawLoading(const FrontEnd::LoadingView& view, const Assets::SceneTextures& textures,
                          Render::SpriteBatch& sprites);

// The normal blend and the four tiles of 0x640c10's mosaic.
GAME_API void DrawWorldLoading(const FrontEnd::WorldLoadingView& view, const Assets::SceneTextures& textures,
                               Render::SpriteBatch& sprites);
} // namespace Client::Scenes
