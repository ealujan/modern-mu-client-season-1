#pragma once

#include "Maps/MapId.h"
#include "Render/SceneMood.h"

namespace Client::Scenes
{
// MuRet's: the colors each map's scene is graded with.
[[nodiscard]] constexpr Render::SceneMood MapMoodOf(Maps::MapId map)
{
    if (Maps::IsKalimaMap(map))
        return {.air = {0.20f, 0.30f, 0.34f}, .airMost = 0.28f, .shadow = {0.42f, 0.47f, 0.55f}};
    switch (map)
    {
    case Maps::LorenciaMap:
        return {.air = {0.50f, 0.56f, 0.64f}, .airMost = 0.22f};
    case Maps::DungeonMap:
        return {.air = {0.16f, 0.20f, 0.28f}, .airMost = 0.30f, .shadow = {0.46f, 0.48f, 0.56f}, .exposure = 1.25f};
    case Maps::DeviasMap:
        return {.air = {0.70f, 0.78f, 0.90f},
                .airMost = 0.30f,
                .shadow = {0.50f, 0.56f, 0.70f},
                .exposure = 1.06f,
                .brightTint = {1.00f, 1.01f, 1.03f}};
    case Maps::NoriaMap:
        return {.air = {0.52f, 0.62f, 0.50f}, .airMost = 0.24f, .brightTint = {1.05f, 1.03f, 0.93f}};
    case Maps::LostTowerMap:
        return {.air = {0.34f, 0.15f, 0.12f}, .airMost = 0.30f, .shadow = {0.48f, 0.42f, 0.46f}};
    case Maps::AtlansMap:
        return {.air = {0.14f, 0.38f, 0.52f},
                .airMost = 0.38f,
                .shadow = {0.55f, 0.62f, 0.70f},
                .darkTint = {0.90f, 1.00f, 1.10f},
                .brightTint = {0.98f, 1.03f, 1.02f}};
    case Maps::TarkanMap:
        return {.air = {0.66f, 0.54f, 0.38f},
                .airMost = 0.30f,
                .shadow = {0.45f, 0.46f, 0.52f},
                .exposure = 1.08f,
                .brightTint = {1.06f, 1.02f, 0.94f}};
    case Maps::IcarusMap:
        return {.air = {0.16f, 0.26f, 0.42f}, .airMost = 0.22f, .exposure = 1.02f, .darkTint = {0.95f, 0.99f, 1.08f}};
    case Maps::AidaMap:
        return {.air = {0.40f, 0.54f, 0.56f}, .airMost = 0.28f};
    default:
        return {.air = {0.30f, 0.32f, 0.38f}, .airMost = 0.18f};
    }
}
} // namespace Client::Scenes
