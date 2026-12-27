#pragma once

#include "support/GuiAudit.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Session/GamePanelSet.h"
#include "scenes/test_game_t16_support.h"
#include "support/EventMaps.h"
#include "support/GuiParity.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// A game scene as Main makes it, with the GUI host and the season1 documents, and the recording of what it does
// (interface step 6, S4): each frame's line (the state after the step, the rand() after the draw with the texts it
// drew, the packets the GameServer got, and a family's probe) and the presses that make them, so a family records its
// ported behavior before it changes and replays it after.
namespace Client::Tests
{
// The repository's skins, with a text after one file's own (a rule that moves a zone or a window), and the skins of the
// GUI tests' own data (tests/gui/data/skins: movida), which only answer for what the repository's lack. The skin movida
// is season1 with its own documents in place of season1's: a skin brings a family whole (GuiHost::OpenSet), so the
// documents its folder lacks are read from season1's. So is cambiada, which only swaps two buttons.
class GuiSkins final : public Gui::ISkinFiles
{
public:
    void Append(std::string file, std::string text);

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override;
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override;
    [[nodiscard]] bool HasFolder(std::string_view path) const override;

private:
    // The path in season1 of a file of movida or cambiada; the path itself for another skin's.
    [[nodiscard]] static std::string Season1sOf(std::string_view path);

    Gui::FolderSkinFiles m_files{RepoDataDir().parent_path() / "Interface"};
    Gui::FolderSkinFiles m_tests{RepoDataDir().parent_path().parent_path() / "tests" / "gui" / "data"};
    std::string m_file;
    std::string m_text;
};

enum class Gesture : std::uint8_t
{
    Hover,
    Left,
    Right,
    Key,
    CtrlKey,
    // Text typed into a field (the front end's windows); the game scene's scripts do not use it.
    Type,
    // `text` as the text-input event the platform sends for typed characters (the focused EDIT takes it).
    Text,
    // The wheel turned `notches` over the point (the first notch up is positive, as the platform reports it).
    Wheel,
    // The left button down at the point, the mouse moved to `to` with it held (one frame there), and let go.
    Drag,
    // The left button down at the point for `frames` frames (the first and the ones held), and let go.
    Held,
};

// A gesture at a point of a canvas, in reference units: the mouse goes to the screen pixel the point maps to at the
// interface size now. `key` is the one pressed by Key, and with Ctrl by CtrlKey; `note` names the press in each of its
// frames' lines.
struct ScenePress
{
    Gesture gesture = Gesture::Hover;
    Render::Canvas canvas = Render::Canvas::Hud;
    glm::vec2 reference{};
    Input::Key key{};
    std::string note;
    std::string text{};
    // Wheel: the notches turned. Drag: where the mouse is dragged to.
    float notches = 0.0f;
    glm::vec2 to{};
    // Held: the frames the button stays down.
    std::int32_t frames = 0;
};

class GuiScene;

// What a family adds to a frame's line, read after its draw: its windows' state, its helps.
using Probe = std::function<std::string(const GuiScene&)>;

// A text as a line of the recording holds it: a byte outside printable ASCII, a backslash and a bar as \xNN.
[[nodiscard]] std::string Escaped(std::string_view text);

// The calls of rand() from `from` to `to`.
[[nodiscard]] std::uint64_t RandomsBetween(std::uint32_t from, std::uint32_t to);

// The game scene, in Lorencia unless StartsIn names a map, on a screen, with the GUI host as Main makes it and the
// panels' owners. A fixture: its SetUp enters the game, takes its 31 first steps and calls TheWorld, where a family
// sets its state.
class GuiScene : public T16::SceneTest
{
public:
    explicit GuiScene(Core::PixelSize screen = {1920, 1080});

    // A frame as Main runs it: the step, the host's update, the draw and the network. Its line: the state after the
    // step and after the draw, what went to the GameServer, and the probe's.
    std::string FrameLine(std::string_view label, const Probe& probe = {});
    // The friend chat rooms' connections: the session opens one per room answer (Messenger's JoinTheRoom), here with a
    // fake socket each. `TakeTheChatRoomBytes` is what each of them was given since the last call, in hex, by room
    // socket in the order they opened; empty if nothing.
    void EnableTheChatRooms();
    [[nodiscard]] std::string TakeTheChatRoomBytes();
    // A frame whose line the test does not read.
    void Run(std::string_view label);
    // The press's frames: the mouse there for a frame, then the button or the keys down for one and up for one.
    std::vector<std::string> Play(const ScenePress& press, const Probe& probe = {});
    std::vector<std::string> PlayTheScript(std::span<const ScenePress> script, const Probe& probe = {});

    // The panels' bits that PanelRegistry finds open, asked with a rand() of its own.
    [[nodiscard]] std::uint32_t OpenPanels() const;
    [[nodiscard]] const Kernel::WorldState& World() const
    {
        return *m_world;
    }
    // Whether a window of the host shows that skin document.
    [[nodiscard]] bool DocumentOpen(std::string_view document) const;
    [[nodiscard]] Core::PixelSize Screen() const
    {
        return m_screen;
    }

protected:
    void SetUp() override;
    void TearDown() override;
    // The map the scene starts in, entered before the scene; none is Lorencia.
    virtual std::optional<EntryMap> StartsIn() const
    {
        return std::nullopt;
    }
    // Whether SetUp hides the siege panel that the castle's map gives a hero without a guild.
    virtual bool HidesTheSiegePanel() const
    {
        return true;
    }
    // Whether this script's texts over the scene may come from the text drawer: only a piece that is not a document
    // yet.
    virtual PortedTexts TextsOfTheScript() const
    {
        return PortedTexts::None;
    }
    // Where a family sets its world after the first steps.
    virtual void TheWorld() {}
    // The skin the scene's host opens its documents from; season1's, which a skin without a document falls back to.
    virtual std::string SkinName() const
    {
        return std::string(Gui::Season1Skin);
    }
    // What the scene reads of the load for its set names and set tooltips; none by default.
    virtual Scenes::GameChatTables ChatTables()
    {
        return {};
    }

    // Whether the scene gets the world entry's resources, which the letters' portrait is built from; not by default.
    virtual bool LendsTheWorldEntry() const
    {
        return false;
    }

    // The scene entered with the host, before its first step.
    void EnterTheGame();
    // Main's routing (Platform::Sdl::PumpEvents with the host's offer): the game gets what no window took.
    void Send(const Input::InputEvent& event);
    void Button(Input::MouseButton button, bool down);
    // To that point of the canvas of the screen, at the interface size now.
    void MoveTo(float x, float y, Render::Canvas canvas = Render::Canvas::Hud);
    void MoveToPixel(float x, float y);

    RecordingSink m_guiSink;
    Core::Log m_guiLog{m_guiSink, Core::LogLevel::Debug};
    FakeClock m_guiClock;
    FakeTextureStore m_guiTextures;
    GuiSkins m_skins;
    std::unique_ptr<Gui::GuiHost> m_gui;
    std::optional<Session::GamePanelSet> m_panels;
    std::size_t m_texts = 0;
    // What each room's socket was given (a copy: the socket goes with its room), and how much of it the lines showed.
    std::deque<std::vector<std::byte>> m_roomSent;
    std::vector<std::size_t> m_roomSeen;

    // A point of the frame where the GUI drew: the frame's events before it, whether it drew anything, its texts
    // (read back from CodedLetters) with how many of the text drawer's came before them, and where it drew.
    struct GuiPoint
    {
        std::size_t frame = 0;
        std::size_t events = 0;
        bool drew = false;
        std::size_t textsBefore = 0;
        std::vector<std::string> texts;
        // Whether a faint text was left out of them.
        bool faint = false;
        // How many vertices it drew, and where (in screen pixels) the first is.
        std::size_t vertices = 0;
        float firstX = 0.0f;
        // What the frame's batch hands to a quad when the GUI draws.
        BatchHandOff handOff{};
        float firstY = 0.0f;
        // The colour of each vertex it drew with a texture (its texts, where it draws no art).
        std::vector<std::array<std::uint32_t, 4>> textColors{};
        // And each one's blend.
        std::vector<Render::GuiBlend> textBlends{};
        // FNV-1a over the bits of every vertex it drew (place, uv, color, blend) and what it drew from (the art's slot,
        // a text's pixels: ok and ok2 lie on the same vertices), so that two frames' GUI draws can be told apart
        // without keeping them.
        std::uint32_t vertexHash = 0x811c9dc5u;
        // The vertices it drew from the art, their texture empty: what a piece's ported quads of art are compared with.
        // Kept only with `m_keepTheArt`.
        std::vector<DrawnVertex> art;
        // The GUI slots of the textures it drew from that are no text.
        std::vector<Render::TextureSlot> drawnFrom{};
    };
    std::vector<GuiPoint> m_guiPoints;
    // Takes out of `points` those that drew only the cursors' art, the cursor's document, and says how many they were.
    [[nodiscard]] std::size_t TakeOutTheCursor(std::vector<GuiPoint>& points) const;
    // A test that reads GuiPoint::art sets it: a long replay would otherwise keep every frame's vertices.
    bool m_keepTheArt = false;
    // A GUI text's name by its slot, with the pixels it was hashed from: most frames draw the same texts.
    struct NamedText
    {
        std::vector<std::uint8_t> pixels;
        std::string name;
    };
    std::map<std::uint16_t, NamedText> m_textNames;
    std::size_t m_guiTexts = 0;

private:
    void RecordTheGui(const Render::GuiDrawList& list);
    // The frame just drawn: nothing over the scene but the sands and the documents (step 6).
    void Audit(std::string_view label) const;
    [[nodiscard]] const std::string& NameOfText(Render::TextureSlot slot);
    [[nodiscard]] std::string StepState(std::uint32_t before, std::uint32_t stepped) const;
    [[nodiscard]] std::string Keys() const;
    std::string NewTexts();
    std::string SentPackets();

    Core::PixelSize m_screen;
};

// The script played on `scene` against the recording at `path`: the frames that differ, each with the line played and
// the one recorded (CompareOrRecord, so with MU_RECORD_GUI_DATA=1 it writes the recording and fails).
[[nodiscard]] std::vector<std::string> ReplayAgainst(GuiScene& scene, const std::filesystem::path& path,
                                                     std::span<const ScenePress> script, const Probe& probe = {},
                                                     std::string_view header = {});
} // namespace Client::Tests
