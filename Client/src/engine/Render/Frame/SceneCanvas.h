#pragma once

#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/SceneLamp.h"
#include "Render/SceneMood.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/IWorldView.h"

#include <functional>
#include <vector>

// Given by IFrameTarget::BeginFrame, valid until its Present.
namespace Client::Render::Frame
{
struct SceneCanvas
{
    // Empty (SpriteBatch::Begin), with the state the previous frame left (Q-C75).
    Render::SpriteBatch& sprites;
    // In the same batch, with the current color and blend.
    ITextDrawer& text;
    IWorldView& world;
    Render::ModelBatch& models;
    // Empty at frame start; the GUI host writes the open windows' commands here.
    Render::GuiDrawList& gui;
    // 0x621a90, the end of the 2D: draws and empties `sprites` without touching its state. Goes before the 3D pass,
    // which draws separately: without it, the batch would come out on top of the world.
    std::function<void()> flushSprites;
    // The end of the 3D pass: draws and empties `models` with 0x620db0's state. Goes after the models and before the 2D
    // on top; the 2D turns depth off.
    std::function<void()> flushModels;
    // The GUI's point in the frame, after the 2D: draws the commands of `gui` and clears them (meshes stay).
    std::function<void()> flushGui;
    // The end of the 3D scene, the render scale's mark (MuMain's EndSceneGeometry): what was drawn before is the scene,
    // drawn at the render scale; what comes after is the interface, at the window's size. The first call of a frame
    // counts; a frame without one is drawn whole at the window's size.
    std::function<void()> endScene;
    // The drawing area in pixels: the original's W and H.
    Core::PixelSize screen;
    // The loop IClock's Now() at frame start. In Main it is SDL's, counting from MuRet's start: it moves the login sand
    // (Q-C65).
    Core::Duration frameClock{};
    // The lamps, fires and spells of this frame's scene, for a target that lights with them.
    std::vector<Render::SceneLamp> lamps{};
    Render::SceneMood mood{};

    // Picked by the drawing area alone, so it follows the size the window really got (ADR 0031).
    [[nodiscard]] Render::ScreenLayout Layout() const
    {
        return Render::ScreenLayout::For(screen);
    }
};
} // namespace Client::Render::Frame
