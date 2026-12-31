#pragma once

#include "GameApi.h"
#include "Render/SceneEffects.h"

// The options' experimental graphics ([Experimental] in the config): the scene with effects the original did not have,
// off until the player turns them on.
namespace Client::GameGui
{
struct OptionsView;

struct ModernGraphics
{
    bool on = false;
    // Which of them, each its own row.
    Render::SceneEffects effects = Render::EverySceneEffect;

    // What the renderer gets: none while they are off.
    [[nodiscard]] constexpr Render::SceneEffects Drawn() const
    {
        return on ? effects : Render::SceneEffects{};
    }
    friend constexpr bool operator==(const ModernGraphics&, const ModernGraphics&) = default;
};

[[nodiscard]] GAME_API ModernGraphics ModernGraphicsOf(const OptionsView& view);
GAME_API void ShowModernGraphics(const ModernGraphics& graphics, OptionsView& view);
} // namespace Client::GameGui
