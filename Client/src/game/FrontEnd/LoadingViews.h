#pragma once

#include <cstdint>

// What the loading screens hold for a frame (front end Task 7): plain structs with no RmlUi type in them. Both screens
// are 800 × 600 designs on the center canvas; the scales are Render::DesignScale of each side, exact. season1's
// documents `cargando` and `cargando-mundo` draw them (front end Task 8; GameGui::FrontEndFields binds them).
namespace Client::FrontEnd
{
struct LoadingView
{
    float scaleX = 1.0f, scaleY = 1.0f;
    // 0x640580(actual, 10): 656 · actual / 10 in unsigned integers, the width of the bar.
    std::int32_t barWidth = 0;
};

struct WorldLoadingView
{
    float scaleX = 1.0f, scaleY = 1.0f;
};
} // namespace Client::FrontEnd
