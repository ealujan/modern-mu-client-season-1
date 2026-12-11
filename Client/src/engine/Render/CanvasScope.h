#pragma once

#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"

// A piece of the 2D drawn on one canvas (ADR 0031): the batch's scaled quads and text go there until the scope ends,
// which gives back the canvas it found.
namespace Client::Render
{
class CanvasScope
{
public:
    CanvasScope(SpriteBatch& sprites, Canvas canvas)
        : CanvasScope(sprites, ScreenLayout::For(sprites.PixelScreen()).Transform(canvas))
    {
    }
    // A canvas ScreenLayout built for it, such as a grown one.
    CanvasScope(SpriteBatch& sprites, const CanvasTransform& canvas)
        : m_sprites(sprites), m_previous(sprites.ActiveCanvas())
    {
        m_sprites.SetCanvas(canvas);
    }
    ~CanvasScope()
    {
        m_sprites.SetCanvas(m_previous);
    }
    CanvasScope(const CanvasScope&) = delete;
    CanvasScope& operator=(const CanvasScope&) = delete;
    CanvasScope(CanvasScope&&) = delete;
    CanvasScope& operator=(CanvasScope&&) = delete;

private:
    SpriteBatch& m_sprites;
    CanvasTransform m_previous;
};
} // namespace Client::Render
