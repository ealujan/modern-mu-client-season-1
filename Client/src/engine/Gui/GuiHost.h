#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiTextures.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ITextureStore.h"
#include "Render/Text/SizedRasterizerFactory.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// RmlUi's host (ADR 0036): one RmlUi context per open window, each drawn into a Render::GuiDrawList at its window's
// point of the frame, on the canvas it is given. Documents are written in dp, one dp a reference unit of that canvas.
// A window's dp is a reference unit of its canvas, or, opened with GuiUnits::AreaPixels, a pixel of its canvas's area.
// Input goes to the windows from the last drawn down; one that takes it stops it, and what none takes (a document's
// empty body, a document whose body has `pointer-events: none`, which its elements inherit, or no document) is the
// game's. Where the game compares the mouse with a rectangle, it asks a window's zones (InZone).
namespace Client::Gui
{
struct GuiServices
{
    Render::ITextureStore& textures;
    Core::IClock& clock;
    Core::Log& log;
    // The game's Data folder: a document's "Data/Interface/x.jpg" is its Interface\x.OZJ.
    std::filesystem::path dataRoot;
    const ISkinFiles& skins;
    // Its windows' documents come first; the ones it does not bring, or that do not load, are season1's.
    std::string skin{Season1Skin};
    // The game's fonts for a screen ([Video] FontFile), which season1's mu-text draws with. Without them it draws
    // nothing.
    Render::Frame::RasterizerFactory fonts{};
    // The same fonts at the size a skin asks for (mu-text's mu-letter-size). Without them those texts are drawn in
    // `fonts`' letters, with a warning.
    Render::Text::SizedRasterizerFactory letters{};
    // How the game samples a file of the Data folder (its texture sets), for the "straight:" art a document draws as
    // the ported 2D did: the credits' illustrations Linear, the Esc window's stone repeated. Without it, or for art it
    // does not know, Nearest and clamped.
    ArtSamplingOf artSampling{};
};

enum class WindowId : std::uint32_t
{
};

// Whether a window's documents may take the mouse and the keys, or every event passes to the game, which asks their
// zones where it compares the mouse with a rectangle (InZone).
enum class GuiInput : std::uint8_t
{
    Takes,
    Passes,
};

// Whether the skin tools' debugger may show in a window. Never: a window that is drawn over the others and has nothing
// to look at, as the cursor's, which would else always be the last drawn one.
enum class GuiDebugging : std::uint8_t
{
    Offered,
    Never,
};

// What an open window read, for the skin tools (GuiDevTools): the skin files its document read, with a skin's document
// that did not load and gave way to season1's, and the art it loaded, a "Data/..." file or a skin's own PNG (art two
// windows share goes with the one that loaded it). A skin's PNG that did not load is listed too, and in `failedArt`; a
// window that fell back lists every one that did not load, whichever window asked for it last.
struct GuiWindowFiles
{
    WindowId window{};
    std::vector<std::string> skinFiles;
    std::vector<std::string> art;
    // Those of `art` whose last load failed: the document was laid out without their size, so only a reopen draws them
    // right.
    std::vector<std::string> failedArt;
    // Season1's document shows where Open would try its skin's: only a reopen reads the skin's again. For the windows
    // of a set, season1's set stands where the skin brings one of them.
    bool fellBack = false;
    // The same in the windows of one set (OpenSet), which Reopen opens together; 0 for a window on its own.
    std::uint32_t set = 0;
};

class ENGINE_API GuiHost
{
public:
    // RmlUi keeps one state per process: a second host while one is alive is an error. The services outlive the host.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GuiHost>, std::string> Create(GuiServices services,
                                                                                      Core::PixelSize screen);
    ~GuiHost();
    GuiHost(const GuiHost&) = delete;
    GuiHost& operator=(const GuiHost&) = delete;
    GuiHost(GuiHost&&) = delete;
    GuiHost& operator=(GuiHost&&) = delete;

    // The window's document of the services' skin (DocumentPath), bound to `model` first. A document that does not
    // load, or that RmlUi warns about while it loads (a syntax error, a field the model lacks), is logged with its file
    // and the reason, and season1's opens instead; if season1's fails too, that is the error. It opens on top, on the
    // screen's Stretch canvas until its first Render. The model and its variables outlive the window: Close it first.
    // `units` is what a dp of its document is, at Place, Render and Resize alike.
    [[nodiscard]] Core::Expected<WindowId, std::string> Open(std::string_view window, GuiModel& model,
                                                             GuiUnits units = GuiUnits::Reference);
    // Windows that draw one window of the game at several points of the frame (the bar's four layers), from one skin:
    // the skin's when it brings any of them, each one it lacks open and empty (it draws nothing and names no zone);
    // season1's when it brings none, or when one of the skin's does not load (logged, never half one skin and half the
    // other). In `windows`' order, each on top as Open's. With Passes, a document with an element whose computed
    // pointer-events is not none does not load. Reopen of one of them opens them all again by the same rule, under the
    // same ids and on their canvases. `units` is Open's.
    [[nodiscard]] Core::Expected<std::vector<WindowId>, std::string>
    OpenSet(std::span<const std::string_view> windows, GuiModel& model, GuiInput input,
            GuiUnits units = GuiUnits::Reference, GuiDebugging debugging = GuiDebugging::Offered);
    // A document by its path in the skin files, with no model and no fallback (tests and the debugger's own): an error
    // only when RmlUi does not load it. It opens as Open's do.
    [[nodiscard]] Core::Expected<WindowId, std::string> OpenDocument(std::string_view path);
    // Releases the window's meshes and the textures it loaded. An unknown window does nothing.
    void Close(WindowId window);
    // Lays every window out again on its canvas of the screen's layout now, at a new size or interface size, so input
    // before the next Render finds it there; season1's fonts follow that layout.
    void Resize(Core::PixelSize screen);
    // Lays the window out on `canvas` now, as its next Render would, so input before that Render finds it there. An
    // unknown window does nothing.
    void Place(WindowId window, const Render::CanvasTransform& canvas);
    // The canvas the window lies on: the screen's Stretch one from Open until Place, Render or Resize lays it out on
    // another. None for an unknown window.
    [[nodiscard]] std::optional<Render::CanvasTransform> CanvasOf(WindowId window) const;
    // Once a frame, before the windows are drawn: the changed fields of their models, the events, the animations and
    // the layout of the windows that take input. One that passes it is the game's to update, when it shows it.
    void Update();
    // The same for one window, now, whether it takes input or not: for a window the game fills at its draw point. Its
    // model's changed fields go dirty in its other windows too, which show them at their own update. An unknown window
    // does nothing.
    void Update(WindowId window);
    // Writes the window's commands into `list`, in screen pixels: lays it out again first if `canvas` changed. `list`
    // must outlive the host, which releases the window's meshes from it. An unknown window draws nothing.
    void Render(WindowId window, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

    // In screen pixels, y from the top. Each returns true when a document took it: the mouse is over one of its
    // elements other than the body, or an element consumed the key. The host keeps where the mouse last moved: a window
    // opened, reopened or laid out again under it takes the next press or wheel there without another move.
    [[nodiscard]] bool MouseMove(glm::vec2 pixel);
    [[nodiscard]] bool MouseButton(Input::MouseButton button, bool down);
    // Notches, positive forward (Input::InputEvent::wheel).
    [[nodiscard]] bool Wheel(float delta);
    // Shift, Ctrl and Alt come from `input`; they also go with the mouse's next events.
    [[nodiscard]] bool Key(Input::Key key, bool down, const Input::InputState& input);
    // An input event before the game gets it, through the four above: true when a window took it, and then the game
    // must not see it. A motion is never taken (the game's cursor follows the mouse over the windows too); a double
    // click is a press. Text, focus and messages are the game's.
    [[nodiscard]] bool Offer(const Input::InputEvent& event, const Input::InputState& input);
    // Whether the mouse, at its last MouseMove or Offer's motion, is in the box of an element of the window with
    // mu-zone="<zone>" (and mu-zone-index="<index>" when `index` is 0 or more), as the model's fields lay it out now
    // (GuiZones). The mouse is the game's: its whole pixel, in the units of the window (the reference units of its
    // canvas, or the pixels of its area), is in a box from its left and top to before its right and bottom. False
    // before the mouse moves, or for an unknown window.
    [[nodiscard]] bool InZone(WindowId window, std::string_view zone, int index = -1) const;
    // The box InZone tests for that zone, in the units of the window (GuiUnits): the first zone with that name when
    // `index` is -1, else the one of that index. None for a zone the document lacks or does not show, and for an unknown
    // window.
    [[nodiscard]] std::optional<GuiBox> ZoneBox(WindowId window, std::string_view zone, int index = -1) const;

    // The language of the documents' words (`tr`): a gettext catalog, "skins/<skin>/lang/<language>.po", and season1's
    // for what that one lacks. "en", or a language that neither has: each word as it is written, as before the first
    // call. Every open window is opened again (Reopen); one that does not load stays as it was, with a warning.
    void SetLanguage(std::string_view language);

    // For the skin tools. The catalogs of the language's words, by their paths in the skin files, there or not; none
    // before SetLanguage.
    [[nodiscard]] std::vector<std::string> WordFiles() const;
    // The words read again from those files. An open window shows them once it is opened again (Reopen).
    void ReloadWords();
    // Each open window's files, the last drawn first.
    [[nodiscard]] std::vector<GuiWindowFiles> OpenFiles() const;
    // The window's style sheets read again; its elements and their state (checked, scrolled, focused) stay. If RmlUi
    // warns about them, or they let a window of Passes take the mouse, the first warning is the error and the window
    // has what RmlUi made of them: Reopen gives it what Open would. An unknown window is an error.
    [[nodiscard]] Core::Expected<void, std::string> ReloadStyle(WindowId window);
    // The window's document read again, with its model, on its canvas and under its id; an Open's goes through its
    // skin's and season1's as Open does. If none loads, the window stays as it was and that is the error.
    [[nodiscard]] Core::Expected<void, std::string> Reopen(WindowId window);
    // A number that changes when the art's file does, whether a "Data/..." file in the Data folder or a skin's own art;
    // none if it is neither.
    [[nodiscard]] std::optional<std::int64_t> ArtStamp(std::string_view source) const;
    // The art read again from its file the next time a window draws it.
    void ReloadArt(std::string_view source);
    // RmlUi's debugger (each element, its style, its box and its events) on the last drawn window of those opened with
    // GuiDebugging::Offered, or hidden: whether it shows now. It needs such a window; it goes when its window closes.
    bool ToggleDebugger();

private:
    struct State;

    explicit GuiHost(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};
} // namespace Client::Gui
