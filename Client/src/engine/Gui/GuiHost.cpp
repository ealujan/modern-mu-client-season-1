#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiFileInterface.h"
#include "Gui/GuiInput.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiModelBinding.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiSystemInterface.h"
#include "Gui/GuiTextures.h"
#include "Gui/GuiUnits.h"
#include "Gui/GuiWords.h"
#include "Gui/GuiZones.h"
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

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Debugger/Debugger.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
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
    Rml::ElementDocument* document = nullptr;
    Render::CanvasTransform canvas;
    // Higher on top: the last frame's drawing order, or the opening order before a window is drawn.
    std::uint64_t order = 0;
    // What it was opened with, to open it again: the window's name ("opciones"; empty for OpenDocument's), its document
    // and its model, if it has one, with the handle of the data model bound to it.
    std::string name;
    std::string path;
    GuiUnits units = GuiUnits::Reference;
    GuiModel* model = nullptr;
    Rml::DataModelHandle handle;
    // What its data model reads of the model: the copies of its lists and records, among others.
    std::unique_ptr<GuiModelBinding> binding = std::make_unique<GuiModelBinding>();
    // The skin files its document read (GuiHost::OpenFiles).
    std::vector<std::string> files;
    // Its document's zones at its last layout.
    GuiZones zones;
    // Its model changed after that layout.
    bool behind = false;
    // Whether its document may take input (OpenSet's Passes: it does not load if it would).
    GuiInput input = GuiInput::Takes;
    // The windows of an OpenSet share a set, from 1 on; 0 for the others. A set is reopened as one, and its windows
    // are season1's together (setFellBack: the skin brings one of them but its set did not load).
    std::uint32_t set = 0;
    bool setFellBack = false;
    // Whether the debugger may show in it.
    GuiDebugging debugging = GuiDebugging::Offered;
};

// The body's attribute of a document whose draws are joined (GuiMerge), with this value.
constexpr const char* MergeAttribute = "mu-merge";
constexpr std::string_view Merged = "true";

// What a window opened from memory shows when its skin does not bring its document: nothing, and no zone. Its body
// passes the mouse, as a set's documents do.
constexpr std::string_view EmptyDocument = "<rml><body style=\"pointer-events: none\"></body></rml>";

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

// Screen pixels a dp: a reference unit (the 640 × 480 reference at the canvas's drawn size), or an area pixel (the
// canvas's magnification).
float UnitOf(const Render::CanvasTransform& canvas, GuiUnits units)
{
    if (units == GuiUnits::AreaPixels)
    {
        return canvas.magnification;
    }
    return static_cast<float>(canvas.AtDrawnSize().area.height) / static_cast<float>(Render::ReferenceHeight);
}

// A screen pixel in the units of a window's document: its canvas's reference units, or its area's pixels.
glm::vec2 InUnits(const Render::CanvasTransform& canvas, GuiUnits units, glm::vec2 pixel)
{
    if (units == GuiUnits::Reference)
    {
        return canvas.ToReference(pixel);
    }
    return {(pixel.x - static_cast<float>(canvas.offsetX)) / canvas.magnification,
            (pixel.y - static_cast<float>(canvas.offsetY)) / canvas.magnification};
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

// The first element of the document, depth first, that takes the mouse (its computed pointer-events is not none), as a
// description of it for the log.
std::optional<std::string> ElementThatTakesTheMouse(Rml::Element& element)
{
    if (element.GetComputedValues().pointer_events() != Rml::Style::PointerEvents::None)
    {
        const std::string id = element.GetId();
        return std::format(
            "<{}{}{}> takes the mouse (pointer-events is not none), and a window that passes every press "
            "has no element that does",
            element.GetTagName(), id.empty() ? "" : "#", id);
    }
    for (int child = 0; child < element.GetNumChildren(); ++child)
    {
        if (std::optional<std::string> taken = ElementThatTakesTheMouse(*element.GetChild(child)))
        {
            return taken;
        }
    }
    return std::nullopt;
}

// What takes the mouse in a document of a window that passes every press; nothing for a window that takes input.
std::optional<std::string> TakenMouse(Rml::Element& document, GuiInput input)
{
    return input == GuiInput::Passes ? ElementThatTakesTheMouse(document) : std::nullopt;
}

// "skins/propia/" for "skins/propia/propia.rml": the folder a document's own files sit in; empty for a path with none.
std::string FolderOf(std::string_view path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string() : std::string(path.substr(0, slash + 1));
}

// "a", "a and b", "a, b and c".
std::string JoinNames(std::span<const std::string_view> names)
{
    std::string joined;
    for (std::size_t at = 0; at < names.size(); ++at)
    {
        if (at > 0)
        {
            joined += at + 1 == names.size() ? " and " : ", ";
        }
        joined += names[at];
    }
    return joined;
}

// The document at `path` (`source` is its text, if it is not a file) in `context`; its zones the model lacks warned.
Rml::ElementDocument* ReadDocument(Rml::Context& context, const std::string& path,
                                   std::optional<std::string_view> source, const GuiModel* model, GuiZones& zones)
{
    Rml::ElementDocument* document =
        source.has_value() ? context.LoadDocumentFromMemory(std::string(*source), path) : context.LoadDocument(path);
    if (document != nullptr && model != nullptr)
    {
        // A zone named outright is checked now, so the window does not open; one in a data-for, when its copy appears.
        zones.Know(model->Name(), model->Zones());
        zones.CheckNames(*document);
    }
    return document;
}

std::string NotOpen(WindowId window)
{
    return std::format("no window {} is open", static_cast<std::uint32_t>(window));
}

// The window's context updated (its data model's views, events, animations and layout), and its zones taken from
// that layout.
void UpdateContext(Window& window)
{
    window.context->Update();
    window.zones.Collect(*window.document);
    window.behind = false;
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
        : log(services.log), skins(services.skins), skin(std::move(services.skin)),
          words(services.skins, skin, services.log), system(services.clock, services.log), files(services.skins),
          textures(services.textures, std::move(services.dataRoot), services.skins, services.log,
                   std::move(services.artSampling)),
          render(textures, services.log),
          season1(services.textures, render, std::move(services.fonts), std::move(services.letters), services.log),
          contexts(season1), screen(screenSize)
    {
    }

    // Window `id`, on top, with the document at `path`, bound to `model` first if there is one; an error, and no
    // context left, if the document does not load. The textures it loaded are the id's either way.
    // With `input` Passes, a document with an element that takes the mouse does not load; `source`, if given, is the
    // document's text, read in place of the file at `path`.
    [[nodiscard]] Core::Expected<Window, std::string> Load(WindowId id, std::string name, std::string path,
                                                           GuiModel* model, GuiUnits units, WarningsAre warnings,
                                                           GuiInput input = GuiInput::Takes,
                                                           std::optional<std::string_view> source = std::nullopt);
    // Window `id` with the document of `name` in the skin, or season1's if that one does not load (logged).
    [[nodiscard]] Core::Expected<Window, std::string> LoadSkinned(WindowId id, std::string_view name, GuiModel& model,
                                                                  GuiUnits units);
    // The windows of an OpenSet (`ids`, one for each of `names`, in order) from the skin or, by the rule of OpenSet,
    // from season1: all or none, each with the files its documents read. `set` is their set's number.
    [[nodiscard]] Core::Expected<std::vector<Window>, std::string> LoadSet(std::span<const WindowId> ids,
                                                                           std::span<const std::string_view> names,
                                                                           GuiModel& model, GuiInput input,
                                                                           GuiUnits units, std::uint32_t set);
    // One attempt of LoadSet from `from`'s folder, where each document the folder lacks is an empty one (a folder of
    // season1 lacks none). The files each member read are added to `files`; the members loaded are given back if one
    // does not load.
    [[nodiscard]] Core::Expected<std::vector<Window>, std::string>
    LoadSetFrom(std::string_view from, std::span<const WindowId> ids, std::span<const std::string_view> names,
                GuiModel& model, GuiInput input, GuiUnits units, std::vector<std::vector<std::string>>& memberFiles);
    // The set `open` belongs to, loaded again and put where its windows were.
    [[nodiscard]] Core::Expected<void, std::string> ReopenSet(const Window& open);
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
    // The sources `window` loaded; for one that fell back, with every source that failed, as a source has one owner
    // (the last window to ask), which is not always the window that lacks it.
    [[nodiscard]] std::vector<std::string> ArtAskedBy(WindowId window, bool fellBack) const;
    // On top first.
    [[nodiscard]] std::vector<Window*> DrawnOrder();
    // Those the input reaches, on top first.
    [[nodiscard]] std::vector<Window*> InputOrder();
    // Whether input reaches the window: not one that passes every press, whatever its document says later (a class
    // the model sets, a list that fills), except the one RmlUi's debugger is shown in.
    [[nodiscard]] bool TakesInput(const Window& window) const;
    // The window's context at `canvas`'s size and unit, laid out again, with the mouse where it is.
    void Place(Window& window, const Render::CanvasTransform& canvas);
    // RmlUi's context hovers nothing until the mouse moves on it: a window that comes under a still mouse (opened,
    // reopened, moved, given the debugger) gets the mouse where it is, so the next press or wheel is its own.
    void PointAt(const Window& window) const;
    // Its model's changed fields, events, animations and layout.
    void Update(Window& window);
    // The window, updated if it is behind its model; none for an unknown one.
    [[nodiscard]] const Window* UpToDate(WindowId id);
    // With what was kept of its joined draws.
    void ForgetTextures(WindowId id);
    // Before a load: the style sheets, the templates and the skin art that did not load, so the document reads them
    // again. It reads all its files then, also those another window read first (OpenFiles), and art still missing is
    // warned again.
    void ForgetWhatWasRead();
    // The fields `model` changed, dirty in every window it is open in, which are then behind.
    void DirtyChangedFieldsOf(GuiModel* model);

    Core::Log& log;
    const ISkinFiles& skins;
    std::string skin;
    // Before the contexts, whose documents read them.
    GuiWords words;
    GuiSystemInterface system;
    GuiFileInterface files;
    GuiTextures textures;
    GuiRenderInterface render;
    Season1Services season1;
    GuiContextInstancer contexts;
    Core::PixelSize screen;
    std::vector<Window> windows;
    std::uint32_t nextId = 1;
    std::uint32_t nextSet = 1;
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
    if (window.set != 0)
    {
        return window.setFellBack;
    }
    return window.model != nullptr && window.path != DocumentPath(skins, skin, window.name);
}

std::vector<std::string> GuiHost::State::ArtAskedBy(WindowId window, bool fellBack) const
{
    std::vector<std::string> own = render.SourcesOf(window);
    if (!fellBack)
    {
        return own;
    }
    std::vector<std::string> all;
    std::ranges::set_union(own, render.Failed(), std::back_inserter(all));
    return all;
}

bool GuiHost::State::TakesInput(const Window& window) const
{
    return window.input != GuiInput::Passes || (window.context == debuggerIn && Rml::Debugger::IsVisible());
}

std::vector<Window*> GuiHost::State::DrawnOrder()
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

std::vector<Window*> GuiHost::State::InputOrder()
{
    std::vector<Window*> order = DrawnOrder();
    std::erase_if(order, [this](const Window* window) { return !TakesInput(*window); });
    return order;
}

void GuiHost::State::Place(Window& window, const Render::CanvasTransform& canvas)
{
    window.canvas = canvas;
    window.context->SetCanvas(canvas);
    window.context->SetDimensions(DimensionsOf(canvas));
    window.context->SetDensityIndependentPixelRatio(UnitOf(canvas, window.units));
    UpdateContext(window);
    PointAt(window);
}

void GuiHost::State::PointAt(const Window& window) const
{
    if (pointer.has_value() && TakesInput(window))
    {
        const glm::ivec2 at = PixelOn(window.canvas, *pointer);
        window.context->ProcessMouseMove(at.x, at.y, modifiers);
    }
}

void GuiHost::State::Update(Window& window)
{
    DirtyChangedFieldsOf(window.model);
    render.Enter(window.id);
    UpdateContext(window);
    render.Leave();
}

const Window* GuiHost::State::UpToDate(WindowId id)
{
    Window* open = Find(id);
    if (open == nullptr)
    {
        return nullptr;
    }
    DirtyChangedFieldsOf(open->model);
    if (open->behind)
    {
        Update(*open);
    }
    return open;
}

void GuiHost::State::ForgetTextures(WindowId id)
{
    render.ForgetTheMerge(id);
    for (const std::string& source : render.TakeSources(id))
    {
        Rml::ReleaseTexture(source, &render);
    }
}

void GuiHost::State::ForgetWhatWasRead()
{
    Rml::Factory::ClearStyleSheetCache();
    Rml::Factory::ClearTemplateCache();
    for (const std::string& source : render.Failed())
    {
        Rml::ReleaseTexture(source, &render);
    }
}

void GuiHost::State::DirtyChangedFieldsOf(GuiModel* model)
{
    if (model == nullptr)
    {
        return;
    }
    for (const std::string& field : model->TakeChanged())
    {
        for (Window& window : windows)
        {
            if (window.model == model && window.handle)
            {
                window.binding->Refresh(*model, field);
                window.handle.DirtyVariable(field);
                window.behind = true;
            }
        }
    }
}

Core::Expected<Window, std::string> GuiHost::State::Load(WindowId id, std::string name, std::string path,
                                                         GuiModel* model, GuiUnits units, WarningsAre warnings,
                                                         GuiInput input, std::optional<std::string_view> source)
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
    context->SetUnits(units);
    context->SetDensityIndependentPixelRatio(UnitOf(canvas, units));
    auto binding = std::make_unique<GuiModelBinding>();
    const auto handle = model == nullptr ? Rml::DataModelHandle() : binding->Bind(*context, *model, words);
    ForgetWhatWasRead();
    system.KeepProblems();
    render.Enter(id);
    files.SetDocumentFolder(FolderOf(path));
    GuiZones zones;
    Rml::ElementDocument* document = ReadDocument(*context, path, source, model, zones);
    files.SetDocumentFolder({});
    render.Leave();
    const std::vector<std::string> problems = system.TakeProblems();
    if (document == nullptr || (warnings == WarningsAre::Errors && !problems.empty()))
    {
        Rml::RemoveContext(contextName);
        return Core::Unexpected(
            std::format("{}: {}", path, problems.empty() ? "the document did not load" : problems.front()));
    }
    Window window{.id = id,
                  .context = context,
                  .document = document,
                  .canvas = canvas,
                  .order = nextOrder++,
                  .name = std::move(name),
                  .path = std::move(path),
                  .units = units,
                  .model = model,
                  .handle = handle,
                  .binding = std::move(binding),
                  .files = {},
                  .zones = std::move(zones),
                  .input = input};
    // Show lays the document out, and a texture loaded then is the window's too; the context's update readies it for
    // the mouse, as its first frame's would.
    render.Enter(id);
    document->Show();
    UpdateContext(window);
    PointAt(window);
    render.Leave();
    if (std::optional<std::string> taken = TakenMouse(*document, input))
    {
        Rml::RemoveContext(contextName);
        return Core::Unexpected(std::format("{}: {}", window.path, *taken));
    }
    return window;
}

Core::Expected<std::vector<Window>, std::string>
GuiHost::State::LoadSetFrom(std::string_view from, std::span<const WindowId> ids,
                            std::span<const std::string_view> names, GuiModel& model, GuiInput input, GuiUnits units,
                            std::vector<std::vector<std::string>>& memberFiles)
{
    std::vector<Window> loaded;
    for (std::size_t member = 0; member < names.size(); ++member)
    {
        const std::string path = std::format("skins/{}/{}.rml", from, names[member]);
        const bool brought = skins.Stamp(path).has_value();
        files.KeepOpened();
        auto window =
            Load(ids[member], std::string(names[member]), path, &model, units, WarningsAre::Errors, input,
                 brought || from == Season1Skin ? std::nullopt : std::optional<std::string_view>(EmptyDocument));
        std::vector<std::string> read = files.TakeOpened();
        memberFiles[member].insert(memberFiles[member].end(), read.begin(), read.end());
        if (!window.HasValue())
        {
            for (const Window& each : loaded)
            {
                // A copy: the context's own name dies with it.
                const std::string name = each.context->GetName();
                Rml::RemoveContext(name);
            }
            return Core::Unexpected(std::move(window).Error());
        }
        loaded.push_back(std::move(window).Value());
    }
    return loaded;
}

Core::Expected<std::vector<Window>, std::string> GuiHost::State::LoadSet(std::span<const WindowId> ids,
                                                                         std::span<const std::string_view> names,
                                                                         GuiModel& model, GuiInput input,
                                                                         GuiUnits units, std::uint32_t set)
{
    std::vector<std::vector<std::string>> memberFiles(names.size());
    const bool brings =
        skin != Season1Skin &&
        std::ranges::any_of(names, [this](std::string_view name)
                            { return skins.Stamp(std::format("skins/{}/{}.rml", skin, name)).has_value(); });
    bool fellBack = false;
    auto loaded = brings ? LoadSetFrom(skin, ids, names, model, input, units, memberFiles)
                         : LoadSetFrom(Season1Skin, ids, names, model, input, units, memberFiles);
    if (brings && !loaded.HasValue())
    {
        log.Warning("season1's {} open instead of skin {}'s: {}", JoinNames(names), skin, loaded.Error());
        fellBack = true;
        loaded = LoadSetFrom(Season1Skin, ids, names, model, input, units, memberFiles);
    }
    if (!loaded.HasValue())
    {
        return loaded;
    }
    for (std::size_t member = 0; member < names.size(); ++member)
    {
        Window& window = loaded.Value()[member];
        window.files = std::move(memberFiles[member]);
        window.set = set;
        window.setFellBack = fellBack;
    }
    return loaded;
}

Core::Expected<void, std::string> GuiHost::State::ReopenSet(const Window& open)
{
    std::vector<Window*> members;
    std::vector<WindowId> ids;
    std::vector<std::string> kept;
    for (Window& window : windows)
    {
        if (window.set == open.set)
        {
            members.push_back(&window);
            ids.push_back(window.id);
            kept.push_back(window.name);
        }
    }
    const std::vector<std::string_view> names(kept.begin(), kept.end());
    auto loaded = LoadSet(ids, names, *open.model, open.input, open.units, open.set);
    if (!loaded.HasValue())
    {
        return Core::Unexpected(std::move(loaded).Error());
    }
    for (std::size_t member = 0; member < members.size(); ++member)
    {
        Replace(*members[member], std::move(loaded.Value()[member]));
    }
    return {};
}

Core::Expected<Window, std::string> GuiHost::State::LoadSkinned(WindowId id, std::string_view name, GuiModel& model,
                                                                GuiUnits units)
{
    const std::string path = DocumentPath(skins, skin, name);
    auto loaded = Load(id, std::string(name), path, &model, units, WarningsAre::Errors);
    const std::string fallback = DocumentPath(skins, Season1Skin, name);
    if (loaded.HasValue() || path == fallback)
    {
        return loaded;
    }
    log.Warning("{} opens instead of {}", fallback, loaded.Error());
    return Load(id, std::string(name), fallback, &model, units, WarningsAre::Errors);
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
    fresh.debugging = old.debugging;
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
    PointAt(window);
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

Core::Expected<WindowId, std::string> GuiHost::Open(std::string_view window, GuiModel& model, GuiUnits units)
{
    const WindowId id{m_state->nextId++};
    m_state->files.KeepOpened();
    return m_state->Add(id, m_state->LoadSkinned(id, window, model, units));
}

Core::Expected<std::vector<WindowId>, std::string> GuiHost::OpenSet(std::span<const std::string_view> windows,
                                                                    GuiModel& model, GuiInput input, GuiUnits units,
                                                                    GuiDebugging debugging)
{
    std::vector<WindowId> ids;
    for (std::size_t member = 0; member < windows.size(); ++member)
    {
        ids.push_back(WindowId{m_state->nextId++});
    }
    auto loaded = m_state->LoadSet(ids, windows, model, input, units, m_state->nextSet++);
    if (!loaded.HasValue())
    {
        for (const WindowId id : ids)
        {
            m_state->ForgetTextures(id);
        }
        return Core::Unexpected(std::move(loaded).Error());
    }
    for (Window& window : loaded.Value())
    {
        window.debugging = debugging;
        m_state->windows.push_back(std::move(window));
    }
    return ids;
}

Core::Expected<WindowId, std::string> GuiHost::OpenDocument(std::string_view path)
{
    const WindowId id{m_state->nextId++};
    m_state->files.KeepOpened();
    return m_state->Add(
        id, m_state->Load(id, std::string(), std::string(path), nullptr, GuiUnits::Reference, WarningsAre::Logged));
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
    if (m_state->windows.empty())
    {
        // What the windows drew goes with them: the next window to open is given the first slots, as in a new host.
        m_state->season1.ForgetTheTexts();
    }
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

std::optional<Render::CanvasTransform> GuiHost::CanvasOf(WindowId window) const
{
    const auto open = std::ranges::find(m_state->windows, window, &Window::id);
    if (open == m_state->windows.end())
    {
        return std::nullopt;
    }
    return open->canvas;
}

void GuiHost::Update()
{
    for (Window& window : m_state->windows)
    {
        if (m_state->TakesInput(window))
        {
            m_state->Update(window);
        }
    }
}

void GuiHost::Update(WindowId window)
{
    if (Window* open = m_state->Find(window))
    {
        m_state->Update(*open);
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
    open->zones.WindowDrawn();
    if (open->document->GetAttribute<std::string>(MergeAttribute, "") == Merged)
    {
        m_state->render.MergeTheDraws();
    }
    else
    {
        // A document read again without it.
        m_state->render.ForgetTheMerge(window);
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

bool GuiHost::InZone(WindowId window, std::string_view zone, int index) const
{
    const Window* open = m_state->UpToDate(window);
    if (open == nullptr || !m_state->pointer.has_value())
    {
        return false;
    }
    // The game's mouse is a whole pixel.
    const glm::vec2 pixel{std::floor(m_state->pointer->x), std::floor(m_state->pointer->y)};
    return open->zones.Contains(zone, index, InUnits(open->canvas, open->units, pixel));
}

std::optional<GuiBox> GuiHost::ZoneBox(WindowId window, std::string_view zone, int index) const
{
    const Window* open = m_state->UpToDate(window);
    return open == nullptr ? std::nullopt : open->zones.BoxOf(zone, index);
}

std::vector<GuiWindowFiles> GuiHost::OpenFiles() const
{
    std::vector<GuiWindowFiles> open;
    for (const Window* window : m_state->DrawnOrder())
    {
        const bool fellBack = m_state->FellBack(*window);
        std::vector<std::string> art = m_state->ArtAskedBy(window->id, fellBack);
        std::erase_if(art, [](const std::string& source) { return !IsDataSource(source) && !IsSkinSource(source); });
        std::vector<std::string> failed;
        std::ranges::copy_if(art, std::back_inserter(failed),
                             [this](const std::string& source) { return m_state->render.Failed().contains(source); });
        open.push_back(GuiWindowFiles{.window = window->id,
                                      .skinFiles = window->files,
                                      .art = std::move(art),
                                      .failedArt = std::move(failed),
                                      .fellBack = fellBack,
                                      .set = window->set});
    }
    return open;
}

Core::Expected<void, std::string> GuiHost::ReloadStyle(WindowId window)
{
    Window* open = m_state->Find(window);
    if (open == nullptr)
    {
        return Core::Unexpected(NotOpen(window));
    }
    m_state->system.KeepProblems();
    m_state->render.Enter(window);
    m_state->files.SetDocumentFolder(FolderOf(open->path));
    open->document->ReloadStyleSheet();
    m_state->files.SetDocumentFolder({});
    if (open->input == GuiInput::Passes)
    {
        UpdateContext(*open);
    }
    m_state->render.Leave();
    const std::vector<std::string> problems = m_state->system.TakeProblems();
    if (!problems.empty())
    {
        return Core::Unexpected(std::format("{}: {}", open->path, problems.front()));
    }
    if (std::optional<std::string> taken = TakenMouse(*open->document, open->input))
    {
        return Core::Unexpected(std::format("{}: {}", open->path, *taken));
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
    if (open->set != 0)
    {
        return m_state->ReopenSet(*open);
    }
    m_state->files.KeepOpened();
    auto loaded = open->model == nullptr
                      ? m_state->Load(window, std::string(), open->path, nullptr, open->units, WarningsAre::Logged)
                      : m_state->LoadSkinned(window, open->name, *open->model, open->units);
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

void GuiHost::SetLanguage(std::string_view language)
{
    m_state->words.Read(language);
    // A text with no variable is evaluated once, when its document loads.
    std::set<std::uint32_t> reopened;
    for (const Window& window : m_state->windows)
    {
        if (window.set != 0 && !reopened.insert(window.set).second)
        {
            continue;
        }
        if (const Core::Expected<void, std::string> opened = Reopen(window.id); !opened.HasValue())
        {
            m_state->log.Warning("the window stays as it was: {}", opened.Error());
        }
    }
}

std::vector<std::string> GuiHost::WordFiles() const
{
    return m_state->words.Files();
}

void GuiHost::ReloadWords()
{
    m_state->words.ReadAgain();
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
    const std::vector<Window*> order = state.DrawnOrder();
    const auto front = std::ranges::find(order, GuiDebugging::Offered, &Window::debugging);
    if (front == order.end())
    {
        state.log.Warning("RmlUi's debugger shows in an open window, and none it may show in is open");
        return false;
    }
    if (state.debuggerIn == (*front)->context)
    {
        Rml::Debugger::SetVisible(true);
        state.PointAt(**front);
        return true;
    }
    state.StopDebugger();
    return state.StartDebugger(**front, true);
}
} // namespace Client::Gui
