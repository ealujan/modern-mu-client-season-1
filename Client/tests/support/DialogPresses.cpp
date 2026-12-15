#include "support/DialogPresses.h"

#include "Core/PixelSize.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "FrontEnd/SessionState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Maps/MapId.h"
#include "Scenes/LoadingScene.h"
#include "Terrain/WorldTerrain.h"
#include "FrontEnd/SelectionState.h"
#include "support/GoldenDir.h"
#include "Tables/GameData.h"
#include "support/ServerSessionHarness.h"
#include "support/SessionHarness.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "ChaosMix/ChaosMixState.h"
#include "ChaosMix/JewelBundleList.h"
#include "Social/SocialState.h"
#include "Ui/ChatInput.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "support/DialogScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
using Render::Canvas;

constexpr std::int32_t SettledMouseUpdateTime = 3;

Render::CanvasTransform HudOf(Core::PixelSize screen, Canvas canvas = Canvas::Hud)
{
    return Render::ScreenLayout::For(screen).Transform(canvas);
}

// The unit the game reads for a screen pixel (Ui::MouseInReferenceUnits on the Hud canvas: the floor).
int UnitOfX(const Render::CanvasTransform& hud, int pixel)
{
    return static_cast<int>(std::floor(hud.ToReference({static_cast<float>(pixel), 0.0f}).x));
}

int UnitOfY(const Render::CanvasTransform& hud, int pixel)
{
    return static_cast<int>(std::floor(hud.ToReference({0.0f, static_cast<float>(pixel)}).y));
}

// The first pixel whose unit is at least `unit`, on the axis `unitOf` reads.
template <typename UnitOf> int FirstPixelFrom(int unit, int pixels, UnitOf unitOf)
{
    for (int pixel = 0; pixel < pixels; ++pixel)
    {
        if (unitOf(pixel) >= unit)
            return pixel;
    }
    return pixels;
}

// The last pixel whose unit is at most `unit`.
template <typename UnitOf> int LastPixelUpTo(int unit, int pixels, UnitOf unitOf)
{
    return FirstPixelFrom(unit + 1, pixels, unitOf) - 1;
}

struct PixelSpan
{
    int firstInside = 0;
    int lastInside = 0;
};

PixelSpan PixelsOfX(const Render::CanvasTransform& hud, Span span, int pixels)
{
    const auto unitOf = [&hud](int pixel) { return UnitOfX(hud, pixel); };
    return {FirstPixelFrom(span.low, pixels, unitOf), LastPixelUpTo(span.high, pixels, unitOf)};
}

PixelSpan PixelsOfY(const Render::CanvasTransform& hud, Span span, int pixels)
{
    const auto unitOf = [&hud](int pixel) { return UnitOfY(hud, pixel); };
    return {FirstPixelFrom(span.low, pixels, unitOf), LastPixelUpTo(span.high, pixels, unitOf)};
}
} // namespace

Box BoxOfSize(int left, int top, int width, int height)
{
    return Box{{left, left + width - 1}, {top, top + height - 1}};
}

Box BoxOfEdges(int left, int top, int right, int bottom)
{
    return Box{{left, right}, {top, bottom}};
}

std::vector<EdgePress> EdgePressesOf(const Box& box, Core::PixelSize screen)
{
    const Render::CanvasTransform hud = HudOf(screen, box.canvas);
    const PixelSpan columns = PixelsOfX(hud, box.x, screen.width);
    const PixelSpan rows = PixelsOfY(hud, box.y, screen.height);
    const int middleX = (columns.firstInside + columns.lastInside) / 2;
    const int middleY = (rows.firstInside + rows.lastInside) / 2;
    return {{"left-in", {columns.firstInside, middleY}, true}, {"left-out", {columns.firstInside - 1, middleY}, false},
            {"right-in", {columns.lastInside, middleY}, true}, {"right-out", {columns.lastInside + 1, middleY}, false},
            {"top-in", {middleX, rows.firstInside}, true},     {"top-out", {middleX, rows.firstInside - 1}, false},
            {"bottom-in", {middleX, rows.lastInside}, true},   {"bottom-out", {middleX, rows.lastInside + 1}, false}};
}

MousePixel MiddlePixelOf(const Box& box, Core::PixelSize screen)
{
    const Render::CanvasTransform hud = HudOf(screen, box.canvas);
    const PixelSpan columns = PixelsOfX(hud, box.x, screen.width);
    const PixelSpan rows = PixelsOfY(hud, box.y, screen.height);
    return MousePixel{(columns.firstInside + columns.lastInside) / 2, (rows.firstInside + rows.lastInside) / 2};
}

std::vector<std::string> PacketsOfTheLine(std::string_view line)
{
    constexpr std::string_view Marker = " | sent";
    std::vector<std::string> packets;
    const std::size_t at = line.find(Marker);
    if (at == std::string_view::npos)
        return packets;
    std::string_view rest = line.substr(at + Marker.size());
    rest = rest.substr(0, rest.find(" | "));
    while (!rest.empty())
    {
        rest.remove_prefix(rest.find_first_not_of(' ') == std::string_view::npos ? rest.size()
                                                                                 : rest.find_first_not_of(' '));
        const std::string_view token = rest.substr(0, rest.find(' '));
        if (!token.empty() && token != "-")
            packets.emplace_back(token);
        rest.remove_prefix(token.size());
    }
    return packets;
}

namespace
{
// The last sound requested in a frame line (`sound=` of the frame's step), or -1.
std::vector<int> SoundsOf(const std::vector<std::string>& lines)
{
    constexpr std::string_view Marker = " sound=";
    std::vector<int> sounds;
    for (const std::string& line : lines)
    {
        const std::size_t at = line.find(Marker);
        if (at == std::string::npos)
            continue;
        const std::string_view rest = std::string_view(line).substr(at + Marker.size());
        sounds.push_back(std::atoi(std::string(rest.substr(0, rest.find(' '))).c_str()));
    }
    return sounds;
}

// The dialogs' button sound (0x19) was the last one requested in some frame.
bool ButtonSoundIn(const std::vector<std::string>& lines)
{
    constexpr int ButtonSound = 0x19;
    const std::vector<int> sounds = SoundsOf(lines);
    return std::ranges::find(sounds, ButtonSound) != sounds.end();
}

// The world asks for its own sound in the same step (an ambient one, 12 or 13 here) and the line keeps only the last,
// so a press that closes a dialog and whose frames end in one of those is taken as having sounded too: the frames'
// sounds are in the recording.
bool ButtonSoundOrAmbientIn(const std::vector<std::string>& lines)
{
    constexpr std::array<int, 2> AmbientSounds{12, 13};
    const std::vector<int> sounds = SoundsOf(lines);
    return ButtonSoundIn(lines) ||
           std::ranges::any_of(sounds, [&AmbientSounds](int sound)
                               { return std::ranges::find(AmbientSounds, sound) != AmbientSounds.end(); });
}

// FNV-1a over what the dialogs draw in a frame: the art of the dialogs (their slots), every text (its place, bytes and
// colors). The cursor and the world are left out: the hash differs between two frames only for what a dialog draws.
class DrawHash
{
public:
    void Add(std::uint32_t word)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            m_state = (m_state ^ ((word >> shift) & 0xffu)) * 0x01000193u;
        }
    }
    void Add(float value)
    {
        Add(std::bit_cast<std::uint32_t>(value));
    }
    void Add(std::string_view text)
    {
        for (const char letter : text)
            Add(static_cast<std::uint32_t>(static_cast<unsigned char>(letter)));
        Add(std::uint32_t{0xff});
    }
    [[nodiscard]] std::uint32_t State() const
    {
        return m_state;
    }

private:
    std::uint32_t m_state = 0x811c9dc5u;
};

bool IsDialogArt(const std::optional<Render::TextureSlot>& texture)
{
    if (!texture)
        return false;
    const std::uint16_t slot = texture->value;
    return (slot >= 0xf0 && slot <= 0xf4) || slot == 0xfb || slot == 0xfc || slot == 9 || slot == 0x646;
}

std::uint32_t DialogDrawOf(const RecordedFrame& frame)
{
    DrawHash hash;
    for (const FrameEvent& event : frame.events)
    {
        if (event.kind == FrameEvent::Kind::Quad && IsDialogArt(event.texture))
        {
            hash.Add(std::uint32_t{event.texture->value});
            hash.Add(static_cast<std::uint32_t>(event.blend));
            for (const Render::SpriteVertex& vertex : event.vertices)
            {
                hash.Add(vertex.x);
                hash.Add(vertex.y);
                hash.Add(vertex.u);
                hash.Add(vertex.v);
                hash.Add(vertex.color.red);
                hash.Add(vertex.color.green);
                hash.Add(vertex.color.blue);
                hash.Add(vertex.color.alpha);
            }
        }
        else if (event.kind == FrameEvent::Kind::Text)
        {
            hash.Add(static_cast<std::uint32_t>(event.text.x));
            hash.Add(static_cast<std::uint32_t>(event.text.y));
            hash.Add(event.text.text);
            hash.Add(Render::BitsOf(event.text.style.colors.text));
            hash.Add(Render::BitsOf(event.text.style.colors.background));
            hash.Add(static_cast<std::uint32_t>(event.text.style.font));
        }
    }
    return hash.State();
}

ScenePress ScenePressOf(const PressOf& press, Core::PixelSize screen, std::string_view note)
{
    const Render::CanvasTransform hud = HudOf(screen);
    // A quarter of a pixel in, so that the float round trip through the canvas lands on the pixel.
    const glm::vec2 reference =
        hud.ToReference({static_cast<float>(press.pixel.x) + 0.25f, static_cast<float>(press.pixel.y) + 0.25f});
    ScenePress scenePress{.gesture = press.gesture,
                          .canvas = Canvas::Hud,
                          .reference = reference,
                          .key = press.key,
                          .note = std::string(note),
                          .text = press.text,
                          .notches = press.notches,
                          .to = {},
                          .frames = press.frames};
    return scenePress;
}
} // namespace

void DialogPressScene::SetUp()
{
    constexpr int SettlingSteps = 31;
    GoldenDataTest::SetUp();
    if (HasFatalFailure())
        return;
    auto data = Tables::LoadGameData(m_dataRoot);
    ASSERT_TRUE(data.HasValue()) << data.Error();
    m_data = std::move(data).Value();
    m_world->LendStepTime(m_time);
    Actors::Drawing::InitializeGameItemRenderState(m_world->States().itemRender, m_cloth->random);
    Scenes::LoadingScene loading(Context(), m_models.get());
    const auto loaded = loading.Enter();
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    loading.Step(m_input);
    ASSERT_FALSE(loading.WantsToQuit());
    loading.Leave();
    m_world->OwnCharacter().ClearEquipmentForEntry();
    m_resources.emplace(Resources());
    m_online = std::make_unique<LoggedInSession>(&*m_resources);
    ASSERT_NO_FATAL_FAILURE(m_online->LogIn());
    // The character list, the choice and the entry, as a game that came through the selection (the selection builds its
    // actors on the login map's terrain).
    auto loginTerrain = Terrain::LoadWorldTerrain(RepoDataDir(), 55);
    ASSERT_TRUE(loginTerrain.HasValue()) << loginTerrain.Error();
    m_selection->RetainTerrain(Maps::MapId{55}, std::move(loginTerrain).Value());
    m_online->session.RequestCharacterList();
    m_online->socket.reads = {CharacterListBytes(ServerSessionSupport::TwoCharacters())};
    const auto listed = m_online->session.Poll();
    ASSERT_TRUE(listed.HasValue()) << listed.Error();
    ASSERT_EQ(m_online->session.State(), FrontEnd::SessionState::ChoosingCharacter);
    m_online->session.ChooseCharacter(std::uint8_t{0});
    m_online->session.EnterWorld();
    ReceiveEntry();
    ASSERT_EQ(m_online->session.State(), FrontEnd::SessionState::InWorld);
    ASSERT_NE(m_online->session.ChosenCharacter(), nullptr);
    m_online->socket.sent.clear();
    ASSERT_NO_FATAL_FAILURE(EnterTheGame());
    for (int step = 0; step < SettlingSteps; ++step)
        Step();
    ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
    HideTheSiegePanel();
    TheWorld();
    static_cast<void>(Sent());
    m_inventory = m_world->Inventory();
    m_texts = m_target.Texts().size();
    m_guiTexts = m_guiPoints.size();
}

void DialogPressScene::TheWorld()
{
    // The skills' keys print as 256 numbers in every line: the world with none says "-".
    for (auto& key : World().OwnCharacter().skillKeys[0])
        key = 0xff;
}

std::string DialogPressScene::ProbeOfTheFrame() const
{
    const Ui::GameUiState& ui = m_world->GameUi();
    const ChaosMix::ChaosMixState& mix = m_world->States().chaosMix;
    const ChaosMix::JewelBundleList& list = mix.jewels.bundles;
    return std::format("{} draw={:08x} quit={},{},{} money={}/{} mix={} jewel={}/{}/{}/{}/{} cell={} bundles={}/{}/{}",
                       DialogProbeOf(*m_world), DialogDrawOf(m_target.frames.back()), ui.destroyRequested ? 1 : 0,
                       ui.optionsRequested ? 1 : 0, ui.logoutRequested ? 1 : 0, m_world->ChatInput().typedMoney,
                       m_world->OwnCharacter().zen, mix.chaosMixMode, mix.jewels.mode, mix.jewels.kind,
                       mix.jewels.count, mix.jewels.refusal, mix.jewels.counted, mix.jewels.cell, list.scroll,
                       list.selection, list.rows.size());
}

std::string DialogPressScene::Frame(std::string_view label)
{
    std::string line = FrameLine(label, [this](const GuiScene&) { return ProbeOfTheFrame(); });
    m_caseLines.push_back(line);
    return line;
}

void DialogPressScene::ResetTheWorld()
{
    m_roomsWatched = false;
    // The panels' dialog an earlier case left open (it blocks the panel letters and the next opening).
    Ui::PanelDialogState& panelDialog = m_world->Panels().delegated.panelDialog;
    panelDialog.opened = 0;
    panelDialog.owner = Ui::PanelDialogOwner::None;
    panelDialog.closeField = nullptr;
    m_world->Panels().overlayMode = 0;
    m_world->Dialogs() = Ui::DialogState{};
    m_world->DialogBox() = Ui::DialogBoxState{};
    m_world->ChatInput() = Ui::ChatInputState{};
    m_world->Trade() = Kernel::TradeState{};
    m_world->Mouse().pendingClick = false;
    m_world->Mouse().leftHeld = false;
    // The count of steps since the last button the scene settles at after any press (3 in every recorded case but the
    // first of a scene, which has the 31 steps of its settling): each case starts from the same one.
    m_world->Mouse().updateTime = SettledMouseUpdateTime;
    m_world->GameUi().enterPressed = false;
    m_world->GameUi().destroyRequested = false;
    m_world->GameUi().optionsRequested = false;
    m_world->GameUi().logoutRequested = false;
    // What an earlier case's send left: the lock of the C1 24 (0x78abb39), the item use in flight (0x5767954) and the
    // third byte of the C1 06 26 (0x78abb26), and the confirm box (its id and type) that 0x9c reads.
    m_world->GameUi().field78abb39 = 0;
    m_world->GameUi().field5767954 = 0;
    m_world->GameUi().field78abb26 = 0;
    m_world->States().social.confirmBox = Social::ConfirmBoxState{};
    // The jewel mix and the chaos box mode (the BC is sent once: 0x6e5798).
    m_world->States().chaosMix = ChaosMix::ChaosMixState{};
    m_world->GameUi().focusedList = 0;
    m_world->GameUi().capture = 0;
    m_world->GameUi().chatOpen = false;
    m_world->LastSoundId().reset();
    if (!m_realDialogs.empty())
        m_world->States().tables.dialogs = m_realDialogs;
    if (m_inventory)
        m_world->Inventory() = *m_inventory;
    // The trade of an earlier case (the money box sends its zen only while the trade is open); what closing sends is
    // not this case's.
    Ui::PanelRegistry panels(*m_world, m_cloth->random);
    const auto closed = panels.CloseByMask(Ui::TradePanel);
    EXPECT_TRUE(closed.HasValue()) << (closed.HasValue() ? "" : closed.Error());
    static_cast<void>(Sent());
}

void DialogPressScene::OpenTheState(std::string_view name)
{
    const auto found =
        std::ranges::find_if(DialogStates(), [name](const DialogState& state) { return state.name == name; });
    ASSERT_NE(found, DialogStates().end()) << name;
    DialogSetup setup{.world = *m_world, .data = *m_data, .measure = m_letters, .screen = Screen()};
    found->open(setup);
}

std::uint32_t DialogPressScene::NowMs()
{
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(m_clock.Now()).count());
}

void DialogPressScene::WatchTheChatRooms()
{
    if (!m_roomsEnabled)
        EnableTheChatRooms();
    m_roomsEnabled = true;
    m_roomsWatched = true;
}

void DialogPressScene::UseTheDialogTable(Tables::DialogTable made)
{
    Tables::DialogTable& table = m_world->States().tables.dialogs;
    if (m_realDialogs.empty())
        m_realDialogs = table;
    table = std::move(made);
}

void DialogPressScene::Packet(std::vector<std::byte> plain)
{
    Receive(std::move(plain));
}

std::vector<std::string> DialogPressScene::PlayThePress(const PressOf& press, std::string_view note)
{
    const ScenePress scenePress = ScenePressOf(press, Screen(), note);
    const Probe probe = [this](const GuiScene&) { return ProbeOfTheFrame(); };
    std::vector<std::string> lines = Play(scenePress, probe);
    if (press.doubleClick)
    {
        Send({.kind = Input::InputEvent::Kind::ButtonDoubleClick, .button = Input::MouseButton::Left});
        lines.push_back(FrameLine(std::format("{} double", note), probe));
        Button(Input::MouseButton::Left, false);
        lines.push_back(FrameLine(std::format("{} double up", note), probe));
    }
    m_caseLines.insert(m_caseLines.end(), lines.begin(), lines.end());
    return lines;
}

void DialogPressScene::CheckTheReach(const PressCase& pressCase, const std::vector<std::string>& lines,
                                     std::int32_t openedWith, std::int32_t waitedWith)
{
    const Reach& reach = pressCase.reach;
    std::vector<std::string> packets;
    for (const std::string& line : lines)
    {
        for (std::string& packet : PacketsOfTheLine(line))
        {
            // C1 05 18 (the hero turning to the mouse in the world) comes with any mouse move and is not an answer.
            if (!packet.starts_with("c10518"))
                packets.push_back(std::move(packet));
        }
    }
    const bool sounded = ButtonSoundIn(lines);
    SCOPED_TRACE(pressCase.name);
    if (reach.nothing)
    {
        EXPECT_EQ(m_world->Dialogs().current, openedWith);
        EXPECT_EQ(m_world->Dialogs().pending, waitedWith);
        EXPECT_TRUE(packets.empty());
        EXPECT_FALSE(sounded);
    }
    if (reach.open)
    {
        EXPECT_EQ(m_world->Dialogs().current, *reach.open);
    }
    if (reach.waiting)
    {
        EXPECT_EQ(m_world->Dialogs().pending, *reach.waiting);
    }
    if (reach.noPacket)
    {
        EXPECT_TRUE(packets.empty());
    }
    for (const std::string& expected : reach.sent)
    {
        const bool found = std::ranges::any_of(packets, [&expected](const std::string& packet)
                                               { return packet.find(expected) != std::string::npos; });
        EXPECT_TRUE(found) << "no packet with " << expected;
    }
    if (reach.sound)
    {
        EXPECT_EQ(*reach.sound ? ButtonSoundOrAmbientIn(lines) : sounded, *reach.sound);
    }
    if (!reach.line.empty())
    {
        EXPECT_NE(lines.back().find(reach.line), std::string::npos) << lines.back();
    }
}

std::vector<std::string> DialogPressScene::PlayTheCase(const PressCase& pressCase)
{
    m_caseLines.clear();
    ResetTheWorld();
    pressCase.open(*this);
    const std::int32_t openedWith = m_world->Dialogs().current;
    const std::int32_t waitedWith = m_world->Dialogs().pending;
    m_world->LastSoundId().reset();
    const std::size_t openedLines = m_caseLines.size();
    PressOf press = pressCase.press;
    if (pressCase.aim)
    {
        const Box box = pressCase.aim(*this);
        if (pressCase.side == "middle")
            press.pixel = MiddlePixelOf(box, Screen());
        else
        {
            const std::vector<EdgePress> edges = EdgePressesOf(box, Screen());
            const auto found = std::ranges::find(edges, pressCase.side, &EdgePress::note);
            EXPECT_NE(found, edges.end()) << pressCase.side;
            if (found != edges.end())
                press.pixel = found->pixel;
        }
    }
    static_cast<void>(PlayThePress(press, pressCase.name));
    Frame("idle");
    const std::vector<std::string> pressLines(m_caseLines.begin() + static_cast<std::ptrdiff_t>(openedLines),
                                              m_caseLines.end());
    CheckTheReach(pressCase, pressLines, openedWith, waitedWith);
    std::vector<std::string> lines{std::format("case {}", pressCase.name)};
    lines.insert(lines.end(), m_caseLines.begin(), m_caseLines.end());
    if (m_roomsWatched)
    {
        const std::string bytes = TakeTheChatRoomBytes();
        lines.push_back(std::format("rooms {}", bytes.empty() ? "-" : bytes));
    }
    return lines;
}

namespace
{
std::string DrawOfTheLine(std::string_view line)
{
    const std::size_t at = line.rfind(" draw=");
    return at == std::string_view::npos ? std::string() : std::string(line.substr(at + 6, 8));
}

// The frame of the case after the opening's: the one where the mouse moved to the press.
std::string MovedDrawOf(const std::vector<std::string>& caseLines)
{
    const auto moved = std::ranges::find_if(caseLines, [](const std::string& line)
                                            { return line.find(" move step ") != std::string::npos; });
    return moved == caseLines.end() ? std::string() : DrawOfTheLine(*moved);
}
} // namespace

namespace
{
// The Esc menu's exits save the options (Data/Macro.txt of the data root the scene reads): the file as it was, put back
// when the group has played so that the recording leaves the repository's assets as they were.
class MacroFileGuard
{
public:
    MacroFileGuard() : m_path(RepoDataDir() / "Macro.txt")
    {
        std::ifstream in(m_path, std::ios::binary);
        m_bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        m_existed = in.is_open();
    }
    MacroFileGuard(const MacroFileGuard&) = delete;
    MacroFileGuard& operator=(const MacroFileGuard&) = delete;
    ~MacroFileGuard()
    {
        std::error_code ignored;
        if (!m_existed)
        {
            std::filesystem::remove(m_path, ignored);
            return;
        }
        std::ofstream out(m_path, std::ios::binary | std::ios::trunc);
        out.write(m_bytes.data(), static_cast<std::streamsize>(m_bytes.size()));
    }

private:
    std::filesystem::path m_path;
    std::string m_bytes;
    bool m_existed = false;
};
} // namespace

namespace
{
// The first mouse move of a scene is read a frame late (a button does not light on it): every scene starts with the
// mouse moved once to the corner it waits at.
void MoveTheMouseOnce(DialogPressScene& scene)
{
    static_cast<void>(scene.PlayThePress(PressOf{.gesture = Gesture::Hover, .pixel = MousePixel{4, 4}}, "warm-up"));
}
} // namespace

std::vector<std::string> PlayTheGroup(PressGroup group)
{
    const MacroFileGuard macroFile;
    std::vector<std::string> all;
    for (const Core::PixelSize screen : {Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}})
    {
        auto scene = std::make_unique<DialogPressScene>(screen);
        scene->Begin();
        if (::testing::Test::HasFatalFailure())
            return all;
        MoveTheMouseOnce(*scene);
        all.push_back(std::format("screen {}x{}", screen.width, screen.height));
        std::map<std::string, std::string> plainDraw;
        std::vector<std::pair<const PressCase*, std::string>> lit;
        const std::vector<PressCase> cases = PressCasesOf(group, screen);
        for (const PressCase& pressCase : cases)
        {
            std::vector<std::string> lines = scene->PlayTheCase(pressCase);
            const std::string moved = MovedDrawOf(scene->CaseLines());
            if (!pressCase.pair.empty())
            {
                if (pressCase.reach.lights)
                    lit.emplace_back(&pressCase, moved);
                else
                    plainDraw[pressCase.pair] = moved;
            }
            all.insert(all.end(), lines.begin(), lines.end());
            if (pressCase.spoilsTheScene)
            {
                scene->End();
                scene = std::make_unique<DialogPressScene>(screen);
                scene->Begin();
                if (::testing::Test::HasFatalFailure())
                    return all;
                MoveTheMouseOnce(*scene);
            }
        }
        for (const auto& [lightCase, moved] : lit)
        {
            const auto plain = plainDraw.find(lightCase->pair);
            if (plain == plainDraw.end())
            {
                ADD_FAILURE() << lightCase->name << " has no outside press to compare with";
                continue;
            }
            EXPECT_NE(plain->second, moved) << lightCase->name << " draws what its outside press draws";
        }
        scene->End();
    }
    return all;
}
} // namespace Client::Tests
