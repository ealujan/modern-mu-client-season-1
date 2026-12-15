#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Input/Key.h"
#include "Models/Cloth.h"
#include "Render/TextureSlot.h"
#include "FrontEnd/ServerListWindow.h"
#include "Scenes/CharacterSelectScene.h"
#include "Scenes/LoginScene.h"
#include "Tables/GameData.h"
#include "Ui/Widget.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingSink.h"
#include "support/SessionHarness.h"
#include "support/TemporaryFolder.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The front end recorded before its 2D moves to season1 documents (interface step 6, front end Task 2): the login's
// windows, its bar and credits, the selection's bar, create window and balloons, and both loading screens. The quads
// each ported drawing makes and the batch it leaves (data/front-end/quads.txt and handoff.txt), the presses and the
// replies that make the scenes step (login-presses.txt and selection-presses.txt) and the create preview's viewport
// (preview.txt), so the check outlives the ported drawing.
namespace Client::Tests
{
enum class FrontEndScreen : std::uint8_t
{
    Login,
    Selection,
    Loading,
    WorldLoading,
};

// The ConnectServer and the GameServer on one FakeSocket, with the session over them: what the front end's scenes
// play against. The servers' replies go into `socket.reads` one step at a time; `socket.connects` and
// `socket.onStartConnect` tell which connection the bytes sent belong to (the ConnectServer's port is 44405).
struct FrontEndServers : LoggedInSession
{
    using LoggedInSession::LoggedInSession;
};

// A press of the front end's script: `gesture` at `areaPixel`, a point of the windows' canvas (Grown(Scene)) in its
// area pixels, which becomes the screen pixel it maps to. `key` is the one Key and CtrlKey press, `typed` what Type
// sends as text (UTF-8, as SDL gives it) and `note` names the press in each of its frames' lines.
struct FrontEndPress
{
    Gesture gesture = Gesture::Hover;
    Ui::Point areaPixel{};
    Input::Key key{};
    std::string typed;
    std::string note;
};

// The area pixel of `canvas`'s grown area (the credits are on Center's) as a point of the windows' own canvas.
[[nodiscard]] Ui::Point OnTheWindowsCanvas(Core::PixelSize screen, Render::Canvas canvas, Ui::Point areaPixel);

class FrontEndScene;

// What the probe adds to a frame's line, read after its draw.
using FrontEndProbeFunction = std::string (*)(const FrontEndScene&);

// The login or the selection scene as Main makes it (the host with the season1 skin, the world, the cloth's rand(),
// the input and the session over a FakeSocket), with the real Data's textures. One step and one draw a frame, like
// GuiScene.
class FrontEndScene
{
public:
    FrontEndScene(FrontEndScreen screen, Core::PixelSize size);
    ~FrontEndScene();
    FrontEndScene(const FrontEndScene&) = delete;
    FrontEndScene& operator=(const FrontEndScene&) = delete;

    // The scene entered, with its first step.
    void Start();

    // A frame: its line holds the state after the step, the rand() after the draw with the texts it drew, and the
    // packets the GameServer got, then the probe's.
    std::string FrameLine(std::string_view label);
    // A frame whose line the test does not read.
    void Run(std::string_view label);
    // The servers' bytes (one packet each) in the next step.
    std::string Receive(std::string_view label, std::vector<std::byte> bytes);
    // The press's frames: the mouse there for a frame, then the button, the keys or the text, and their release.
    std::vector<std::string> Play(const FrontEndPress& press);
    // A double click: the press, its release, the second DOWN as the platform sends it, and its release.
    std::vector<std::string> DoubleClick(Ui::Point areaPixel, std::string_view note);
    std::vector<std::string> PlayTheScript(std::span<const FrontEndPress> script);

    // The frame's 2D after the scene's end, as the batch holds it before its Present: the ported drawing's quads.
    [[nodiscard]] RecordedCase Layer(std::string_view name);

    [[nodiscard]] FrontEndScreen Screen() const
    {
        return m_screen;
    }
    [[nodiscard]] Core::PixelSize Size() const
    {
        return m_size;
    }
    [[nodiscard]] FrontEndServers& Servers()
    {
        return m_servers;
    }
    [[nodiscard]] const FrontEndServers& ServersOf() const
    {
        return m_servers;
    }
    [[nodiscard]] const Scenes::LoginScene& Login() const;
    [[nodiscard]] const Scenes::CharacterSelectScene& Selection() const;
    [[nodiscard]] bool DocumentOpen(std::string_view document) const;
    // The tables the scene is made with, before Start (a login without Text.bmd).
    [[nodiscard]] Tables::GameData& Data()
    {
        return m_data;
    }

    // The windows' area (Grown(Scene)) and the list's layout for `serverCount` servers with the synthetic textures'
    // buffers, and the height of a texture's buffer (the Esc window's line).
    [[nodiscard]] Core::PixelSize Area() const;
    [[nodiscard]] FrontEnd::ServerListLayout ListLayout(std::size_t serverCount) const;
    [[nodiscard]] int BufferHeight(Render::TextureSlot slot) const;

    // Moves the mouse to the point of the windows' canvas, the way Main routes it: the host first.
    void MoveTo(Ui::Point areaPixel);

private:
    void Send(const Input::InputEvent& event);
    [[nodiscard]] std::string StepState(std::uint32_t before, std::uint32_t stepped) const;
    std::string NewTexts();
    std::string SentPackets();
    std::string PacketsOf(std::span<const std::byte> bytes);

    FrontEndScreen m_screen;
    Core::PixelSize m_size;
    FrontEndServers m_servers;
    TemporaryFolder m_folder{"front-end-scene"};
    FakeTextureStore m_textures;
    FakeTextureStore m_guiTextures;
    FakeClock m_guiClock;
    RecordingSink m_guiSink;
    Core::Log m_guiLog{m_guiSink, Core::LogLevel::Debug};
    GuiSkins m_skins;
    std::unique_ptr<Gui::GuiHost> m_gui;
    Models::ClothWorld m_cloth;
    Input::InputState m_input;
    Tables::GameData m_data;
    struct Owned;
    std::unique_ptr<Owned> m_owned;
    std::size_t m_connectIndex = 0;
};

// The front end's state after a frame, as a field of its line: the new UI's windows in their order with the one that
// has the focus, the login's focus with the account's and password's lengths (never their bytes), the chosen group,
// the notice, the Esc countdown, the credits' rows and illustration, the chosen and the hovered slot, the create
// class and the name's length, the waiting flags and the selection bar's enabled buttons.
[[nodiscard]] std::string FrontEndProbe(const FrontEndScene& scene);

// The ported drawing's state of a window or a layer, by name, at a screen size: the drawing's quads and the batch
// the drawing leaves.
struct FrontEndStage;
struct FrontEndState
{
    std::string_view name;
    FrontEndScreen group = FrontEndScreen::Login;
    void (*draw)(FrontEndStage& stage) = nullptr;
};

// Every state, in the order it is recorded.
[[nodiscard]] std::span<const FrontEndState> FrontEndStates();

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> FrontEndScreens{{{1024, 768}, {1920, 1080}}};

// `state` drawn by the ported code on `screen`: the vertices (a text named by the letters it shows) and the hand-off.
[[nodiscard]] RecordedCase DrawnState(const FrontEndState& state, Core::PixelSize screen, const Tables::GameData& data);

// The bottom texts and the loading screens belong to their scenes: their frames drawn on `screen`, with the layer's
// name, the way FrontEndScene::Layer takes them.
[[nodiscard]] std::vector<RecordedCase> DrawnSceneLayers(Core::PixelSize screen);

// The create preview's viewport for each class on `screen`, one line each (preview.txt).
[[nodiscard]] std::vector<std::string> PreviewViewports(Core::PixelSize screen);
} // namespace Client::Tests
