#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiFileInterface.h"
#include "Gui/GuiInput.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiSystemInterface.h"
#include "Gui/GuiTextures.h"
#include "Gui/Season1/Season1Elements.h"
#include "Gui/Season1/Season1Services.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// RmlUi's state is the process's: Rml::Initialise and Rml::Shutdown bracket one host's life.
bool s_hostAlive = false;

struct Window
{
    WindowId id{};
    GuiContext* context = nullptr;
    Render::CanvasTransform canvas;
    // Higher on top: the last frame's drawing order, or the opening order before a window is drawn.
    std::uint64_t order = 0;
};

// The canvas's area at the size it is drawn, in screen pixels.
Rml::Vector2i DimensionsOf(const Render::CanvasTransform& canvas)
{
    const Core::PixelSize area = canvas.AtDrawnSize().area;
    return {area.width, area.height};
}

// Pixels a reference unit, which is a dp: the 640 × 480 reference at the canvas's drawn size.
float UnitOf(const Render::CanvasTransform& canvas)
{
    return static_cast<float>(canvas.AtDrawnSize().area.height) / static_cast<float>(Render::ReferenceHeight);
}

// The same canvas on a screen of another size: ScreenLayout's grown one if it was that, else its plain one.
Render::CanvasTransform Follow(const Render::CanvasTransform& canvas, Core::PixelSize screen)
{
    const Render::ScreenLayout before = Render::ScreenLayout::For(canvas.screen);
    const Render::ScreenLayout after = Render::ScreenLayout::For(screen);
    const bool grown = canvas != before.Transform(canvas.canvas) && canvas == before.Grown(canvas.canvas);
    return grown ? after.Grown(canvas.canvas) : after.Transform(canvas.canvas);
}

// Over one of its documents' elements: not the context's root, nor a document's own body, which is its empty margin.
bool IsOverElement(Rml::Context& context)
{
    const Rml::Element* hover = context.GetHoverElement();
    return hover != nullptr && hover != context.GetRootElement() && hover != hover->GetOwnerDocument();
}

glm::ivec2 PixelOn(const Render::CanvasTransform& canvas, glm::vec2 pixel)
{
    return {static_cast<int>(std::floor(pixel.x)) - canvas.offsetX,
            static_cast<int>(std::floor(pixel.y)) - canvas.offsetY};
}
} // namespace

struct GuiHost::State
{
    State(GuiServices services, Core::PixelSize screenSize)
        : system(services.clock, services.log), files(services.skins),
          textures(services.textures, std::move(services.dataRoot), services.log), render(textures),
          season1(services.textures, std::move(services.fonts), services.log), contexts(season1), screen(screenSize)
    {
    }

    [[nodiscard]] Window* Find(WindowId id);
    // On top first.
    [[nodiscard]] std::vector<Window*> InputOrder();
    // The window's context at `canvas`'s size and unit, laid out again.
    void Place(Window& window, const Render::CanvasTransform& canvas);
    void ForgetTextures(WindowId id);

    GuiSystemInterface system;
    GuiFileInterface files;
    GuiTextures textures;
    GuiRenderInterface render;
    Season1Services season1;
    GuiContextInstancer contexts;
    Core::PixelSize screen;
    std::vector<Window> windows;
    std::uint32_t nextId = 1;
    std::uint64_t nextOrder = 1;
    // Shift, Ctrl and Alt at the last Key, as RmlUi's flags.
    int modifiers = 0;
    // Per button: its press was taken by a window, so its release is too (and a press the game got stays the game's).
    std::map<int, bool> pressTaken;
};

Window* GuiHost::State::Find(WindowId id)
{
    const auto found = std::ranges::find(windows, id, &Window::id);
    return found == windows.end() ? nullptr : &*found;
}

std::vector<Window*> GuiHost::State::InputOrder()
{
    std::vector<Window*> order;
    order.reserve(windows.size());
    for (Window& window : windows)
    {
        order.push_back(&window);
    }
    std::ranges::sort(order, [](const Window* a, const Window* b) { return a->order > b->order; });
    return order;
}

void GuiHost::State::Place(Window& window, const Render::CanvasTransform& canvas)
{
    window.canvas = canvas;
    window.context->SetCanvas(canvas);
    window.context->SetDimensions(DimensionsOf(canvas));
    window.context->SetDensityIndependentPixelRatio(UnitOf(canvas));
    window.context->Update();
}

void GuiHost::State::ForgetTextures(WindowId id)
{
    for (const std::string& source : render.TakeSources(id))
    {
        Rml::ReleaseTexture(source, &render);
    }
}

Core::Expected<std::unique_ptr<GuiHost>, std::string> GuiHost::Create(GuiServices services, Core::PixelSize screen)
{
    if (s_hostAlive)
    {
        return Core::Unexpected(std::string("another GuiHost is alive: RmlUi has one state per process"));
    }
    auto state = std::make_unique<State>(std::move(services), screen);
    Rml::SetSystemInterface(&state->system);
    Rml::SetFileInterface(&state->files);
    Rml::SetRenderInterface(&state->render);
    if (!Rml::Initialise())
    {
        return Core::Unexpected(std::string("RmlUi did not initialise (the log says why)"));
    }
    s_hostAlive = true;
    Rml::Factory::RegisterContextInstancer(&state->contexts);
    RegisterSeason1Elements();
    state->season1.Follow(screen);
    return std::unique_ptr<GuiHost>(new GuiHost(std::move(state)));
}

GuiHost::GuiHost(std::unique_ptr<State> state) : m_state(std::move(state)) {}

GuiHost::~GuiHost()
{
    // Destroys the contexts and releases every mesh and texture while the interfaces are still alive.
    Rml::Shutdown();
    s_hostAlive = false;
}

Core::Expected<WindowId, std::string> GuiHost::OpenDocument(std::string_view path)
{
    const WindowId id{m_state->nextId++};
    const std::string name = std::format("window-{}", static_cast<std::uint32_t>(id));
    const Render::CanvasTransform canvas =
        Render::ScreenLayout::For(m_state->screen).Transform(Render::Canvas::Stretch);
    // The host's instancer made it (GuiContextInstancer).
    auto* context = static_cast<GuiContext*>(Rml::CreateContext(name, DimensionsOf(canvas)));
    if (context == nullptr)
    {
        return Core::Unexpected(std::format("{}: RmlUi did not create its context", path));
    }
    context->SetCanvas(canvas);
    context->SetDensityIndependentPixelRatio(UnitOf(canvas));
    m_state->render.Enter(id);
    Rml::ElementDocument* document = context->LoadDocument(std::string(path));
    m_state->render.Leave();
    if (document == nullptr)
    {
        Rml::RemoveContext(name);
        m_state->ForgetTextures(id);
        return Core::Unexpected(std::format("{}: the document did not load (the log says why)", path));
    }
    // Show lays the document out, and a texture loaded then is the window's too.
    m_state->render.Enter(id);
    document->Show();
    m_state->render.Leave();
    m_state->windows.push_back(Window{.id = id, .context = context, .canvas = canvas, .order = m_state->nextOrder++});
    return id;
}

void GuiHost::Close(WindowId window)
{
    const Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return;
    }
    // A copy: the context's own name dies with it.
    const std::string name = open->context->GetName();
    Rml::RemoveContext(name);
    m_state->ForgetTextures(window);
    std::erase_if(m_state->windows, [window](const Window& each) { return each.id == window; });
}

void GuiHost::Resize(Core::PixelSize screen)
{
    m_state->screen = screen;
    m_state->season1.Follow(screen);
    for (Window& window : m_state->windows)
    {
        m_state->render.Enter(window.id);
        m_state->Place(window, Follow(window.canvas, screen));
        m_state->render.Leave();
    }
}

void GuiHost::Update()
{
    for (const Window& window : m_state->windows)
    {
        m_state->render.Enter(window.id);
        window.context->Update();
        m_state->render.Leave();
    }
}

void GuiHost::Render(WindowId window, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return;
    }
    open->order = m_state->nextOrder++;
    m_state->render.Enter(window, &list, {canvas.offsetX, canvas.offsetY});
    if (open->canvas != canvas)
    {
        m_state->Place(*open, canvas);
    }
    open->context->Render();
    m_state->render.Leave();
}

bool GuiHost::MouseMove(glm::vec2 pixel)
{
    bool taken = false;
    for (Window* window : m_state->InputOrder())
    {
        m_state->render.Enter(window->id);
        if (taken)
        {
            // Under a window that took the mouse: nothing of this one is hovered.
            window->context->ProcessMouseLeave();
        }
        else
        {
            const glm::ivec2 at = PixelOn(window->canvas, pixel);
            window->context->ProcessMouseMove(at.x, at.y, m_state->modifiers);
            taken = IsOverElement(*window->context);
        }
        m_state->render.Leave();
    }
    return taken;
}

bool GuiHost::MouseButton(Input::MouseButton button, bool down)
{
    const int index = ButtonIndexOf(button);
    if (!down)
    {
        // Every window gets the release, so none keeps a press; a click fires only where the press was taken.
        for (Window* window : m_state->InputOrder())
        {
            m_state->render.Enter(window->id);
            window->context->ProcessMouseButtonUp(index, m_state->modifiers);
            m_state->render.Leave();
        }
        return std::exchange(m_state->pressTaken[index], false);
    }
    for (Window* window : m_state->InputOrder())
    {
        m_state->render.Enter(window->id);
        window->context->ProcessMouseButtonDown(index, m_state->modifiers);
        const bool taken = IsOverElement(*window->context);
        m_state->render.Leave();
        if (taken)
        {
            m_state->pressTaken[index] = true;
            return true;
        }
    }
    m_state->pressTaken[index] = false;
    return false;
}

bool GuiHost::Wheel(float delta)
{
    for (Window* window : m_state->InputOrder())
    {
        if (IsOverElement(*window->context))
        {
            m_state->render.Enter(window->id);
            // RmlUi's positive is down: a notch forward scrolls up.
            window->context->ProcessMouseWheel(Rml::Vector2f(0.0f, -delta), m_state->modifiers);
            m_state->render.Leave();
            return true;
        }
    }
    return false;
}

bool GuiHost::Key(Input::Key key, bool down, const Input::InputState& input)
{
    m_state->modifiers = ModifiersOf(input);
    const Rml::Input::KeyIdentifier identifier = KeyIdentifierOf(key);
    if (identifier == Rml::Input::KI_UNKNOWN)
    {
        return false;
    }
    for (Window* window : m_state->InputOrder())
    {
        m_state->render.Enter(window->id);
        const bool passed = down ? window->context->ProcessKeyDown(identifier, m_state->modifiers)
                                 : window->context->ProcessKeyUp(identifier, m_state->modifiers);
        m_state->render.Leave();
        if (!passed)
        {
            return true;
        }
    }
    return false;
}
} // namespace Client::Gui
