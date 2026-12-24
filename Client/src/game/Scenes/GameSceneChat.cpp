#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/ChatWindows.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <string>
#include <utility>

// The chat's documents (interface step 6, family 5): opened at Enter, closed at Leave, with their ports for the HUD.
// Each is shown on its canvas at its point of the frame, and in a draw its document is drawn there, after the batch
// with the ported 2D before it and before what follows.
namespace Client::Scenes
{
namespace
{
// The canvas of a layer's document: the log's is stage 17's (Left in its window, LeftTop out of it) and the input's the
// HUD's; on the drawn screen's in a draw, the last drawn one's in a step.
Render::CanvasTransform CanvasOf(const GameFrame& frame, Chat::ChatLayer layer, const Chat::ChatViews& views)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    Render::Canvas canvas = Render::Canvas::Hud;
    if (layer == Chat::ChatLayer::Log)
        canvas = views.log.framed ? Render::Canvas::Left : Render::Canvas::LeftTop;
    return Render::ScreenLayout::For(screen).Transform(canvas);
}

Chat::ChatPorts ChatPortsOf(GameFrame& frame, GameGui::ChatWindows& windows)
{
    auto place = [&frame, &windows](const Chat::ChatViews& views, Chat::ChatLayer layer)
    { return windows.Place(views, layer, CanvasOf(frame, layer, views)); };
    auto show = [&frame, &windows](Chat::ChatLayer layer, const Chat::ChatViews& views)
    {
        const Render::CanvasTransform on = CanvasOf(frame, layer, views);
        windows.Show(layer, views, on);
        if (frame.canvas == nullptr)
            return;
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        canvas.flushSprites();
        windows.Draw(layer, on, canvas.gui);
        canvas.flushGui();
    };
    return Chat::ChatPorts{.place = std::move(place), .show = std::move(show)};
}
} // namespace

Core::Expected<void, std::string> OpenTheChat(GameFrame& frame)
{
    // The ports live in the world, which outlives the frame: clear them before the windows they capture go.
    CloseTheChat(frame);
    if (frame.context.gui == nullptr || frame.context.world == nullptr)
        return {};
    auto chat = GameGui::ChatWindows::Open(*frame.context.gui);
    if (!chat.HasValue())
        return Core::Unexpected("el chat no abre: " + chat.Error());
    frame.chatWindows = std::move(chat).Value();
    frame.context.world->States().chat.ports = ChatPortsOf(frame, *frame.chatWindows);
    return {};
}

void CloseTheChat(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        frame.context.world->States().chat.ports = {};
    frame.chatWindows.reset();
}
} // namespace Client::Scenes
