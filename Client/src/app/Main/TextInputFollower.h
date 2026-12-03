#pragma once

#include "Core/Log.h"
#include "Platform/Sdl/Window.h"

// SDL's text input, on only while the scene asks for it (IScene::WantsTextInput): SDL3 asks to turn it on only when
// text is wanted, because it can show an IME or an on-screen keyboard and skip keys (SDL_keyboard.h), and the original
// only has a focused EDIT while the account is up.
namespace Client::Main
{
class TextInputFollower
{
public:
    // `window` and `log` outlive it.
    TextInputFollower(Platform::Sdl::Window& window, Core::Log& log);

    // Turns it on or off when the request changes. If SDL fails, one line to the log and no retry until the next
    // change: without it you can choose and cancel, but not type.
    void Follow(bool wanted);

private:
    Platform::Sdl::Window& m_window;
    Core::Log& m_log;
    bool m_on;
};
} // namespace Client::Main
