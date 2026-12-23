#include "Scenes/SceneMessages.h"

#include "Chat/ChatRuntime.h"
#include "Core/Expected.h"
#include "Gui/MessageWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/SpriteBatch.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Ui/MessageViews.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
ScopedMessagePorts::ScopedMessagePorts(Chat::ChatRuntime& chat, GameGui::MessageWindows* windows,
                                       Render::Frame::SceneCanvas& canvas)
    : m_chat(chat)
{
    if (windows == nullptr)
        return;
    m_chat.messagePorts.show =
        [windows, &canvas](Ui::MessageLayer layer, const Ui::MessagesView& view, bool /*inTheGame*/)
    {
        // The canvas the draw set for the layer (ADR 0031).
        const Render::CanvasTransform on = canvas.sprites.ActiveCanvas();
        windows->Show(layer, view, on);
        canvas.flushSprites();
        windows->Draw(layer, on, canvas.gui);
        canvas.flushGui();
    };
}

ScopedMessagePorts::~ScopedMessagePorts()
{
    m_chat.messagePorts = {};
}

Core::Expected<void, std::string> OpenTheMessages(GameFrame& frame)
{
    CloseTheMessages(frame);
    if (frame.context.gui == nullptr)
        return {};
    auto messages = GameGui::MessageWindows::Open(*frame.context.gui);
    if (!messages.HasValue())
        return Core::Unexpected("los mensajes no abren: " + messages.Error());
    frame.messages = std::move(messages).Value();
    return {};
}

void CloseTheMessages(GameFrame& frame)
{
    frame.messages.reset();
}
} // namespace Client::Scenes
