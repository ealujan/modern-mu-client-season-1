#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiHost.h"
#include "I18n/Catalog.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Input/Key.h"
#include "Models/Cloth.h"
#include "Render/TextureSlot.h"
#include "FrontEnd/ServerListWindow.h"
#include "Scenes/CharacterSelectScene.h"
#include "Scenes/LoginScene.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Widget.h"
#include "support/FakeClock.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/GuiScenes.h"
#include "support/RecordingSink.h"
#include "support/SessionHarness.h"
#include "support/TemporaryFolder.h"
#include "Gui/SkinFiles.h"

#include <glm/ext/vector_int4.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The front end recorded before its 2D moves to season1 documents (interface step 6, front end Task 2): the login's
// windows, its bar and credits, the selection's bar, create window and balloons, and both loading screens. The quads
// each ported drawing makes (data/front-end/quads.txt), the presses and the replies that make the scenes step
// (login-presses.txt and selection-presses.txt) and the create preview's viewport (preview.txt), so the check outlives
// the ported drawing.
namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Tests
{
// The slots whose buffers the layouts read: the list's description line and the Esc window's line (op1_back3).
inline constexpr Render::TextureSlot DescriptionLineSlot{0x19};
inline constexpr Render::TextureSlot EscapeLineSlot{0x72d};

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

// A press of the front end's script: `gesture` at `areaPixel`, a pixel of `canvas`'s grown area (the windows' own, the
// scene's, unless it says another: the credits are on Center's), whose middle is the screen point the mouse goes to.
// `key` is the one Key and CtrlKey press, `typed` what Type sends as text (UTF-8, as SDL gives it) and `note` names the
// press in each of its frames' lines.
struct FrontEndPress
{
    Gesture gesture = Gesture::Hover;
    Ui::Point areaPixel{};
    Render::Canvas canvas = Render::Canvas::Scene;
    Input::Key key{};
    std::string typed;
    std::string note;
};

class FrontEndScene;

// What the probe adds to a frame's line, read after its draw.
using FrontEndProbeFunction = std::string (*)(const FrontEndScene&);

// The login, the selection or a loading scene as Main makes it (the host with the season1 skin, the cloth's rand(), the
// input and the session over a FakeSocket), with no world unless it is lent one and synthetic 4 x 4 textures
// (WriteTextureSet): the scene's layout comes from those buffers, not the art's. One step and one draw a frame, like
// GuiScene.
class FrontEndScene
{
public:
    // `skin`: the skin the documents are (a test's own, in tests/gui/data/skins, over the repository's).
    FrontEndScene(FrontEndScreen screen, Core::PixelSize size, std::string skin = std::string(Gui::Season1Skin));
    ~FrontEndScene();
    FrontEndScene(const FrontEndScene&) = delete;
    FrontEndScene& operator=(const FrontEndScene&) = delete;

    // Before Start: the scene gets a world with its messages, as the client lends it (not the loading screens).
    void LendTheWorld()
    {
        m_lendsTheWorld = true;
    }
    // The world the scene is lent, for a test to put in it what a server would.
    [[nodiscard]] Kernel::WorldState& World();
    // Before Start: the scene draws no cursor, so that the batch the frame ends with is the one its windows leave.
    void WithoutTheCursor()
    {
        m_cursor = false;
    }
    // The scene entered. The loading screens have no session and no input: they are made as the loading scene's tests
    // make them.
    void Start();

    // A frame: its line holds the state after the step, the rand() after the draw with the texts it drew, and the
    // packets the GameServer got, then the probe's.
    std::string FrameLine(std::string_view label);
    // A frame whose line the test does not read.
    void Run(std::string_view label);
    // The servers' bytes (one packet each) in the next step.
    std::string Receive(std::string_view label, std::vector<std::byte> bytes);
    // The servers' bytes and a press in the same frame: the mouse goes where the press is, and then its DOWN comes with
    // the bytes, so that a window the reply opens takes the press before its first draw.
    std::vector<std::string> ReceiveAndPress(std::string_view label, std::vector<std::byte> bytes,
                                             const FrontEndPress& press);
    // The press's frames: the mouse there for a frame, then the button, the keys or the text, and their release.
    std::vector<std::string> Play(const FrontEndPress& press);
    // A double click: the press, its release, the second DOWN as the platform sends it, and its release.
    std::vector<std::string> DoubleClick(Ui::Point areaPixel, std::string_view note);
    std::vector<std::string> PlayTheScript(std::span<const FrontEndPress> script);

    [[nodiscard]] const Input::InputState& TheInput() const
    {
        return m_input;
    }
    // A step with no draw, and a draw with no step: the loading screens' progress is the steps before the frame.
    void StepOnly();
    void DrawOnly();

    // The frame's 2D after the scene's end, as the batch holds it before its Present: the ported drawing's quads.
    [[nodiscard]] RecordedCase Layer(std::string_view name);
    // The texts the documents drew in the last frame, quad by quad, named by their letters (the login's windows draw
    // theirs through the GUI, not into the batch Layer reads).
    [[nodiscard]] RecordedCase GuiTexts(std::string_view name);
    // What the documents' art was uploaded to (GuiQuads names it by those slots).
    [[nodiscard]] const FakeTextureStore& GuiTextures() const
    {
        return m_guiTextures;
    }
    // The quads of all the documents' pieces in the last frame, the art named "slot <n>", the texts by their letters.
    [[nodiscard]] RecordedCase GuiQuads(std::string_view name);
    // The same, one case for each piece the frame flushed (the batch is flushed around the options panel and the create
    // window's 3D), named "<name>/<n>".
    [[nodiscard]] std::vector<RecordedCase> Pieces(std::string_view name);
    // The cloth's rand() the last frame's step and draw took.
    [[nodiscard]] std::string LastRands() const;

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
    // What the documents' host logged.
    [[nodiscard]] const RecordingSink& GuiLog() const
    {
        return m_guiSink;
    }
    // The tables the scene is made with, before Start (a login without Text.bmd).
    [[nodiscard]] Tables::GameData& Data()
    {
        return m_data;
    }

    // Between two frames, the game's texts in the language of `catalog`, as Main changes them.
    void ChangeTheLanguage(const I18n::Catalog& catalog);

    // The windows' area (Grown(Scene)) and the list's layout for `serverCount` servers with the synthetic textures'
    // buffers, and the height of a texture's buffer (the Esc window's line).
    [[nodiscard]] Core::PixelSize Area() const;
    [[nodiscard]] std::filesystem::path DataOfTheGui(FrontEndScreen screen) const;
    [[nodiscard]] FrontEnd::ServerListLayout ListLayout(std::size_t serverCount) const;
    [[nodiscard]] int BufferHeight(Render::TextureSlot slot) const;

    // What the scene's canvas measures a text with, as the client's: the text's bytes are Windows-1252.
    [[nodiscard]] const Render::Text::ITextMeasure& CanvasMeasure() const;

    // The viewport of the last 3D pass the scene's frame began, on screen: the create preview's, once its window is
    // open.
    [[nodiscard]] glm::ivec4 LastModelViewport() const;

    // The texture slots the documents' commands used since ForgetTheGuiSlots, in the order they were drawn.
    [[nodiscard]] const std::vector<std::uint32_t>& GuiSlotsDrawn() const
    {
        return m_guiSlots;
    }
    void ForgetTheGuiSlots()
    {
        m_guiSlots.clear();
    }

    // The left button down or up as Main routes it, with no frame.
    void SendTheLeftButton(bool down);
    // Moves the mouse to the middle of a pixel of `canvas`'s area, the way Main routes it: the host first.
    void MoveTo(Ui::Point areaPixel, Render::Canvas canvas = Render::Canvas::Scene);

private:
    void Send(const Input::InputEvent& event);
    [[nodiscard]] std::string StepState(std::uint32_t before, std::uint32_t stepped) const;
    std::string StepFrame();
    std::string DrawFrame();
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
    bool m_cursor = true;
    bool m_lendsTheWorld = false;
    std::vector<std::uint32_t> m_guiSlots;
    std::uint64_t m_stepRands = 0;
    std::uint64_t m_drawRands = 0;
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
    // The columns of each letter the state's text is measured and drawn with: CodedLetters' 6, or wider for a state
    // that needs a text longer than its box.
    int letterWidth = CodedLetters::LetterWidth;
};

// Every state, in the order it is recorded.
[[nodiscard]] std::span<const FrontEndState> FrontEndStates();

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> FrontEndScreens{{{1024, 768}, {1920, 1080}}};

// `state` drawn by the ported code on `screen`: the vertices (a text named by the letters it shows).
[[nodiscard]] RecordedCase DrawnState(const FrontEndState& state, Core::PixelSize screen, const Tables::GameData& data);

struct DrawnZone
{
    std::string name;
    // -1 for a zone without one.
    int index = -1;
    // In the pixels of the area of `canvas`.
    Ui::Rect place;
};

// What the documents of the login's `state` drew on `screen`, kept to be drawn again through a backend: the commands
// with their meshes and the textures the host uploaded (art as GuiTextures sampled it, and its texts). Empty for a
// state the documents do not draw.
struct DocumentsDrawn
{
    std::vector<GuiPiece> pieces;
    std::vector<Data::Textures::LoadedTexture> textures;
    // The canvas and the zones of the last window drawn, and what the documents wrote in the log.
    Render::CanvasTransform canvas;
    std::vector<DrawnZone> zones;
    RecordingSink log;
};
// The skin whose documents draw a state: season1's, or another, with other files than the repository's if any.
struct SkinToDraw
{
    std::string name = std::string(Gui::Season1Skin);
    const Gui::ISkinFiles* files = nullptr;
};
[[nodiscard]] DocumentsDrawn DrawnOnTheDocuments(const FrontEndState& state, Core::PixelSize screen,
                                                 const Tables::GameData& data, const SkinToDraw& skin = {});

// The art a screen group's states draw with, as the texture sets name it: the login's (its set, the windows' and the
// first pair of credits' illustrations) or the selection's (its set and the windows').
[[nodiscard]] std::vector<Data::Textures::TextureSetEntry> ArtEntriesOf(FrontEndScreen group);

// How the letters of the quads of the state `stateName` stand in the recorded texts: `Anywhere` for the balloons'
// states and the selection's Esc window (a label cut at its left), `FromTheStart` for every other.
[[nodiscard]] ShownLetters ShownLettersOf(std::string_view stateName);

// What the scenes' frames leave on `screen`: the bottom texts, the loading screens and the windows each scene state
// opens, as the scene's stages draw them with no cursor (the texts stage alone, and the windows stage over it).
struct SceneLayers
{
    // Each layer by name, the first frame's with its cursor, and the pieces a frame flushed apart (name/<n>).
    std::vector<RecordedCase> cases;
    // The login layers' documents' texts, by the layer's name (their vertices are not in `cases`).
    std::vector<RecordedCase> guiTexts;
    // For each layer, the cloth's rand() its last frame's step and draw took (rand.txt).
    std::vector<std::string> rands;
};
[[nodiscard]] SceneLayers DrawnSceneLayers(Core::PixelSize screen);

// The data's Text.bmd with the texts at `changed`'s indices replaced, read from the XOR3 file the table comes from.
[[nodiscard]] Tables::TextTable TextsWith(const Tables::GameData& data,
                                          const std::map<std::size_t, std::string>& changed);

// The create preview's viewport for each class on `screen`, one line each (preview.txt).
[[nodiscard]] std::vector<std::string> PreviewViewports(Core::PixelSize screen);
} // namespace Client::Tests
