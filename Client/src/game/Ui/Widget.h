#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Assets/SceneTextures.h"

#include <functional>

// What the login UI windows share (CL5.5): points and rectangles in framebuffer pixels, with y from the top, as the
// original's new UI keeps them (06 § Las ventanas de la UI nueva); the UI mouse, and the images in pixels. Each window
// is handled in the step, with CL3.3's edges, and drawn in the frame (Q-C81).
namespace Client::Ui
{
struct Point
{
    int x = 0;
    int y = 0;

    friend bool operator==(const Point&, const Point&) = default;
};

struct GAME_API Rect
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    // Like PtInRect: the left and top edges belong to the rectangle; the right and bottom ones do not.
    [[nodiscard]] bool Contains(Point point) const;
    // The mouse tests of the original that keep all four edges.
    [[nodiscard]] bool ContainsClosed(Point point) const;

    friend bool operator==(const Rect&, const Rect&) = default;
};

// The new UI's mouse (0x640940, question 12 of the CL5 plan): the last position of `input`, which already arrives in
// framebuffer pixels, truncated to the pixel and clamped to [0, W − 1] × [0, H − 1]. One that is not a number goes
// to 0.
[[nodiscard]] GAME_API Point MouseInPixels(const Input::InputState& input, Core::PixelSize screen);
// The same on a canvas (ADR 0031), whose area is the windows' screen: from its corner and clamped to its area, so a
// full-screen window keeps the mouse wherever it is on the window.
[[nodiscard]] GAME_API Point MouseInPixels(const Input::InputState& input, const Render::CanvasTransform& canvas);

// A full-screen window's darkening: black at `alpha` over the whole window, whatever canvas `sprites` is on, like the
// 2D's other fills (ADR 0031).
GAME_API void DarkenTheWholeScreen(Render::SpriteBatch& sprites, float alpha);

// A slot's texture buffer, for the images' UVs: in the client, the scene's SceneTextures::BufferSize.
using TextureSizes = std::function<Assets::TextureBufferSize(Render::TextureSlot)>;

// A window image: in pixels (fx = fy = 1), with the texture of `slot` and its buffer.
[[nodiscard]] GAME_API Render::UiImage PixelImage(Render::TextureSlot slot, Rect area,
                                                  Assets::TextureBufferSize buffer);
} // namespace Client::Ui
