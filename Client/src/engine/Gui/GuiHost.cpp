#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiFileInterface.h"
#include "Gui/GuiInput.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiSystemInterface.h"
#include "Gui/GuiTextures.h"
#include "Gui/Season1/Season1Elements.h"
#include "Gui/Season1/Season1Services.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>
#include <RmlUi/Debugger/Debugger.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Gui
{
namespace
{
// RmlUi's state is the process's: Rml::Initialise and Rml::Shutdown bracket one host's life.
bool s_hostAlive = false;

// A model's list fields as the window's own copies, by field: the document cannot assign a variable it reads from the
// copy, and the copy is the game's list again at the next Changed.
using ListCopies = std::map<std::string, std::vector<std::string>>;

struct Window
{
    WindowId id{};
    GuiContext* context = nullptr;
    Rml::ElementDocument* document = nullptr;
    Render::CanvasTransform canvas;
    // Higher on top: the last frame's drawing order, or the opening order before a window is drawn.
    std::uint64_t order = 0;
    // What it was opened with, to open it again: the window's name ("opciones"; empty for OpenDocument's), its document
    // and its model, if it has one, with the handle of the data model bound to it.
    std::string name;
    std::string path;
    GuiModel* model = nullptr;
    Rml::DataModelHandle handle;
    // The window's copies of the model's list fields, which its data model binds in their place (BindModel).
    std::unique_ptr<ListCopies> lists = std::make_unique<ListCopies>();
    // The skin files its document read (GuiHost::OpenFiles).
    std::vector<std::string> files;
};

// Whether an RmlUi warning or error while a document loads makes the load fail.
enum class WarningsAre : std::uint8_t
{
    Logged,
    Errors,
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

std::string NotOpen(WindowId window)
{
    return std::format("no window {} is open", static_cast<std::uint32_t>(window));
}

glm::ivec2 PixelOn(const Render::CanvasTransform& canvas, glm::vec2 pixel)
{
    return {static_cast<int>(std::floor(pixel.x)) - canvas.offsetX,
            static_cast<int>(std::floor(pixel.y)) - canvas.offsetY};
}

// A data expression's argument as the game's value. Its numbers are doubles: a whole one is an int.
GuiValue ValueOf(const Rml::Variant& argument)
{
    switch (argument.GetType())
    {
    case Rml::Variant::BOOL:
        return argument.Get<bool>();
    case Rml::Variant::BYTE:
    case Rml::Variant::CHAR:
    case Rml::Variant::INT:
    case Rml::Variant::INT64:
    case Rml::Variant::UINT:
    case Rml::Variant::UINT64:
        return argument.Get<int>();
    case Rml::Variant::FLOAT:
    case Rml::Variant::DOUBLE:
    {
        const auto number = argument.Get<double>();
        const bool fitsAnInt = number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max();
        if (fitsAnInt && static_cast<double>(static_cast<int>(number)) == number)
        {
            return static_cast<int>(number);
        }
        return static_cast<float>(number);
    }
    default:
        return argument.Get<Rml::String>();
    }
}

// The field bound for reading only: no setter, so an assignment in the document (`data-value`, `data-checked` or
// `data-event-click="field = 1"`) changes nothing, and RmlUi logs a warning when it is tried. A list is bound to the
// window's copy of it.
void BindField(Rml::DataModelConstructor& constructor, const GuiBinding& binding, ListCopies& lists)
{
    std::visit(
        [&](auto* variable)
        {
            using Variable = std::remove_pointer_t<decltype(variable)>;
            if constexpr (std::is_same_v<Variable, std::vector<std::string>>)
            {
                constructor.Bind(binding.field, &(lists[binding.field] = *variable));
            }
            else
            {
                constructor.BindFunc(binding.field, [variable](Rml::Variant& value) { value = *variable; });
            }
        },
        binding.pointer);
}

// The window's copy of the list field, if it is one, as the game's list now.
void RefreshList(ListCopies& lists, const GuiModel& model, const std::string& field)
{
    const auto binding = std::ranges::find(model.Bindings(), field, &GuiBinding::field);
    if (binding == model.Bindings().end())
    {
        return;
    }
    if (const auto* const* list = std::get_if<std::vector<std::string>*>(&binding->pointer))
    {
        lists[field] = **list;
    }
}

// `model` as `context`'s data model: each field readable by the document and not writable, and each action queued on
// the model when a document calls it, for the game's step to take.
Rml::DataModelHandle BindModel(Rml::Context& context, GuiModel& model, ListCopies& lists)
{
    Rml::DataModelConstructor constructor = context.CreateDataModel(model.Name());
    if (!constructor)
    {
        return {};
    }
    constructor.RegisterArray<std::vector<std::string>>();
    for (const GuiBinding& binding : model.Bindings())
    {
        BindField(constructor, binding, lists);
    }
    for (const std::string& action : model.Actions())
    {
        constructor.BindEventCallback(
            action,
            [&model, action](Rml::DataModelHandle /*handle*/, Rml::Event& /*event*/, const Rml::VariantList& arguments)
            {
                GuiAction asked{.name = action, .arguments = {}};
                for (const Rml::Variant& argument : arguments)
                {
                    asked.arguments.push_back(ValueOf(argument));
                }
                model.Queue(std::move(asked));
            });
    }
    return constructor.GetModelHandle();
}
} // namespace

struct GuiHost::State
{
    State(GuiServices services, Core::PixelSize screenSize)
        : log(services.log), skins(services.skins), skin(std::move(services.skin)),
          system(services.clock, services.log), files(services.skins),
          textures(services.textures, std::move(services.dataRoot), services.log), render(textures),
          season1(services.textures, render, std::move(services.fonts), std::move(services.letters), services.log),
          contexts(season1), screen(screenSize)
    {
    }

    // Window `id`, on top, with the document at `path`, bound to `model` first if there is one; an error, and no
    // context left, if the document does not load. The textures it loaded are the id's either way.
    [[nodiscard]] Core::Expected<Window, std::string> Load(WindowId id, std::string name, std::string path,
                                                           GuiModel* model, WarningsAre warnings);
    // Window `id` with the document of `name` in the skin, or season1's if that one does not load (logged).
    [[nodiscard]] Core::Expected<Window, std::string> LoadSkinned(WindowId id, std::string_view name, GuiModel& model);
    // The window loaded, with the files read since KeepOpened, among the open ones; if it did not load, its textures
    // are given back and that is the error.
    [[nodiscard]] Core::Expected<WindowId, std::string> Add(WindowId id, Core::Expected<Window, std::string> loaded);
    // `fresh` where `old` was, on its canvas and at its place in the order; the debugger goes with it.
    void Replace(Window& old, Window fresh);
    // RmlUi's debugger loaded in `window`'s context, which it then debugs, shown or not: false, with the reason in the
    // log, if it does not start.
    [[nodiscard]] bool StartDebugger(const Window& window, bool shown);
    void StopDebugger();
    [[nodiscard]] Window* Find(WindowId id);
    // Season1's document stands where Open would try the skin's: the skin's did not load, or came after.
    [[nodiscard]] bool FellBack(const Window& window) const;
    // On top first.
    [[nodiscard]] std::vector<Window*> InputOrder();
    // The window's context at `canvas`'s size and unit, laid out again, with the mouse where it is.
    void Place(Window& window, const Render::CanvasTransform& canvas);
    // RmlUi's context hovers nothing until the mouse moves on it: a window that comes under a still mouse (opened,
    // reopened, moved) gets the mouse where it is, so the next press or wheel is its own.
    void PointAt(Rml::Context& context, const Render::CanvasTransform& canvas) const;
    void ForgetTextures(WindowId id);
    // The fields the windows' models changed, dirty in their data models; a model open in two windows, in both.
    void DirtyChangedFields();

    Core::Log& log;
    const ISkinFiles& skins;
    std::string skin;
    GuiSystemInterface system;
    GuiFileInterface files;
    GuiTextures textures;
    GuiRenderInterface render;
    Season1Services season1;
    GuiContextInstancer contexts;
    Core::PixelSize screen;
    std::vector<Window> windows;
    std::uint32_t nextId = 1;
    // Each load's context has its own name: a window reopened has a new one.
    std::uint32_t nextContext = 1;
    std::uint64_t nextOrder = 1;
    // The context RmlUi's debugger is loaded in, if it is.
    Rml::Context* debuggerIn = nullptr;
    // Shift, Ctrl and Alt at the last Key, as RmlUi's flags.
    int modifiers = 0;
    // The mouse at the last MouseMove, in screen pixels; none before the first.
    std::optional<glm::vec2> pointer;
    // Per button: its press was taken by a window, so its release is too (and a press the game got stays the game's).
    std::map<int, bool> pressTaken;
};

Window* GuiHost::State::Find(WindowId id)
{
    const auto found = std::ranges::find(windows, id, &Window::id);
    return found == windows.end() ? nullptr : &*found;
}

bool GuiHost::State::FellBack(const Window& window) const
{
    return window.model != nullptr && window.path != DocumentPath(skins, skin, window.name);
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
    PointAt(*window.context, canvas);
}

void GuiHost::State::PointAt(Rml::Context& context, const Render::CanvasTransform& canvas) const
{
    if (pointer.has_value())
    {
        const glm::ivec2 at = PixelOn(canvas, *pointer);
        context.ProcessMouseMove(at.x, at.y, modifiers);
    }
}

void GuiHost::State::ForgetTextures(WindowId id)
{
    for (const std::string& source : render.TakeSources(id))
    {
        Rml::ReleaseTexture(source, &render);
    }
}

void GuiHost::State::DirtyChangedFields()
{
    for (auto first = windows.begin(); first != windows.end(); ++first)
    {
        GuiModel* model = first->model;
        // Each model once, at its first window.
        if (model == nullptr || std::ranges::find(windows.begin(), first, model, &Window::model) != first)
        {
            continue;
        }
        for (const std::string& field : model->TakeChanged())
        {
            for (Window& window : windows)
            {
                if (window.model == model && window.handle)
                {
                    RefreshList(*window.lists, *model, field);
                    window.handle.DirtyVariable(field);
                }
            }
        }
    }
}

Core::Expected<Window, std::string> GuiHost::State::Load(WindowId id, std::string name, std::string path,
                                                         GuiModel* model, WarningsAre warnings)
{
    const std::string contextName = std::format("window-{}", nextContext++);
    const Render::CanvasTransform canvas = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Stretch);
    // The host's instancer made it (GuiContextInstancer).
    auto* context = static_cast<GuiContext*>(Rml::CreateContext(contextName, DimensionsOf(canvas)));
    if (context == nullptr)
    {
        return Core::Unexpected(std::format("{}: RmlUi did not create its context", path));
    }
    context->SetCanvas(canvas);
    context->SetDensityIndependentPixelRatio(UnitOf(canvas));
    auto lists = std::make_unique<ListCopies>();
    const Rml::DataModelHandle handle = model == nullptr ? Rml::DataModelHandle() : BindModel(*context, *model, *lists);
    // The document reads its style sheets and templates again, so its files are all it reads, also those another
    // window read first (OpenFiles).
    Rml::Factory::ClearStyleSheetCache();
    Rml::Factory::ClearTemplateCache();
    system.KeepProblems();
    render.Enter(id);
    Rml::ElementDocument* document = context->LoadDocument(path);
    render.Leave();
    const std::vector<std::string> problems = system.TakeProblems();
    if (document == nullptr || (warnings == WarningsAre::Errors && !problems.empty()))
    {
        Rml::RemoveContext(contextName);
        return Core::Unexpected(
            std::format("{}: {}", path, problems.empty() ? "the document did not load" : problems.front()));
    }
    // Show lays the document out, and a texture loaded then is the window's too; the context's update readies it for
    // the mouse, as its first frame's would.
    render.Enter(id);
    document->Show();
    context->Update();
    PointAt(*context, canvas);
    render.Leave();
    return Window{.id = id,
                  .context = context,
                  .document = document,
                  .canvas = canvas,
                  .order = nextOrder++,
                  .name = std::move(name),
                  .path = std::move(path),
                  .model = model,
                  .handle = handle,
                  .lists = std::move(lists),
                  .files = {}};
}

Core::Expected<Window, std::string> GuiHost::State::LoadSkinned(WindowId id, std::string_view name, GuiModel& model)
{
    const std::string path = DocumentPath(skins, skin, name);
    auto loaded = Load(id, std::string(name), path, &model, WarningsAre::Errors);
    const std::string fallback = DocumentPath(skins, Season1Skin, name);
    if (loaded.HasValue() || path == fallback)
    {
        return loaded;
    }
    log.Warning("{} opens instead of {}", fallback, loaded.Error());
    return Load(id, std::string(name), fallback, &model, WarningsAre::Errors);
}

Core::Expected<WindowId, std::string> GuiHost::State::Add(WindowId id, Core::Expected<Window, std::string> loaded)
{
    std::vector<std::string> opened = files.TakeOpened();
    if (!loaded.HasValue())
    {
        ForgetTextures(id);
        return Core::Unexpected(std::move(loaded).Error());
    }
    loaded.Value().files = std::move(opened);
    windows.push_back(std::move(loaded).Value());
    return id;
}

void GuiHost::State::Replace(Window& old, Window fresh)
{
    const bool debugged = old.context == debuggerIn;
    const bool shown = debugged && Rml::Debugger::IsVisible();
    if (debugged)
    {
        StopDebugger();
    }
    // A copy: the context's own name dies with it.
    const std::string name = old.context->GetName();
    Rml::RemoveContext(name);
    fresh.order = old.order;
    render.Enter(fresh.id);
    Place(fresh, old.canvas);
    render.Leave();
    old = std::move(fresh);
    if (debugged)
    {
        static_cast<void>(StartDebugger(old, shown));
    }
}

bool GuiHost::State::StartDebugger(const Window& window, bool shown)
{
    render.Enter(window.id);
    const bool started = Rml::Debugger::Initialise(window.context);
    if (started)
    {
        Rml::Debugger::SetVisible(shown);
    }
    render.Leave();
    if (!started)
    {
        log.Error("RmlUi's debugger did not start in {}", window.path);
        return false;
    }
    debuggerIn = window.context;
    return true;
}

void GuiHost::State::StopDebugger()
{
    if (debuggerIn != nullptr)
    {
        Rml::Debugger::Shutdown();
        debuggerIn = nullptr;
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

Core::Expected<WindowId, std::string> GuiHost::Open(std::string_view window, GuiModel& model)
{
    const WindowId id{m_state->nextId++};
    m_state->files.KeepOpened();
    return m_state->Add(id, m_state->LoadSkinned(id, window, model));
}

Core::Expected<WindowId, std::string> GuiHost::OpenDocument(std::string_view path)
{
    const WindowId id{m_state->nextId++};
    m_state->files.KeepOpened();
    return m_state->Add(id, m_state->Load(id, std::string(), std::string(path), nullptr, WarningsAre::Logged));
}

void GuiHost::Close(WindowId window)
{
    const Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return;
    }
    if (open->context == m_state->debuggerIn)
    {
        m_state->StopDebugger();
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

void GuiHost::Place(WindowId window, const Render::CanvasTransform& canvas)
{
    Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return;
    }
    m_state->render.Enter(window);
    m_state->Place(*open, canvas);
    m_state->render.Leave();
}

void GuiHost::Update()
{
    m_state->DirtyChangedFields();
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
    m_state->pointer = pixel;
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

bool GuiHost::Offer(const Input::InputEvent& event, const Input::InputState& input)
{
    using Kind = Input::InputEvent::Kind;
    switch (event.kind)
    {
    case Kind::Motion:
        static_cast<void>(MouseMove({event.x, event.y}));
        return false;
    case Kind::ButtonDown:
    case Kind::ButtonDoubleClick:
        return MouseButton(event.button, true);
    case Kind::ButtonUp:
        return MouseButton(event.button, false);
    case Kind::Wheel:
        return Wheel(event.wheel);
    case Kind::KeyDown:
    case Kind::KeyUp:
        return Key(event.key, event.kind == Kind::KeyDown, input);
    default:
        return false;
    }
}

std::vector<GuiWindowFiles> GuiHost::OpenFiles() const
{
    std::vector<GuiWindowFiles> open;
    for (const Window* window : m_state->InputOrder())
    {
        std::vector<std::string> art = m_state->render.SourcesOf(window->id);
        std::erase_if(art, [](const std::string& source) { return !IsDataSource(source); });
        open.push_back(GuiWindowFiles{.window = window->id,
                                      .skinFiles = window->files,
                                      .art = std::move(art),
                                      .fellBack = m_state->FellBack(*window)});
    }
    return open;
}

Core::Expected<void, std::string> GuiHost::ReloadStyle(WindowId window)
{
    const Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return Core::Unexpected(NotOpen(window));
    }
    m_state->system.KeepProblems();
    m_state->render.Enter(window);
    open->document->ReloadStyleSheet();
    m_state->render.Leave();
    const std::vector<std::string> problems = m_state->system.TakeProblems();
    if (!problems.empty())
    {
        return Core::Unexpected(std::format("{}: {}", open->path, problems.front()));
    }
    return {};
}

Core::Expected<void, std::string> GuiHost::Reopen(WindowId window)
{
    Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return Core::Unexpected(NotOpen(window));
    }
    m_state->files.KeepOpened();
    auto loaded = open->model == nullptr
                      ? m_state->Load(window, std::string(), open->path, nullptr, WarningsAre::Logged)
                      : m_state->LoadSkinned(window, open->name, *open->model);
    std::vector<std::string> opened = m_state->files.TakeOpened();
    if (!loaded.HasValue())
    {
        // With its files as they were: the save that mends the document opens it again.
        return Core::Unexpected(std::move(loaded).Error());
    }
    loaded.Value().files = std::move(opened);
    m_state->Replace(*open, std::move(loaded).Value());
    return {};
}

std::optional<std::int64_t> GuiHost::ArtStamp(std::string_view source) const
{
    return m_state->textures.Stamp(source);
}

void GuiHost::ReloadArt(std::string_view source)
{
    Rml::ReleaseTexture(std::string(source), &m_state->render);
}

bool GuiHost::ToggleDebugger()
{
    State& state = *m_state;
    if (state.debuggerIn != nullptr && Rml::Debugger::IsVisible())
    {
        Rml::Debugger::SetVisible(false);
        return false;
    }
    const std::vector<Window*> order = state.InputOrder();
    if (order.empty())
    {
        state.log.Warning("RmlUi's debugger shows in an open window, and none is open");
        return false;
    }
    if (state.debuggerIn == order.front()->context)
    {
        Rml::Debugger::SetVisible(true);
        return true;
    }
    state.StopDebugger();
    return state.StartDebugger(*order.front(), true);
}
} // namespace Client::Gui
