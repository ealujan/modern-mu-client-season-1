#pragma once

#include "App/GameClient.h"
#include "Audio/IMusicStream.h"
#include "Audio/Playback.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Kernel/SceneId.h"
#include "Network/PacketSerials.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ITextureStore.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/LetterMeasure.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tables
{
struct GameData;
} // namespace Client::Tables

// The run of the behavior golden (tests/characterization, README.md): a scene script drives the whole client,
// App::GameClient, frame by frame, with fixed seeds, a fixed local time and a clock that moves 40 ms a frame. The
// golden draws into a frame target that records; the parity tests of tests/render_parity draw into OpenGL's and SDL
// GPU's.
namespace Client::Tests
{
struct ScriptRow
{
    int frame = 0;
    std::string event;
    std::string value;
};

// A scene: what happens at each frame, until the frame of its `end` row.
struct Script
{
    std::vector<ScriptRow> rows;
    int frames = 0;
};

// The fields of a line of a scene or a golden, split at its tabs.
[[nodiscard]] std::vector<std::string> SplitTabs(const std::string& line);

[[nodiscard]] Core::Expected<Script, std::string> ReadScript(const std::filesystem::path& path);

// The audio devices of the harness: one row per call, with the frame that made it ("start" before the first frame).
class RecordingPlayback final : public Audio::IPlayback, public Audio::IMusicStream
{
public:
    void PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop) override;
    void StopSound(std::int32_t id, bool rewind) override;
    void Play(std::string_view relativePath) override;
    void Stop() override;
    [[nodiscard]] int ProgressPercent() const override;
    void SetEffectsVolume(std::uint8_t level) override;
    void SetListener(glm::vec3 position) override;
    void RegisterSound(std::int32_t id, std::string_view path) override;
    void ReleaseWorldSounds() override;

    void SetFrame(int frame);
    [[nodiscard]] const std::vector<std::string>& Rows() const;

private:
    void Note(std::string_view event, std::string_view value);

    std::string m_frame = "start";
    std::vector<std::string> m_rows;
};

// What a run draws through and reads the screen with, and the screen it tells the client it has. They outlive the run.
struct ScriptedClientDevices
{
    Render::Frame::IFrameTarget& frame;
    Render::ITextureStore& textures;
    Render::Frame::IScreenReader& screenReader;
    Core::PixelSize screen;
};

// Called after each frame's draw, before its Present, where a screenshot reads the screen (Screenshots::AfterTheDraw):
// the frame's number and its canvas, which still gathers the end of its 3D and of its 2D.
using AfterTheDraw = std::function<void(int frame, Render::Frame::SceneCanvas& canvas)>;

// `target`, with `afterTheDraw` called before each Present with the canvas of the frame BeginFrame opened.
class AfterTheDrawTarget final : public Render::Frame::IFrameTarget
{
public:
    AfterTheDrawTarget(Render::Frame::IFrameTarget& target,
                       std::function<void(Render::Frame::SceneCanvas&)> afterTheDraw);

    void SetBackground(const glm::vec3& color) override;
    Render::Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    void Present() override;
    void Discard() override;

private:
    Render::Frame::IFrameTarget& m_target;
    std::function<void(Render::Frame::SceneCanvas&)> m_afterTheDraw;
    // The open frame's, until its Present or Discard.
    Render::Frame::SceneCanvas* m_canvas = nullptr;
};

// The client of App::GameClient, with doubles for the socket, the clock, the text measure and the audio, fixed seeds
// and a fixed local time, a season1 GUI host, and AutoLogin choosing the first server and sending the account, as with
// --auto-login. No clipboard or friend chat rooms. It draws through the devices it is given.
class ScriptedClientRun
{
public:
    ScriptedClientRun(const std::filesystem::path& dataRoot, const Tables::GameData& data,
                      const ScriptedClientDevices& devices, AfterTheDraw afterTheDraw = {},
                      const std::filesystem::path& screenshotFolder = {});

    ScriptedClientRun(const ScriptedClientRun&) = delete;
    ScriptedClientRun& operator=(const ScriptedClientRun&) = delete;
    ScriptedClientRun(ScriptedClientRun&&) = delete;
    ScriptedClientRun& operator=(ScriptedClientRun&&) = delete;
    ~ScriptedClientRun() = default;

    Core::Expected<void, std::string> Start();

    // One row of a scene: a packet from the server, a key, a button, the mouse or text.
    Core::Expected<void, std::string> Apply(const ScriptRow& row);

    // One frame as GameLoop runs it with one step: the network, the step, the draw unless the scene holds the last
    // frame, and the end of the loop. Then the clock moves one step.
    void RunFrame();

    // Starts the client and plays `script` from frame 0 to its end row: each frame applies its rows, runs (RunFrame)
    // and calls `afterTheFrame` with its number. A start, a row or a frame that fails fails the test; a start or a
    // frame that fails also ends the run, and Play returns false.
    bool Play(const Script& script, const std::function<void(int frame)>& afterTheFrame = {});

    // What stops main.cpp's loop, as a test failure.
    [[nodiscard]] std::optional<std::string> Failure() const;

    [[nodiscard]] App::GameClient& Client();
    // What the game has been given of the scripted input: not what a GUI window took.
    [[nodiscard]] const Input::InputState& Input() const;
    [[nodiscard]] std::optional<Kernel::SceneId> CurrentScene() const;
    [[nodiscard]] const std::vector<std::string>& AudioRows() const;
    // The bytes the client sent during the last frame, as they left the socket.
    [[nodiscard]] std::span<const std::byte> SentThisFrame() const;

    // The last frame's scene, session state and the packets the server read from it, to write a scene.
    [[nodiscard]] std::string Trace();

private:
    // An input event as Main routes it (Platform::Sdl::PumpEvents with the host's offer): the game gets it unless a
    // window took it, and then it gets a message.
    void Send(const Input::InputEvent& event);

    // The state that FrameDigest hashes, in words.
    [[nodiscard]] std::string WorldTrace();

    RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Info};
    FakeClock m_clock;
    LetterMeasure m_measure;
    Input::InputState m_input;
    FakeSocket m_socket;
    RecordingPlayback m_audio;
    // The season1 GUI host as Main builds it, over the repository's skins, so that the game scene opens the bar's
    // documents. Every scripted event is offered to it first, as Main does; no scene puts the mouse on the bar.
    Gui::FolderSkinFiles m_skins;
    std::unique_ptr<Gui::GuiHost> m_gui;
    AfterTheDraw m_afterTheDraw;
    AfterTheDrawTarget m_target;
    App::GameClient m_client;
    Network::PacketSerials m_serverSerials;
    Network::PacketSerials m_traceSerials;
    std::span<const std::byte> m_sentThisFrame;
    std::size_t m_audioBefore = 0;
    // The frame that runs, or the next one between frames.
    int m_frame = 0;
};
} // namespace Client::Tests
