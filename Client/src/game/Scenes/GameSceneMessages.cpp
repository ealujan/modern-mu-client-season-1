#include "Scenes/SceneMessages.h"

#include "Chat/ChatRuntime.h"
#include "Core/Expected.h"
#include "Gui/MessageWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Ui/MessageViews.h"

#include <memory>
#include <string>

namespace Client::Scenes
{
ScopedMessagePorts::ScopedMessagePorts(Chat::ChatRuntime& chat, GameGui::MessageWindows* windows,
                                       Render::Frame::SceneCanvas& canvas)
    : m_chat(chat)
{
    if (windows == nullptr)
        return;
    m_chat.messagePorts.show =
        [windows, &canvas](Ui::MessageLayer layer, const Ui::MessagesView& view, const Render::CanvasTransform& on)
    {
        windows->Show(layer, view, on);
        DrawInItsPlace(canvas, *windows, on, layer);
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
    if (auto opened = OpenInto(frame.messages, frame, "los mensajes no abren"); !opened.HasValue())
        return opened;
    return {};
}

void CloseTheMessages(GameFrame& frame)
{
    frame.messages.reset();
}
} // namespace Client::Scenes
