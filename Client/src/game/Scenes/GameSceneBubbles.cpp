#include "Scenes/SceneBubbles.h"

#include "Ui/GameHudContext.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "Core/Expected.h"
#include "Gui/BubbleWindows.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
} // namespace

ScopedHeadPorts::ScopedHeadPorts(Chat::ChatRuntime& chat, GameGui::BubbleWindows* windows,
                                 Render::Frame::SceneCanvas& canvas, const Ui::GameHudContext& hud)
    : m_chat(chat)
{
    if (windows == nullptr)
        return;
    m_chat.bubblePorts.show = [windows, &canvas, &hud](const Chat::BubblesView& view)
    {
        const Render::CanvasTransform on = hud.canvas;
        windows->ShowTheBubbles(view, on);
        windows->DrawTheBubbles(on, canvas.gui);
        FlushWhatItDrew(canvas);
    };
    m_signs.show = [windows, &canvas, &hud](const PersonalShop::ShopSignsView& view)
    {
        const Render::CanvasTransform on = hud.canvas;
        windows->ShowTheSigns(view, on);
        windows->DrawTheSigns(on, canvas.gui);
        FlushWhatItDrew(canvas);
    };
}

ScopedHeadPorts::~ScopedHeadPorts()
{
    m_chat.bubblePorts = {};
}

const PersonalShop::ShopSignsPorts& ScopedHeadPorts::Signs() const
{
    return m_signs;
}

Core::Expected<void, std::string> OpenTheHeads(GameFrame& frame)
{
    CloseTheHeads(frame);
    if (frame.context.gui == nullptr)
        return {};
    auto heads = GameGui::BubbleWindows::Open(*frame.context.gui);
    if (!heads.HasValue())
        return Core::Unexpected("los globos y los carteles no abren: " + heads.Error());
    frame.heads = std::move(heads).Value();
    return {};
}

void CloseTheHeads(GameFrame& frame)
{
    frame.heads.reset();
}
} // namespace Client::Scenes
