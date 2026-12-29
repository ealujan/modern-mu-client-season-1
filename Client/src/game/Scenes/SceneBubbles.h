#pragma once

#include "Ui/GameHudContext.h"
#include "PersonalShop/ShopSignsView.h"

namespace Client::GameGui
{
class BubbleWindows;
} // namespace Client::GameGui

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Render::Frame
{
struct SceneCanvas;
} // namespace Client::Render::Frame

// The bubbles' and the shop signs' documents in the game scene's draw (interface step 6, family 5): while one lives,
// their ports show and draw them on the HUD's canvas (Ui::GameHudContext), over what came before them and under what
// follows; the signs in the colour and the blend that the last piece left (Ui::FramePaint). Without windows (no GUI
// host), nothing is drawn.
namespace Client::Scenes
{
class ScopedHeadPorts
{
public:
    // `chat` and `canvas` outlive it.
    ScopedHeadPorts(Chat::ChatRuntime& chat, GameGui::BubbleWindows* windows, Render::Frame::SceneCanvas& canvas,
                    const Ui::GameHudContext& hud);
    ~ScopedHeadPorts();
    ScopedHeadPorts(const ScopedHeadPorts&) = delete;
    ScopedHeadPorts& operator=(const ScopedHeadPorts&) = delete;
    ScopedHeadPorts(ScopedHeadPorts&&) = delete;
    ScopedHeadPorts& operator=(ScopedHeadPorts&&) = delete;

    // For Hud::ModuleStates::shopSigns.
    [[nodiscard]] const PersonalShop::ShopSignsPorts& Signs() const;

private:
    Chat::ChatRuntime& m_chat;
    PersonalShop::ShopSignsPorts m_signs;
};
} // namespace Client::Scenes
