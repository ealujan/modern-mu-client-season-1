#include "Main/TextInputFollower.h"

#include "Core/Log.h"
#include "Platform/Sdl/Window.h"

namespace Client::Main
{
TextInputFollower::TextInputFollower(Platform::Sdl::Window& window, Core::Log& log)
    : m_window(window), m_log(log), m_on(window.TextInputActive())
{
}

void TextInputFollower::Follow(bool wanted)
{
    if (wanted == m_on)
    {
        return;
    }
    m_on = wanted;
    const auto switched = wanted ? m_window.StartTextInput() : m_window.StopTextInput();
    if (!switched.HasValue())
    {
        m_log.Warning("{}: {}", switched.Error(),
                      wanted ? "la ventana de la cuenta no va a recibir lo tecleado"
                             : "el texto tecleado queda prendido");
    }
}
} // namespace Client::Main
