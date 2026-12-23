#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The Slide.bmd banner as plain data (interface step 6, family 5): what 0x46b090 draws of each queue, filled by
// FillTheSlides with the original's writes. The text in UTF-8, as the game composes it; its colour comes as content.
namespace Client::Ui
{
// A black strip from the left edge.
struct SlideStripView
{
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    int alpha = 0;
};

// One drawn queue.
struct SlideQueueView
{
    // The queue's opacity, 0 to 205.
    int opacity = 0;
    // The line above the text, the one below it and the band.
    SlideStripView above;
    SlideStripView below;
    SlideStripView band;
    // Not while the queue fades out with nothing left to scroll. A forced queue draws its text, even an empty one.
    bool textShown = false;
    std::string text;
    // Where the text starts; to the left of the screen it is clipped (0x467060's mode 6).
    int clipLeft = 0;
    int top = 0;
    bool bold = false;
    // 0xAABBGGRR.
    std::uint32_t textColor = 0;
};

struct SlidesView
{
    // In the order 0x46b090 draws them.
    std::vector<SlideQueueView> queues;
};

// What the HUD asks of the banner's document, which it cannot name (game/Gui is above it). Without one, the view is
// drawn by Ui/SlidesDrawing.
struct SlidesPorts
{
    // The view at stage 15, where the banner is drawn.
    std::function<void(const SlidesView&)> show;
};
} // namespace Client::Ui
