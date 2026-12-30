#include "support/ScriptedClientRun.h"

#include "App/GameClient.h"
#include "Assets/ArtSampling.h"
#include "Audio/IMusicStream.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/LocalTime.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ServerAddress.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/ILoopClient.h"
#include "Session/RuntimeStates.h"
#include "Session/ServerSession.h"
#include "Tables/GameData.h"
#include "Ui/ChatLog.h"
#include "Ui/PanelRegistry.h"
#include "support/AppPrinters.h"
#include "support/CodedLetters.h"
#include "support/GoldenDir.h"
#include "support/RecordedLanguage.h"
#include "support/ScenePrinters.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr auto FrameTime = std::chrono::milliseconds{40};
// main.cpp takes these from the time of day, std::random_device and the system's local time.
constexpr std::uint32_t CrtSeed = 1;
constexpr std::uint32_t LoginSeed = 1;
constexpr std::uint32_t PaddingSeed = 1;
constexpr Core::LocalTime FixedLocalTime{.month = 11, .day = 26, .hour = 12, .minute = 0};
constexpr std::string_view Version = "0.0.0";

Core::Expected<std::vector<std::byte>, std::string> BytesOfHex(std::string_view hex)
{
    std::string digits;
    for (const char digit : hex)
    {
        if (digit != ' ')
        {
            digits.push_back(digit);
        }
    }
    if (digits.size() % 2 != 0)
    {
        return Core::Unexpected(std::format("odd hex: {}", hex));
    }
    std::vector<std::byte> bytes;
    for (std::size_t index = 0; index < digits.size(); index += 2)
    {
        bytes.push_back(static_cast<std::byte>(std::stoi(digits.substr(index, 2), nullptr, 16)));
    }
    return bytes;
}

std::optional<Input::Key> KeyNamed(std::string_view name)
{
    const auto offset = [](Input::Key first, int count)
    { return static_cast<Input::Key>(static_cast<int>(first) + count); };
    if (name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z')
    {
        return offset(Input::Key::A, name[0] - 'A');
    }
    if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
    {
        return offset(Input::Key::Digit0, name[0] - '0');
    }
    static constexpr std::array<std::pair<std::string_view, Input::Key>, 23> Named{{
        {"Escape", Input::Key::Escape},
        {"Enter", Input::Key::Enter},
        {"Space", Input::Key::Space},
        {"Tab", Input::Key::Tab},
        {"Backspace", Input::Key::Backspace},
        {"Up", Input::Key::Up},
        {"Down", Input::Key::Down},
        {"Left", Input::Key::Left},
        {"Right", Input::Key::Right},
        {"PageUp", Input::Key::PageUp},
        {"PageDown", Input::Key::PageDown},
        {"Home", Input::Key::Home},
        {"End", Input::Key::End},
        {"Delete", Input::Key::Delete},
        {"ShiftLeft", Input::Key::ShiftLeft},
        {"CtrlLeft", Input::Key::CtrlLeft},
        {"AltLeft", Input::Key::AltLeft},
        {"F1", Input::Key::F1},
        {"F2", Input::Key::F2},
        {"F3", Input::Key::F3},
        {"F4", Input::Key::F4},
        {"F5", Input::Key::F5},
        {"PrintScreen", Input::Key::PrintScreen},
    }};
    for (const auto& [keyName, key] : Named)
    {
        if (keyName == name)
        {
            return key;
        }
    }
    return std::nullopt;
}

std::optional<Input::MouseButton> ButtonNamed(std::string_view name)
{
    if (name == "left")
    {
        return Input::MouseButton::Left;
    }
    if (name == "right")
    {
        return Input::MouseButton::Right;
    }
    if (name == "middle")
    {
        return Input::MouseButton::Middle;
    }
    return std::nullopt;
}

std::string HexOf(std::span<const std::byte> bytes)
{
    std::string hex;
    for (const std::byte value : bytes)
    {
        hex += std::format("{}{:02x}", hex.empty() ? "" : " ", std::to_integer<int>(value));
    }
    return hex;
}

std::string PositionOf(glm::vec3 position)
{
    return std::format("{} {} {}", position.x, position.y, position.z);
}

// The GUI host as Main makes it (without the dev tools), or none, with the failure reported.
std::unique_ptr<Gui::GuiHost> OpenTheGui(const Gui::ISkinFiles& skins, const ScriptedClientDevices& devices,
                                         Core::IClock& clock, Core::Log& log, const std::filesystem::path& dataRoot)
{
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = devices.textures,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = dataRoot,
                                                      .skins = skins,
                                                      .fonts = CodedLettersFor,
                                                      .artSampling = Assets::SamplingOfArt},
                                     devices.screen);
    if (!host.HasValue())
    {
        ADD_FAILURE() << host.Error();
        return nullptr;
    }
    host.Value()->SetLanguage(RecordedLanguage);
    return std::move(host).Value();
}
} // namespace

std::vector<std::string> SplitTabs(const std::string& line)
{
    std::vector<std::string> fields;
    std::istringstream stream(line);
    for (std::string field; std::getline(stream, field, '\t');)
    {
        fields.push_back(field);
    }
    return fields;
}

Core::Expected<Script, std::string> ReadScript(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file)
    {
        return Core::Unexpected(std::format("{} does not open", path.string()));
    }
    Script script;
    std::string line;
    std::getline(file, line);
    for (int number = 2; std::getline(file, line); ++number)
    {
        if (line.empty() || line.starts_with('#'))
        {
            continue;
        }
        const std::vector<std::string> fields = SplitTabs(line);
        if (fields.size() < 2)
        {
            return Core::Unexpected(std::format("{}:{}: frame and event are required", path.string(), number));
        }
        ScriptRow row{.frame = std::stoi(fields[0]), .event = fields[1], .value = fields.size() > 2 ? fields[2] : ""};
        if (!script.rows.empty() && row.frame < script.rows.back().frame)
        {
            return Core::Unexpected(std::format("{}:{}: frames go up", path.string(), number));
        }
        if (row.event == "end")
        {
            script.frames = row.frame;
        }
        script.rows.push_back(std::move(row));
    }
    if (script.frames == 0)
    {
        return Core::Unexpected(std::format("{} has no end row", path.string()));
    }
    return script;
}

void RecordingPlayback::PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop)
{
    Note("play-sound",
         std::format("{:#04x}{}{}", id, loop ? " loop" : "", origin ? " at " + PositionOf(*origin) : std::string()));
}

void RecordingPlayback::StopSound(std::int32_t id, bool rewind)
{
    Note("stop-sound", std::format("{:#04x}{}", id, rewind ? " rewind" : ""));
}

// The goldens keep the original's requests; whether MuRet repeats the track (ADR 0037) is not one of them.
void RecordingPlayback::Play(std::string_view relativePath, Audio::MusicRepeat /*repeat*/)
{
    Note("play-music", relativePath);
}

void RecordingPlayback::Stop()
{
    Note("stop-music", "");
}

int RecordingPlayback::ProgressPercent() const
{
    return 0;
}

void RecordingPlayback::SetEffectsVolume(std::uint8_t level)
{
    Note("volume", std::to_string(level));
}

// The listener follows the hero every drawn frame, which the original never did (its 3D was off, 0x7238f7): the goldens
// keep the requests the research pins, not where the player hears from.
void RecordingPlayback::SetListener(glm::vec3 /*position*/, glm::vec3 /*forward*/) {}

void RecordingPlayback::RegisterSound(std::int32_t id, std::string_view path)
{
    Note("register", std::format("{:#04x} {}", id, path));
}

void RecordingPlayback::ReleaseWorldSounds()
{
    Note("release", "");
}

void RecordingPlayback::SetFrame(int frame)
{
    m_frame = std::to_string(frame);
}

const std::vector<std::string>& RecordingPlayback::Rows() const
{
    return m_rows;
}

void RecordingPlayback::Note(std::string_view event, std::string_view value)
{
    m_rows.push_back(std::format("{}\t{}\t{}", m_frame, event, value));
}

AfterTheDrawTarget::AfterTheDrawTarget(Render::Frame::IFrameTarget& target,
                                       std::function<void(Render::Frame::SceneCanvas&)> afterTheDraw)
    : m_target(target), m_afterTheDraw(std::move(afterTheDraw))
{
}

void AfterTheDrawTarget::SetBackground(const glm::vec3& color)
{
    m_target.SetBackground(color);
}

Render::Frame::SceneCanvas& AfterTheDrawTarget::BeginFrame(Core::Duration frameClock)
{
    m_canvas = &m_target.BeginFrame(frameClock);
    return *m_canvas;
}

void AfterTheDrawTarget::Present()
{
    if (m_canvas != nullptr)
    {
        m_afterTheDraw(*m_canvas);
    }
    m_canvas = nullptr;
    m_target.Present();
}

void AfterTheDrawTarget::Discard()
{
    m_canvas = nullptr;
    m_target.Discard();
}

ScriptedClientRun::ScriptedClientRun(const std::filesystem::path& dataRoot, const Tables::GameData& data,
                                     const ScriptedClientDevices& devices, AfterTheDraw afterTheDraw,
                                     const std::filesystem::path& screenshotFolder)
    : m_skins(RepoDataDir().parent_path() / "Interface"), m_gui(OpenTheGui(m_skins, devices, m_clock, m_log, dataRoot)),
      m_afterTheDraw(std::move(afterTheDraw)), m_target(devices.frame,
                                                        [this](Render::Frame::SceneCanvas& canvas)
                                                        {
                                                            if (m_afterTheDraw)
                                                            {
                                                                m_afterTheDraw(m_frame, canvas);
                                                            }
                                                        }),
      m_client(data,
               App::GameClientDevices{.frame = m_target,
                                      .textures = devices.textures,
                                      .textMeasure = m_measure,
                                      .screenReader = devices.screenReader,
                                      .clock = m_clock,
                                      .log = m_log,
                                      .input = m_input,
                                      .screen = [screen = devices.screen] { return screen; },
                                      .localTime = []() -> Core::Expected<Core::LocalTime, std::string>
                                      { return FixedLocalTime; },
                                      .playback = &m_audio,
                                      .music = &m_audio,
                                      .gui = m_gui.get()},
               App::GameClientOptions{.dataRoot = dataRoot,
                                      .version = std::string(Version),
                                      .stepRate = Kernel::StepRate::Original,
                                      .crtSeed = CrtSeed,
                                      .loginSeed = [] { return LoginSeed; },
                                      .screenshotFolder = screenshotFolder},
               App::GameClientServer{
                   .socket = m_socket,
                   .obfuscation = Network::IdentityObfuscation::Shared(),
                   .keys = GameClientKeys(),
                   .settings = Session::SessionSettings{.connectServer = FrontEnd::ServerAddress{"10.0.0.1", 44405}},
                   .autoLogin = FrontEnd::Credentials{"user0001", "pass0002"},
                   .paddingSeed = PaddingSeed})
{
}

Core::Expected<void, std::string> ScriptedClientRun::Start()
{
    return m_client.Start();
}

void ScriptedClientRun::Send(const Input::InputEvent& event)
{
    const bool taken = m_gui != nullptr && m_gui->Offer(event, m_input);
    m_input.Apply(taken ? Input::InputEvent{.kind = Input::InputEvent::Kind::Message} : event);
}

Core::Expected<void, std::string> ScriptedClientRun::Apply(const ScriptRow& row)
{
    if (row.event == "gs" || row.event == "gs-encrypted")
    {
        auto bytes = BytesOfHex(row.value);
        if (!bytes.HasValue())
        {
            return Core::Unexpected(bytes.Error());
        }
        m_socket.reads.push_back(row.event == "gs" ? std::move(bytes).Value()
                                                   : FromTheGameServer(bytes.Value(), m_serverSerials));
        return {};
    }
    if (row.event == "key-down" || row.event == "key-up")
    {
        const std::optional<Input::Key> key = KeyNamed(row.value);
        if (!key)
        {
            return Core::Unexpected(std::format("unknown key {}", row.value));
        }
        Send(Input::InputEvent{.kind = row.event == "key-down" ? Input::InputEvent::Kind::KeyDown
                                                               : Input::InputEvent::Kind::KeyUp,
                               .key = *key});
        return {};
    }
    if (row.event == "button-down" || row.event == "button-up")
    {
        const std::optional<Input::MouseButton> button = ButtonNamed(row.value);
        if (!button)
        {
            return Core::Unexpected(std::format("unknown button {}", row.value));
        }
        Send(Input::InputEvent{.kind = row.event == "button-down" ? Input::InputEvent::Kind::ButtonDown
                                                                  : Input::InputEvent::Kind::ButtonUp,
                               .button = *button});
        return {};
    }
    if (row.event == "mouse")
    {
        float x = 0.0f;
        float y = 0.0f;
        std::istringstream(row.value) >> x >> y;
        Send(Input::InputEvent{.kind = Input::InputEvent::Kind::Motion, .x = x, .y = y});
        return {};
    }
    if (row.event == "text")
    {
        Input::InputEvent event{.kind = Input::InputEvent::Kind::Text};
        event.text = row.value;
        Send(event);
        return {};
    }
    if (row.event == "end")
    {
        return {};
    }
    return Core::Unexpected(std::format("unknown event {}", row.event));
}

void ScriptedClientRun::RunFrame()
{
    m_audio.SetFrame(m_frame);
    m_audioBefore = m_audio.Rows().size();
    const std::size_t sentBefore = m_socket.sent.size();
    Scenes::ILoopClient& loop = m_client.Loop();
    loop.Poll();
    loop.Step(m_input);
    m_input.ConsumeEdges();
    static_cast<void>(loop.TakeTheSceneChange());
    if (!loop.HoldsTheLastFrame())
    {
        loop.Render();
    }
    loop.FinishTheLoop();
    m_sentThisFrame = std::span(m_socket.sent).subspan(sentBefore);
    m_clock.Advance(FrameTime);
    ++m_frame;
}

bool ScriptedClientRun::Play(const Script& script, const std::function<void(int frame)>& afterTheFrame)
{
    const auto started = Start();
    EXPECT_TRUE(started.HasValue()) << started.Error();
    if (!started.HasValue())
    {
        return false;
    }
    auto row = script.rows.begin();
    for (int frame = 0; frame <= script.frames; ++frame)
    {
        for (; row != script.rows.end() && row->frame == frame; ++row)
        {
            const auto applied = Apply(*row);
            EXPECT_TRUE(applied.HasValue()) << "frame " << frame << ": " << applied.Error();
        }
        RunFrame();
        if (afterTheFrame)
        {
            afterTheFrame(frame);
        }
        if (const auto failure = Failure())
        {
            ADD_FAILURE() << "frame " << frame << ": " << *failure;
            return false;
        }
    }
    return true;
}

std::optional<std::string> ScriptedClientRun::Failure() const
{
    const std::optional<App::GameExit> exit = m_client.Exit();
    if (!exit)
    {
        return std::nullopt;
    }
    return exit->message.empty() ? std::string("the client quit") : exit->message;
}

App::GameClient& ScriptedClientRun::Client()
{
    return m_client;
}

std::optional<Kernel::SceneId> ScriptedClientRun::CurrentScene() const
{
    return m_client.CurrentScene();
}

const std::vector<std::string>& ScriptedClientRun::AudioRows() const
{
    return m_audio.Rows();
}

std::span<const std::byte> ScriptedClientRun::SentThisFrame() const
{
    return m_sentThisFrame;
}

std::string ScriptedClientRun::Trace()
{
    std::string trace = std::format("scene {} session {}", ::testing::PrintToString(m_client.CurrentScene()),
                                    ::testing::PrintToString(m_client.Session()->State()));
    for (const Network::Packet& packet : AsTheGameServerReceives(m_sentThisFrame, m_traceSerials).packets)
    {
        trace += "\n  sent " + HexOf(packet.Bytes());
    }
    for (const std::string& row : std::span(m_audio.Rows()).subspan(m_audioBefore))
    {
        const std::vector<std::string> fields = SplitTabs(row);
        trace += "\n  audio " + fields[1] + (fields.size() > 2 ? " " + fields[2] : "");
    }
    if (m_client.CurrentScene() == Kernel::SceneId::Game)
    {
        trace += WorldTrace();
    }
    return trace;
}

std::string ScriptedClientRun::WorldTrace()
{
    const Kernel::WorldState& world = m_client.World();
    const Session::RuntimeStates& runtime = world.States();
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    const Ui::PanelState& panels = world.Panels();
    std::string trace = std::format("\n  map {} life {} mana {} zen {} panels inventory {} npc shop {} event {}",
                                    Client::Maps::Number(world.CurrentMap()), own.life, own.mana, own.zen,
                                    panels.inventory, panels.npcShop, panels.eventNpc);
    const auto actors = world.Actors();
    for (std::size_t index = 0; index < actors.size(); ++index)
    {
        const Kernel::ActorState& actor = actors[index];
        if (actor.alive)
        {
            trace += std::format("\n  actor {}{} key {:04x} type {} cell ({}, {}) action {}", index,
                                 index == world.HeroIndex() ? " (hero)" : "", actor.key, actor.type,
                                 static_cast<int>(actor.position.x / 100.0f),
                                 static_cast<int>(actor.position.y / 100.0f), actor.animation.action);
        }
    }
    if (!runtime.chat.log.entries.empty())
    {
        const Ui::ChatEntry& newest = runtime.chat.log.entries.front();
        trace += std::format("\n  chat {} lines, the newest {}: {} ({})", runtime.chat.log.entries.size(), newest.name,
                             newest.text, newest.type);
    }
    return trace;
}
} // namespace Client::Tests
