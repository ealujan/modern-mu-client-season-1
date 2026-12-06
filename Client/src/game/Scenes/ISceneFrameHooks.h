#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Kernel/SceneId.h"
#include "Render/Frame/SceneCanvas.h"

#include <optional>
#include <string>

// What runs around every scene's frame, whatever the scene: the network, the order it gives, and what WinMain's loop
// (0x63945d) and 0x637700 do before and after the scene's own step and draw. The app implements it; the SceneManager
// calls it. An error stays in the SceneManager's Failure.
namespace Client::Scenes
{
class ISceneFrameHooks
{
public:
    virtual ~ISceneFrameHooks() = default;
    // Each Poll, also minimized and before Start: the packet queue of each turn of WinMain's loop (0x4e1d50). Without a
    // server, success without network. Its error is terminal.
    [[nodiscard]] virtual Core::Expected<void, std::string> PollNetwork() = 0;
    // After a PollNetwork that succeeded: the scene the network ordered (the F1 02 with 1, 0x4c363f), once.
    [[nodiscard]] virtual std::optional<Kernel::SceneId> TakeSceneOrder() = 0;
    // The draw's global prefix, once per frame, even if the scene holds the draw; the app decides which frames are
    // original.
    virtual void BeforeSceneFrame(Core::Duration now) = 0;
    // The end of each loop turn with the window not minimized, drawn or held, with a scene and without an error: the
    // tail of 0x63945d and the start of WinMain's next turn (P-C61).
    virtual void AfterSceneFrame(Core::Duration now) = 0;
    // Before each scene step: the step's time base advances (ADR 0030).
    virtual void BeforeSceneStep() = 0;
    // After each successful step, before the scene's request for another: the message clocks (0x637cf3 and 0x637cf8).
    [[nodiscard]] virtual Core::Expected<void, std::string> AfterSceneStep() = 0;
    // Before BeginFrame (0x6381bb..0x63835a), and after the scene's draw and before Present, with its canvas
    // (0x638586..0x6385da): the screenshot. With an error the frame is not presented.
    [[nodiscard]] virtual Core::Expected<void, std::string> BeforeSceneDraw() = 0;
    [[nodiscard]] virtual Core::Expected<void, std::string> AfterSceneDraw(Render::Frame::SceneCanvas& canvas) = 0;
};
} // namespace Client::Scenes
