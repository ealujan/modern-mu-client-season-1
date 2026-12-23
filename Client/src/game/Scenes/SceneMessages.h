#pragma once

#include "Ui/MessageViews.h"

namespace Client::GameGui
{
class MessageWindows;
} // namespace Client::GameGui

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Render::Frame
{
struct SceneCanvas;
} // namespace Client::Render::Frame

// The messages' documents in a scene's draw (interface step 6, family 5): while one lives, Chat::DrawTheMessages shows
// and draws the scene's documents, on the canvas the batch is on, after the batch with the 2D before them and before
// what follows. Without windows (no GUI host), nothing is drawn.
namespace Client::Scenes
{
class ScopedMessagePorts
{
public:
    ScopedMessagePorts(Chat::ChatRuntime& chat, GameGui::MessageWindows* windows, Render::Frame::SceneCanvas& canvas);
    ~ScopedMessagePorts();
    ScopedMessagePorts(const ScopedMessagePorts&) = delete;
    ScopedMessagePorts& operator=(const ScopedMessagePorts&) = delete;
    ScopedMessagePorts(ScopedMessagePorts&&) = delete;
    ScopedMessagePorts& operator=(ScopedMessagePorts&&) = delete;

private:
    Chat::ChatRuntime& m_chat;
};
} // namespace Client::Scenes
