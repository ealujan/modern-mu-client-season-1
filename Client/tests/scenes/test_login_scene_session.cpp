#include "Scenes/LoginScene.h"

#include "FrontEnd/Credentials.h"
#include "Kernel/TickCount.h"
#include "FrontEnd/ServerAddress.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crypto/Xor3.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Tables/PlayerModels.h"
#include "Tables/Credits.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Network/Connection.h"
#include "Network/IdentityObfuscation.h"
#include "Network/PacketSerials.h"
#include "Network/SocketError.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/Login.h"
#include "Protocol/Session/ServerList.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Models/Cloth.h"
#include "Render/TextureSlot.h"
#include "Render/SpriteVertex.h"
#include "Tables/GameData.h"
#include "Tables/ModelSlot.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Assets/SceneTextures.h"
#include "Assets/TextureSets.h"
#include "Session/RuntimeStates.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "Ui/MenuBar.h"
#include "Ui/MessageArea.h"
#include "Ui/NoticeWindow.h"
#include "FrontEnd/ServerListWindow.h"
#include "Ui/Widget.h"
#include "support/Bytes.h"

#include "support/AppPrinters.h"
#include "support/FakeClock.h"
#include "support/FrontEndScenes.h"
#include "support/FakeSocket.h"
#include "support/FakeTextureStore.h"
#include "support/GateFiles.h"
#include "support/ItemFiles.h"
#include "support/ItemSetFiles.h"
#include "support/JpegVectors.h"
#include "support/LetterMeasure.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/GuiFlushQuads.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"
#include "support/SkinDocuments.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "support/SkillFiles.h"
#include "support/ScenePrinters.h"
#include "support/SessionPackets.h"
#include "support/TemporaryFolder.h"
#include "support/TerrainFiles.h"
#include "support/TestGameServer.h"
#include "support/UiInput.h"
#include "FrontEnd/LoginModels.h"
#include "support/FixedRandom.h"
#include "support/LoginLogoFiles.h"
#include "support/PlayerActors.h"
#include "Chat/ChatRuntime.h"
#include "Render/GuiDrawList.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Client::Scenes::LoginScene with the session and its windows (CL5.5): the list when the session waits for the
// choice, the account when it waits for the account and password, and the notices of 06 § Los avisos. On a real
// session and a FakeSocket that plays both servers, with a synthetic Data\, the fake texture table and the
// RecordingFrameTarget. A "step" is what GameLoop does: the session, the scene's Step and ConsumeEdges.
//
// The texts are made up, and the account and password are the synthetic ones: the login is compared for equality,
// without printing it.
namespace
{
using Client::Assets::CreditIllustrationSets;
using Client::Assets::LoginTextureSet;
using Client::Assets::TextureBufferSize;
using Client::Assets::WindowTextureSet;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::PixelSize;
using Client::FrontEnd::Credentials;
using Client::FrontEnd::LayoutLogin;
using Client::FrontEnd::LayoutServerList;
using Client::FrontEnd::LoginLayout;
using Client::FrontEnd::ServerAddress;
using Client::FrontEnd::ServerListLayout;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Kernel::SceneId;
using Client::Kernel::TickCountMs;
using Client::Network::Connection;
using Client::Network::IdentityObfuscation;
using Client::Network::PacketSerials;
using Client::Network::SocketError;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::LoginRequest;
using Client::Protocol::Session::ServerEntry;
using Client::Protocol::Session::WriteLoginRequest;
using Client::Render::BlendMode;
using Client::Render::TextureSlot;
using Client::Scenes::LoginScene;
using Client::Scenes::SceneContext;
using Client::Session::ServerSession;
using Client::Session::SessionSettings;
using Client::Tables::GameData;
using Client::Tables::LoadGameData;
using Client::Tests::AddressReply;
using Client::Tests::FakeClock;
using Client::Tests::FakeSocket;
using Client::Tests::FakeTextureStore;
using Client::Tests::FixedSeed;
using Client::Tests::FrameEvent;
using Client::Tests::GameClientKeys;
using Client::Tests::GameHello;
using Client::Tests::GameServerReceived;
using Client::Tests::Hello;
using Client::Tests::LoginResult;
using Client::Tests::LogoutResult;
using Client::Tests::RecordingFrameTarget;
using Client::Tests::RecordingSink;
using Client::Tests::ServerList;
using Client::Tests::ServerListWithLoads;
using Client::Tests::TemporaryFolder;
using Client::Tests::WriteTextTable;
using Client::Tests::WriteTextureSet;
using Client::Ui::LayoutNotice;
using Client::Ui::Rect;

using Kind = FrameEvent::Kind;

constexpr std::string_view Account = "user0001";
constexpr std::string_view Password = "pass0002";
constexpr std::string_view GameHost = "10.0.0.2";
constexpr std::uint16_t GamePort = 55901;

constexpr TextureSlot GroupButtonSlot{0x0c};
constexpr TextureSlot FrameSlot{0x0f};
constexpr TextureSlot MenuSlot{0x10};
constexpr TextureSlot CreditSlot{0x11};
constexpr TextureSlot OrnamentSlot{0x12};
constexpr TextureSlot LoginBackgroundSlot{0x13};
constexpr TextureSlot NoticeBoxSlot{0x727};
// The Esc window's buttons (op1_b_all).
constexpr TextureSlot EscapeButtonSlot{0x72f};
// The credits close button (message_close_b_all) and the first half of its illustration.
constexpr TextureSlot CreditsCloseSlot{0x726};
constexpr TextureSlot IllustrationSlot{0x6f8};

constexpr std::string_view ConnectFailedText = "no conecto";
constexpr std::string_view EmptyAccountText = "falta la cuenta";
constexpr std::string_view EmptyPasswordText = "falta la clave";
constexpr std::string_view VersionFirstText = "otra version";
constexpr std::string_view VersionSecondText = "segunda linea";
constexpr std::string_view WrongPasswordText = "clave mala";
constexpr std::string_view FullServerText = "lleno";
constexpr std::string_view GroupTwentyText = "Veinte";

std::map<std::size_t, std::string> SessionTexts()
{
    return {{402, std::string(ConnectFailedText)},
            {403, std::string(EmptyAccountText)},
            {404, std::string(EmptyPasswordText)},
            {405, std::string(VersionFirstText)},
            {406, std::string(VersionSecondText)},
            {407, std::string(WrongPasswordText)},
            {416, std::string(FullServerText)},
            {450, "Cuenta"},
            {451, "Clave"},
            {460, "sin pvp %s-%d"},
            {461, "servidor %s-%d"},
            {470, "conectando"},
            {471, "espere"},
            {472, "mirando la cuenta"},
            {473, "espere otra vez"},
            {481, "conectado a %s:%d"},
            {560, "a tope"},
            {561, "ocupado"},
            {562, "libre"},
            {1829, std::string(GroupTwentyText)}};
}

std::vector<std::byte> ServerListOf(std::initializer_list<ServerEntry> entries)
{
    const std::vector<ServerEntry> list(entries);
    return ServerListWithLoads(list);
}

// A credit.bmd record: a struct and not a std::pair, which MSVC warns about (C4242) when built with an int.
struct CreditRecord
{
    std::uint8_t kind = 0;
    std::string_view text;
};

// A made-up credit.bmd with `records` (class and text) at the start, encrypted with XOR3 (0x63ff30).
std::vector<std::byte> CreditFile(std::initializer_list<CreditRecord> records)
{
    std::vector<std::byte> file(Client::Tables::CreditFileSize);
    std::size_t first = 0;
    for (const auto& [kind, text] : records)
    {
        file[first] = std::byte{kind};
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            file[first + 1 + i] = static_cast<std::byte>(text[i]);
        }
        first += Client::Tables::CreditRecordSize;
    }
    Client::Crypto::Xor3(file);
    return file;
}

int MiddleX(const Rect& rect)
{
    return rect.x + rect.width / 2;
}

// The leftmost and rightmost x of the quads with `slot`.
std::pair<float, float> XSpanOf(const std::vector<FrameEvent>& events, std::optional<TextureSlot> slot)
{
    std::pair<float, float> span{1e9f, -1e9f};
    for (const FrameEvent& event : events)
    {
        if (event.kind != FrameEvent::Kind::Quad || event.texture != slot)
            continue;
        for (const auto& vertex : event.vertices)
        {
            span.first = std::min(span.first, vertex.x);
            span.second = std::max(span.second, vertex.x);
        }
    }
    return span;
}

// `rect` of a canvas, on the screen.
Rect OnTheScreen(Rect rect, const Client::Render::CanvasTransform& canvas)
{
    const auto drawn = [&canvas](int pixels)
    { return static_cast<int>(static_cast<float>(pixels) * canvas.magnification); };
    return Rect{.x = canvas.offsetX + drawn(rect.x),
                .y = canvas.offsetY + drawn(rect.y),
                .width = drawn(rect.width),
                .height = drawn(rect.height)};
}

int MiddleY(const Rect& rect)
{
    return rect.y + rect.height / 2;
}

using Client::Tests::LetterMeasure;

struct Harness : Client::Tests::FrontEndServers
{
    // With `withTheCloth`, the cloth's globals in the context (the wind, the step counter and the rand()). With
    // `world`, the world chat and a six-pixels-per-byte measurer. With `credits`, that credit.bmd; without it, the
    // credits table stays empty. With `savedAccount`, the one the build writes in the account's EDIT.
    explicit Harness(bool withTheCloth = false, Client::Kernel::WorldState* world = nullptr,
                     std::span<const std::byte> credits = {}, std::string_view savedAccount = {})
    {
        WriteTextureSet(folder.Path(), LoginTextureSet);
        WriteTextureSet(folder.Path(), WindowTextureSet);
        WriteTextureSet(folder.Path(), CreditIllustrationSets.front());
        if (!credits.empty())
        {
            Client::Tests::WriteSceneFile(folder.Path(), "Local/credit.bmd", credits);
        }
        WriteTextTable(folder.Path(), SessionTexts());
        Client::Tests::WriteSceneFile(folder.Path(), "Gate.bmd", Client::Tests::GateTableBytes({}));
        Client::Tests::WriteSceneFile(folder.Path(), "Local/Item.bmd", Client::Tests::EmptyItemTableBytes());
        Client::Tests::WriteEmptyItemSetFiles(folder.Path());
        Client::Tests::WriteEmptySkillFile(folder.Path());
        auto loaded = LoadGameData(folder.Path());
        EXPECT_TRUE(loaded.HasValue()) << loaded.Error();
        if (loaded.HasValue())
        {
            data = std::move(loaded).Value();
        }
        scene.emplace(SceneContext{.dataRoot = folder.Path(),
                                   .textures = store,
                                   .log = log,
                                   .cloth = withTheCloth ? &cloth : nullptr,
                                   .world = world,
                                   .textMeasure = &letters,
                                   .savedAccount = std::string(savedAccount),
                                   .gui = documents.host.get()},
                      data, models, &session, "0.0.0", FixedSeed);
    }

    // A GameLoop frame with one step: the session, the scene's step and the edges.
    void Step()
    {
        static_cast<void>(session.Poll());
        scene->Step(input);
        input.ConsumeEdges();
    }

    std::vector<FrameEvent> Frame(Client::Core::Duration frameClock = std::chrono::milliseconds{40})
    {
        if (documents.host != nullptr && hostScreen != target.Screen())
        {
            hostScreen = target.Screen();
            documents.host->Resize(hostScreen);
        }
        Client::Render::Frame::SceneCanvas& canvas = target.BeginFrame(frameClock);
        scene->Render(canvas);
        target.Present();
        return Client::Tests::GuiFlushesAsQuads(target.frames.back().events, documents.store, art);
    }

    // Enter, the CS hello and the list: the list window is open.
    void ReachTheList(const std::vector<std::byte>& list)
    {
        const auto entered = scene->Enter();
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        socket.reads = {Hello()};
        Step();
        ASSERT_EQ(session.State(), SessionState::WaitingServerList);
        socket.reads = {list};
        Step();
        ASSERT_EQ(session.State(), SessionState::ChoosingServer);
    }

    // The layout of the list of `count` servers, with the description box of the server_ex02 buffer (slot 0x19) that
    // the scene uploaded.
    [[nodiscard]] ServerListLayout ListLayout(std::size_t count) const
    {
        const auto line = store.Find(TextureSlot{0x19});
        EXPECT_TRUE(line.has_value());
        const TextureBufferSize buffer =
            line ? TextureBufferSize{line->texture.textureWidth, line->texture.textureHeight} : TextureBufferSize{};
        return LayoutServerList(PixelSize{640, 480}, Client::FrontEnd::DescriptionHeight(buffer), count);
    }

    void ClickOn(const Rect& rect)
    {
        Client::Tests::ClickAt(input, MiddleX(rect), MiddleY(rect));
        Step();
    }

    void Tap(Key key)
    {
        Client::Tests::TapKey(input, key);
        Step();
    }

    void Type(std::string_view text)
    {
        Client::Tests::TypeText(input, std::string(text));
        Step();
    }

    // The lab's list (400, of group 20), its group and its server: the session waits for the address.
    void ChooseTheLabServer()
    {
        ASSERT_NO_FATAL_FAILURE(ReachTheList(ServerList({400})));
        const ServerListLayout layout = ListLayout(1);
        ClickOn(layout.groupButtons[0]);
        ClickOn(layout.serverButtons[0]);
        ASSERT_EQ(session.State(), SessionState::WaitingServerAddress);
    }

    // And the address, the GS's Opened and its hello: the login window is open.
    void ReachTheLogin()
    {
        ASSERT_NO_FATAL_FAILURE(ChooseTheLabServer());
        socket.reads = {AddressReply(GameHost, GamePort)};
        Step();
        gameServerStart = socket.sent.size();
        Step();
        ASSERT_EQ(session.State(), SessionState::WaitingGameHello);
        socket.reads = {GameHello(1, ClientVersion)};
        Step();
        ASSERT_EQ(session.State(), SessionState::WaitingCredentials);
    }

    // The account, Tab, the password and Enter, one step each.
    void TypeTheCredentials()
    {
        Type(Account);
        Tap(Key::Tab);
        Type(Password);
        Tap(Key::Enter);
    }

    [[nodiscard]] static std::size_t QuadsOf(const std::vector<FrameEvent>& events, TextureSlot slot)
    {
        return static_cast<std::size_t>(std::ranges::count_if(
            events, [slot](const FrameEvent& event) { return event.kind == Kind::Quad && event.texture == slot; }));
    }

    [[nodiscard]] static std::vector<TextureSlot> QuadsAmong(const std::vector<FrameEvent>& events,
                                                             const std::vector<TextureSlot>& slots)
    {
        std::vector<TextureSlot> found;
        for (const FrameEvent& event : events)
        {
            if (event.kind == Kind::Quad && event.texture && std::ranges::find(slots, *event.texture) != slots.end())
            {
                found.push_back(*event.texture);
            }
        }
        return found;
    }

    [[nodiscard]] static std::optional<float> TopV(const std::vector<FrameEvent>& events, TextureSlot slot)
    {
        const auto quad = std::ranges::find_if(events, [slot](const FrameEvent& event)
                                               { return event.kind == Kind::Quad && event.texture == slot; });
        if (quad == events.end())
        {
            return std::nullopt;
        }
        return quad->vertices[0].v;
    }

    [[nodiscard]] float BufferHeight(TextureSlot slot) const
    {
        const auto found = store.Find(slot);
        EXPECT_TRUE(found.has_value());
        return found ? static_cast<float>(found->texture.textureHeight) : 1.0f;
    }

    // The height of the art as the game loads it: what the documents' quads divide by, not the synthetic buffers the
    // scene uploaded.
    [[nodiscard]] float ArtHeight(TextureSlot slot) const
    {
        const auto found = std::ranges::find(art.Loaded(), slot.value, &Client::Data::Textures::LoadedTexture::slot);
        EXPECT_NE(found, art.Loaded().end());
        return found != art.Loaded().end() ? static_cast<float>(found->texture.textureHeight) : 1.0f;
    }

    void HoverOn(const Rect& rect)
    {
        Client::Tests::MoveMouse(input, MiddleX(rect), MiddleY(rect));
        Step();
    }

    [[nodiscard]] static bool Drew(const std::vector<FrameEvent>& events, std::string_view text)
    {
        return std::ranges::any_of(events, [text](const FrameEvent& event)
                                   { return event.kind == Kind::Text && event.text.text == text; });
    }

    [[nodiscard]] GameServerReceived GameServerReads() const
    {
        PacketSerials serials;
        return Client::Tests::AsTheGameServerReceives(std::span(socket.sent).subspan(gameServerStart), serials);
    }

    [[nodiscard]] bool Logged(LogLevel level, std::string_view part) const
    {
        for (std::size_t index = 0; index < sink.lines.size(); ++index)
        {
            if (sink.levels[index] == level && sink.lines[index].find(part) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool LoggedTheCredentials() const
    {
        return std::ranges::any_of(
            sink.lines, [](const std::string& line)
            { return line.find(Account) != std::string::npos || line.find(Password) != std::string::npos; });
    }

    TemporaryFolder folder{"login-scene-session"};
    LetterMeasure letters;
    FakeTextureStore store;
    GameData data;
    Client::FrontEnd::SingleModelLibrary models;
    RecordingFrameTarget target;
    InputState input;
    Client::Models::ClothWorld cloth;
    // The login's documents (front end Task 4), whose flushes the frames read as the quads of the ported windows. They
    // go after the scene's inputs and before the scene, which closes them.
    Client::Tests::SkinDocuments documents{{640, 480}, Client::Tests::CodedLettersFor};
    Client::Tests::BarArt art = Client::Tests::LoginDocumentsArt();
    Client::Core::PixelSize hostScreen{640, 480};
    std::optional<LoginScene> scene;
    std::size_t gameServerStart = 0;
};

// Until the list arrives there is no window; with the list, the scene opens its own (0x4c1860 opens it with the
// F4 06), with one button per group and the group's name, after the login's texts and with normal blending.
TEST(LoginSceneSessionTest, TheListShowsWhenItArrives)
{
    Harness tested;
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.socket.reads = {Hello()};
    tested.Step();
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), GroupButtonSlot), 0u);

    tested.socket.reads = {ServerList({400})};
    tested.Step();
    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(Harness::QuadsOf(events, GroupButtonSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, GroupTwentyText));
    const auto firstWindowQuad = std::ranges::find_if(
        events, [](const FrameEvent& event) { return event.kind == Kind::Quad && event.texture == FrameSlot; });
    ASSERT_NE(firstWindowQuad, events.end());
    // The two backgrounds, the end of 2D, the models (with the terrain) and the two sands, as before; then, where the
    // ported drawer's two texts (the version is not in this table) and the flush before the windows were three events,
    // a flush each for the texts' document and the list's, which the documents draw (front end Task 4): 9 events
    // became 8. Then the UI: with no group chosen, the left frame piece and the button.
    EXPECT_EQ(firstWindowQuad - events.begin(), 8);
    EXPECT_EQ(firstWindowQuad->blend, BlendMode::Alpha);
    const auto button = std::ranges::find_if(std::next(firstWindowQuad), events.end(),
                                             [](const FrameEvent& event) { return event.kind == Kind::Quad; });
    ASSERT_NE(button, events.end());
    EXPECT_EQ(button->texture, GroupButtonSlot);
}

// 0x4c1860 opens the bottom bar after the list, so it goes above it. Nothing closes it in the login: it stays with the
// account, under its window, when it is cancelled and when the list comes back, which opens it again without
// repeating it.
TEST(LoginSceneSessionTest, TheBarOpensWithTheListAndStays)
{
    const std::vector<TextureSlot> order{GroupButtonSlot, OrnamentSlot, MenuSlot, CreditSlot, LoginBackgroundSlot};
    {
        // One host lives at a time (RmlUi has one state per process): this harness ends before the next begins.
        Harness tested;
        ASSERT_TRUE(tested.scene->Enter().HasValue());
        tested.socket.reads = {Hello()};
        tested.Step();
        EXPECT_EQ(Harness::QuadsOf(tested.Frame(), OrnamentSlot), 0u);
        tested.socket.reads = {ServerList({400})};
        tested.Step();
        EXPECT_EQ(Harness::QuadsAmong(tested.Frame(), order),
                  (std::vector<TextureSlot>{GroupButtonSlot, OrnamentSlot, MenuSlot, CreditSlot}));
    }

    Harness login;
    ASSERT_NO_FATAL_FAILURE(login.ReachTheLogin());
    EXPECT_EQ(Harness::QuadsAmong(login.Frame(), order),
              (std::vector<TextureSlot>{OrnamentSlot, MenuSlot, CreditSlot, LoginBackgroundSlot}));
    login.Tap(Key::Escape);
    EXPECT_EQ(Harness::QuadsAmong(login.Frame(), order),
              (std::vector<TextureSlot>{OrnamentSlot, MenuSlot, CreditSlot}));
    login.socket.reads = {Hello()};
    login.Step();
    login.socket.reads = {ServerList({400})};
    login.Step();
    ASSERT_EQ(login.session.State(), SessionState::ChoosingServer);
    EXPECT_EQ(Harness::QuadsAmong(login.Frame(), order),
              (std::vector<TextureSlot>{GroupButtonSlot, OrnamentSlot, MenuSlot, CreditSlot}));
}

// The bar and the list, through the manager (Q-C84): the bar opened last, so it is on top with the focus, and with the
// mouse over it the credits show frame 1. Without credit.bmd, its click sends the F4 06 twice: on opening them
// (0x641203) and on closing them right away with the empty table (0x63ffe0 → 0x63f9a0). The menu's opens the Esc one
// (0x6411d8), full screen, and Esc closes it: it takes the press and the step does not open it again (Q-C45).
// Pressing on the list brings it to the top and handles its click. With a notice open, the notice has the mouse, as
// in the original, where it is full screen.
TEST(LoginSceneSessionTest, TheBarStepsWithTheList)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerListOf({{400, 100}})));
    const Client::Ui::MenuBarLayout bar = Client::Ui::LayoutMenuBar(PixelSize{640, 480});
    const float height = tested.ArtHeight(CreditSlot);

    tested.HoverOn(bar.credit);
    EXPECT_EQ(Harness::TopV(tested.Frame(), CreditSlot), (30.0f + 0.5f) / height);

    const std::size_t sent = tested.socket.sent.size();
    tested.ClickOn(bar.credit);
    const std::vector<std::byte> notices = Client::Tests::Bytes({0xC1, 0x04, 0xF4, 0x06, 0xC1, 0x04, 0xF4, 0x06});
    ASSERT_EQ(tested.socket.sent.size(), sent + notices.size());
    EXPECT_TRUE(Client::Tests::SameBytes(std::span(tested.socket.sent).last(notices.size()), notices));
    std::vector<FrameEvent> frame = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(frame, CreditsCloseSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(frame, EscapeButtonSlot), 0u);
    tested.ClickOn(bar.menu);
    // In the login, the other-server one is not drawn: three buttons.
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), EscapeButtonSlot), 3u);
    tested.Tap(Key::Escape);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), EscapeButtonSlot), 0u);
    EXPECT_EQ(tested.socket.sent.size(), sent + notices.size());
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);

    // 400 with load 100: notice 0x63.
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    ASSERT_EQ(Harness::QuadsOf(tested.Frame(), NoticeBoxSlot), 1u);
    tested.HoverOn(bar.credit);
    EXPECT_EQ(Harness::TopV(tested.Frame(), CreditSlot), 0.5f / height);
}

// On 1,920 × 1,080 (ADR 0031): the backgrounds and the pass span the screen's width over the 4:3 rows, and the windows
// lie on the scene canvas and read the mouse there: the bar's Menu and Credit reach the screen's edges, as in the
// original, the windows that center themselves stay in the middle (240 to 1,680) and the Esc one darkens the whole
// screen.
TEST(LoginSceneSessionTest, AWideScreenTakesTheBarToTheEdges)
{
    constexpr PixelSize Wide{1920, 1080};
    Harness tested;
    tested.target.SetScreen(Wide);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerListOf({{400, 100}})));
    const std::vector<FrameEvent> events = tested.Frame();
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    // The windows grow with the letters: laid out on the scene's 1,365 × 768 and drawn 1.40625 times larger.
    const Client::Render::CanvasTransform scene = layout.Grown(Client::Render::Canvas::Scene);
    EXPECT_EQ(scene.area, (PixelSize{1365, 768}));

    EXPECT_EQ(XSpanOf(events, TextureSlot{0x15}).first, 0.0f);
    EXPECT_EQ(XSpanOf(events, TextureSlot{0x16}).second, 1920.0f);
    const auto pass = std::ranges::find_if(events, [](const FrameEvent& event)
                                           { return event.kind == Kind::Models && event.pass.has_value(); });
    ASSERT_NE(pass, events.end());
    EXPECT_EQ(pass->pass->viewport, layout.SceneViewport({0, 25, 640, 430}));
    const auto [groupLeft, groupRight] = XSpanOf(events, GroupButtonSlot);
    EXPECT_GE(groupLeft, 240.0f);
    EXPECT_LE(groupRight, 1680.0f);
    EXPECT_LT(XSpanOf(events, MenuSlot).first, 240.0f);
    EXPECT_GT(XSpanOf(events, CreditSlot).second, 1680.0f);

    const Client::Ui::MenuBarLayout bar = Client::Ui::LayoutMenuBar(scene.area);
    const std::size_t sent = tested.socket.sent.size();
    tested.ClickOn(OnTheScreen(bar.credit, scene));
    EXPECT_EQ(tested.socket.sent.size(), sent + 8u);
    tested.ClickOn(OnTheScreen(bar.menu, scene));
    const std::vector<FrameEvent> escape = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(escape, EscapeButtonSlot), 3u);
    EXPECT_GE(XSpanOf(escape, EscapeButtonSlot).first, 240.0f);
    EXPECT_LE(XSpanOf(escape, EscapeButtonSlot).second, 1680.0f);
    EXPECT_EQ(XSpanOf(escape, std::nullopt), (std::pair<float, float>{0.0f, 1920.0f}));
}

// The credits keep the center canvas on 1,920 × 1,080, since their illustration scales by each side of their screen:
// it and the close button lie between 240 and 1,680, and the button reads the mouse there.
TEST(LoginSceneSessionTest, OnAWideScreenTheCreditsStayInTheMiddle)
{
    constexpr PixelSize Wide{1920, 1080};
    const std::vector<std::byte> credits =
        CreditFile({{.kind = 1, .text = "Parte"}, {.kind = 3, .text = "Alguien"}, {.kind = 0, .text = ""}});
    Harness tested(false, nullptr, credits);
    tested.target.SetScreen(Wide);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerList({400})));
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    const Client::Render::CanvasTransform scene = layout.Grown(Client::Render::Canvas::Scene);
    const Client::Render::CanvasTransform center = layout.Grown(Client::Render::Canvas::Center);
    const std::size_t sent = tested.socket.sent.size();

    // The windows lie on the screen of the last frame.
    static_cast<void>(tested.Frame());
    tested.ClickOn(OnTheScreen(Client::Ui::LayoutMenuBar(scene.area).credit, scene));
    ASSERT_EQ(tested.socket.sent.size(), sent + 4u);
    const std::vector<FrameEvent> frame = tested.Frame();
    for (const TextureSlot slot : {IllustrationSlot, CreditsCloseSlot})
    {
        SCOPED_TRACE(slot.value);
        const auto [left, right] = XSpanOf(frame, slot);
        EXPECT_GE(left, 240.0f);
        EXPECT_LE(right, 1680.0f);
    }

    tested.ClickOn(OnTheScreen(Client::FrontEnd::LayoutCredits(center.area).close, center));
    EXPECT_EQ(tested.socket.sent.size(), sent + 8u);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), CreditsCloseSlot), 0u);
}

// And with the account (Q-C84): the account is on top, but the mouse belongs to the first from the top that has it
// inside, and the credits show frame 1. The menu opens the Esc one above the account, without sending anything,
// closing it or taking its keyboard. With the account open, Esc closes the Esc one and the step does not open it
// again (0x634d59).
TEST(LoginSceneSessionTest, TheBarStepsWithTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    const Client::Ui::MenuBarLayout bar = Client::Ui::LayoutMenuBar(PixelSize{640, 480});
    const float height = tested.ArtHeight(CreditSlot);

    tested.HoverOn(bar.credit);
    EXPECT_EQ(Harness::TopV(tested.Frame(), CreditSlot), (30.0f + 0.5f) / height);

    const std::size_t sent = tested.socket.sent.size();
    tested.ClickOn(bar.menu);
    EXPECT_EQ(tested.socket.sent.size(), sent);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.scene->WantsTextInput());
    const std::vector<FrameEvent> frame = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(frame, LoginBackgroundSlot), 1u);
    EXPECT_EQ(Harness::QuadsOf(frame, EscapeButtonSlot), 3u);
    tested.Tap(Key::Escape);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), EscapeButtonSlot), 0u);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
}

// The credits (0x641203): the F4 06, the illustration, the title and the button, full screen and on top. Esc closes
// them (0x63f630 → 0x63f9a0) with another F4 06 and takes the press: the Esc one does not open (0x634d2c).
TEST(LoginSceneSessionTest, TheCreditsCoverTheLogin)
{
    const std::vector<std::byte> credits =
        CreditFile({{.kind = 1, .text = "Parte"}, {.kind = 3, .text = "Alguien"}, {.kind = 0, .text = ""}});
    Harness tested(false, nullptr, credits);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerList({400})));
    const Client::Ui::MenuBarLayout bar = Client::Ui::LayoutMenuBar(PixelSize{640, 480});
    const std::vector<std::byte> notice = Client::Tests::Bytes({0xC1, 0x04, 0xF4, 0x06});
    const std::size_t sent = tested.socket.sent.size();

    tested.ClickOn(bar.credit);
    ASSERT_EQ(tested.socket.sent.size(), sent + notice.size());
    EXPECT_TRUE(Client::Tests::SameBytes(std::span(tested.socket.sent).last(notice.size()), notice));
    std::vector<FrameEvent> frame = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(frame, IllustrationSlot), 1u);
    EXPECT_EQ(Harness::QuadsOf(frame, CreditsCloseSlot), 1u);
    EXPECT_TRUE(Harness::Drew(frame, "Parte"));
    EXPECT_TRUE(Harness::Drew(frame, "Alguien"));
    EXPECT_FALSE(tested.scene->Failure().has_value());

    tested.Tap(Key::Escape);
    ASSERT_EQ(tested.socket.sent.size(), sent + 2 * notice.size());
    frame = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(frame, CreditsCloseSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(frame, EscapeButtonSlot), 0u);
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
}

// The group and then the server: the scene passes the code to the session, which sends the F4 03 (400, 90 01), and
// the list closes.
TEST(LoginSceneSessionTest, ClickingAServerChoosesIt)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerList({400})));
    const ServerListLayout layout = tested.ListLayout(1);

    tested.ClickOn(layout.groupButtons[0]);
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    tested.ClickOn(layout.serverButtons[0]);

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_EQ(tested.session.ChosenServer(), std::optional<std::uint16_t>{std::uint16_t{400}});
    const std::vector<std::byte> choice = Client::Tests::Bytes({0xC1, 0x06, 0xF4, 0x03, 0x90, 0x01});
    ASSERT_GE(tested.socket.sent.size(), choice.size());
    EXPECT_TRUE(Client::Tests::SameBytes(std::span(tested.socket.sent).last(choice.size()), choice));
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), GroupButtonSlot), 0u);
}

// The login's world 56 with a flat terrain, so its character has somewhere to stand (0x511b9f), and the scene entered
// in it, without the character's raven: the test's library does not have it.
void EnterTheLoginWorld(Harness& tested, Client::Kernel::WorldState& world)
{
    const std::filesystem::path& root = tested.folder.Path();
    Client::Tests::WriteSceneFile(root, "World56/TerrainHeight.OZB",
                                  std::vector<std::byte>(Client::Data::Terrain::TerrainHeightsSize));
    Client::Tests::WriteSceneFile(root, "World56/TerrainLight.OZJ",
                                  Client::Tests::OzjOf(Client::Tests::ReadJpegVector("light-256.jpg")));
    Client::Tests::WriteSceneFile(root, "World56/EncTerrain56.att",
                                  Client::Tests::EncryptTerrainAttributes(
                                      Client::Tests::PlainTerrainAttributes(56, Client::Tests::AttributeCells::Bytes)));
    Client::Tests::WriteSceneFile(root, "World56/EncTerrain56.map",
                                  Client::Tests::EncryptK16(Client::Tests::PlainTerrainMapping(56)));
    for (const char* texture : {"Interface/accept_box01.OZJ", "World56/TileGrass01.OZJ", "Object8/drop01.OZJ"})
        Client::Tests::WriteSceneFile(root, texture,
                                      Client::Tests::OzjOf(Client::Tests::ReadJpegVector("baseline-420.jpg")));
    tested.models.Set(Client::Tables::Word(Client::Tables::PlayerSkeletonModel), Client::Data::Models::Model{},
                      Client::Tests::PlayerActionsSkeleton(), {});
    const auto entered = tested.scene->Enter();
    ASSERT_TRUE(entered.HasValue()) << entered.Error();
    for (auto& actor : world.Actors())
        actor.darkSpirit.reset();
}

// At 60 the windows take the step's share of a second (0x63778c): the exit's countdown (0x647d47) still lasts five
// seconds.
TEST(LoginSceneSessionTest, AtSixtyTheExitCountdownLastsFiveSeconds)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Kernel::StepTime time(Client::Kernel::StepRate::Sixty);
    world->LendStepTime(time);
    Harness tested(false, world.get());
    ASSERT_NO_FATAL_FAILURE(EnterTheLoginWorld(tested, *world));
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    const auto line = static_cast<int>(tested.BufferHeight(TextureSlot{0x72d}));
    const Client::FrontEnd::EscapeWindowLayout escape =
        Client::FrontEnd::LayoutEscapeWindow(PixelSize{640, 480}, 6, line);
    tested.ClickOn(Client::Ui::LayoutMenuBar(PixelSize{640, 480}).menu);
    tested.ClickOn(escape.buttons[0]);
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    const auto stepFor = [&](int steps)
    {
        for (int step = 0; step < steps; ++step)
        {
            time.Advance();
            tested.Step();
        }
    };

    stepFor(270);
    EXPECT_FALSE(tested.scene->WantsToQuit()) << "4.5 s";
    stepFor(60);
    EXPECT_TRUE(tested.scene->WantsToQuit()) << "5.5 s";
}

// A server with load 100 to 127: notice 0x63 with its text, no F4 03, and the list stays below; with OK the notice
// closes and the list goes on.
TEST(LoginSceneSessionTest, AFullServerShowsItsNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerListOf({{400, 100}})));
    const ServerListLayout layout = tested.ListLayout(1);
    const std::size_t sent = tested.socket.sent.size();

    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);

    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_EQ(tested.socket.sent.size(), sent);
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, FullServerText));
    EXPECT_EQ(Harness::QuadsOf(events, GroupButtonSlot), 1u);

    tested.Tap(Key::Enter);
    events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, GroupButtonSlot), 1u);
    EXPECT_FALSE(tested.scene->WantsToQuit());
}

// A server without a button (420 is of group 21) is not shown, and the log says so with the count.
TEST(LoginSceneSessionTest, TheServersThatAreNotShownAreLogged)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerList({400, 420})));

    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "1 servidores de la lista no se muestran"));
}

// 0x4c1e20: with the GS hello the account opens, with the chosen server's title (461: group 20 goes in slot 4,
// without the no-PvP mark) and the focus on the account.
TEST(LoginSceneSessionTest, TheLoginWindowShowsWithTheGameServer)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), LoginBackgroundSlot), 0u);

    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    const std::vector<FrameEvent> events = tested.Frame();

    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, "servidor Veinte-1"));
}

// The login's message area: clicking a server leaves 470 and 471 (0x64630f and 0x646320), the F4 03 reply 481 with
// the address and port in its marks (0x4e33d0) and sending the account 472 and 473 (0x6427d9 and 0x6427ea), all as
// system and without a name.
TEST(LoginSceneSessionTest, TheLoginWritesItsStepsInTheMessageArea)
{
    Client::Kernel::WorldState world;
    Harness tested(false, &world);
    const Client::Ui::MessageAreaState& area = world.States().chat.area;
    const auto row = [&area](std::int32_t back) -> const Client::Ui::MessageAreaRow&
    { return area.rows[static_cast<std::size_t>(area.count - back)]; };

    ASSERT_NO_FATAL_FAILURE(EnterTheLoginWorld(tested, world));
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    ASSERT_FALSE(tested.scene->Failure().has_value()) << *tested.scene->Failure();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_EQ(row(2).text, "conectando");
    EXPECT_EQ(row(1).text, "espere");
    EXPECT_EQ(row(1).name, "");
    EXPECT_EQ(row(1).type, Client::Ui::SystemMessage);

    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    EXPECT_EQ(row(1).text, "conectado a 10.0.0.2:55901");
    tested.Step();
    EXPECT_EQ(row(1).text, "conectado a 10.0.0.2:55901") << "una vez por dirección";
    EXPECT_EQ(row(2).text, "espere");

    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    tested.TypeTheCredentials();
    EXPECT_EQ(row(2).text, "mirando la cuenta");
    EXPECT_EQ(row(1).text, "espere otra vez");
}

// What is typed goes to the account, Tab moves to the password and Enter sends: the session sends the login with the
// typed account and password, with neither reaching the log.
TEST(LoginSceneSessionTest, TypingAndEnterSubmitsTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.TypeTheCredentials();

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    const auto expected = WriteLoginRequest(LoginRequest{Account, Password, TickCountMs(tested.clock.Now())});
    ASSERT_TRUE(expected.HasValue());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 1u);
    const std::span<const std::byte> login = received.packets[0].Bytes();
    const std::span<const std::byte> written = expected.Value().packet.Bytes();
    EXPECT_TRUE(Client::Tests::SameBytesWithoutValues(login, written));
    // By equality, so the login is not printed if it fails.
    EXPECT_TRUE(std::ranges::equal(login, written));
    EXPECT_FALSE(tested.LoggedTheCredentials());
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), LoginBackgroundSlot), 0u);
}

// Enter with the account empty: notice 0x64 with its text, and nothing goes out. The Enter that closes it does not
// reach the account, which opens in that step with the focus on the account (0x643560): with the second Enter, the
// notice closes and the account stays open, with no other notice.
TEST(LoginSceneSessionTest, AnEmptyAccountShowsItsNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.Tap(Key::Enter);

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, EmptyAccountText));
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 0u);

    for (int interval = 0; interval < 3; ++interval)
    {
        tested.clock.Advance(std::chrono::seconds{20});
        tested.Step();
    }
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(Harness::Drew(tested.Frame(), EmptyAccountText));
    EXPECT_EQ(tested.GameServerReads().packets.size(), 3u);

    tested.Tap(Key::Enter);

    events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 1u);
    tested.TypeTheCredentials();
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
}

// With the account and without the password: notice 0x65 with text 404, and its OK opens the account with the focus
// on the password (0x643560), so what is typed after goes to the password.
TEST(LoginSceneSessionTest, AnEmptyPasswordShowsItsNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.Type(Account);

    tested.Tap(Key::Enter);

    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, EmptyPasswordText));

    for (int interval = 0; interval < 3; ++interval)
    {
        tested.clock.Advance(std::chrono::seconds{20});
        tested.Step();
    }
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(Harness::Drew(tested.Frame(), EmptyPasswordText));
    EXPECT_EQ(tested.GameServerReads().packets.size(), 3u);

    tested.Tap(Key::Enter);
    tested.Type(Password);
    tested.Tap(Key::Enter);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
}

// A login rejected with 0: notice 0x15 (text 407); its OK opens the account again with the focus on the password
// (0x6435d0) with the account still typed in: the password was taken out of its field when the login went out
// (ADR 0033), so what is typed next fills an empty field.
TEST(LoginSceneSessionTest, ARejectedLoginShowsItsNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.TypeTheCredentials();

    tested.socket.reads = {LoginResult(0)};
    tested.Step();

    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, WrongPasswordText));

    for (int interval = 0; interval < 3; ++interval)
    {
        tested.clock.Advance(std::chrono::seconds{20});
        tested.Step();
    }
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(Harness::Drew(tested.Frame(), WrongPasswordText));
    EXPECT_EQ(tested.GameServerReads().packets.size(), 4u);

    tested.Tap(Key::Enter);
    events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, Account));
    EXPECT_FALSE(Harness::Drew(events, "********"));

    tested.Type(Password);
    tested.Tap(Key::Enter);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 5u);
}

// What the login holds of the password is wiped once the request is written: the window's field is empty (the
// reopened window sends no login without a new password), and so are the credentials the session took.
TEST(LoginSceneSessionTest, TheLoginRequestWipesThePassword)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.TypeTheCredentials();
    tested.socket.reads = {LoginResult(0)};
    tested.Step();
    tested.Tap(Key::Enter);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    const std::size_t packetsBefore = tested.GameServerReads().packets.size();

    tested.Tap(Key::Enter);

    EXPECT_TRUE(Harness::Drew(tested.Frame(), EmptyPasswordText));
    EXPECT_EQ(tested.GameServerReads().packets.size(), packetsBefore);
}

TEST(LoginSceneSessionTest, TheSessionWipesThePasswordItSends)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    Credentials credentials{std::string(Account), std::string(Password)};

    tested.session.SubmitCredentials(std::move(credentials));

    EXPECT_TRUE(credentials.password.empty());
    EXPECT_EQ(credentials.account, Account);
}

// The typed text, only with the account on top: not with the list, nor with a notice covering it, nor after sending.
// Main turns SDL's on and off with this (CL5.5).
TEST(LoginSceneSessionTest, TheSceneWantsTheTextOnlyWithTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerList({400})));
    EXPECT_FALSE(tested.scene->WantsTextInput());
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    EXPECT_FALSE(tested.scene->WantsTextInput());
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.scene->WantsTextInput());

    tested.Tap(Key::Enter);
    EXPECT_FALSE(tested.scene->WantsTextInput());
    tested.Tap(Key::Enter);
    EXPECT_TRUE(tested.scene->WantsTextInput());

    tested.TypeTheCredentials();
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_FALSE(tested.scene->WantsTextInput());
}

// Leave closes the windows, as it releases its textures: the account, with the typed password, neither stays open
// nor asks for the text.
TEST(LoginSceneSessionTest, LeavingClosesTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.Tap(Key::Tab);
    tested.Type(Password);

    tested.scene->Leave();

    EXPECT_FALSE(tested.scene->WantsTextInput());
}

// Entering again starts from scratch: without the list, the bar or the notice from before, which are not drawn until
// the session asks for them again.
TEST(LoginSceneSessionTest, EnteringAgainClosesTheWindows)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheList(ServerListOf({{400, 100}})));
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    std::vector<FrameEvent> events = tested.Frame();
    ASSERT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    ASSERT_EQ(Harness::QuadsOf(events, GroupButtonSlot), 1u);

    ASSERT_TRUE(tested.scene->Enter().HasValue());

    events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, GroupButtonSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, OrnamentSlot), 0u);
}

TEST(LoginSceneSessionTest, EnteringAgainClosesTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    ASSERT_TRUE(tested.scene->Enter().HasValue());

    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), LoginBackgroundSlot), 0u);
    EXPECT_FALSE(tested.scene->WantsTextInput());
}

// A ConnectServer that refuses the connection: notice 0x70, with text 402 (0x4c1340).
TEST(LoginSceneSessionTest, ARefusedConnectShowsText402)
{
    Harness tested;
    tested.socket.connectResult = SocketError::Refused;
    ASSERT_TRUE(tested.scene->Enter().HasValue());

    tested.Step();

    ASSERT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, ConnectFailedText));
}

// The original's connect to the CS is blocking and runs before the login's first frame (0x6349eb calls 0x4c1340,
// which calls connect at 0x4e8625): the loading stays on screen until it ends, and the login's first frame already
// brings the notice (Q-C85). Here the connect does not block, and the scene holds the last frame while it connects:
// the GameLoop does not draw. It releases it when the scene saw the failure, with the notice open, not when the
// session fails: a frame drawn between the Poll and the Step would be the login without the notice.
TEST(LoginSceneSessionTest, AFailingConnectHoldsTheFrameUntilTheNotice)
{
    Harness tested;
    tested.socket.pollsUntilConnected = 2;
    tested.socket.connectResult = SocketError::Refused;
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.Step();
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.scene->Step(tested.input);
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, ConnectFailedText));
}

// A connect that fails at once (a closed port on the same machine, a host that does not resolve) comes out on the
// first Poll after Enter, and in normal mode that frame may have no step before the draw. The scene has not seen the
// failure yet: it holds the frame until its step opens the notice, and the login's first frame already brings it.
TEST(LoginSceneSessionTest, AConnectThatFailsAtOnceHoldsTheFrameUntilTheNotice)
{
    Harness tested;
    tested.socket.connectResult = SocketError::Refused;
    ASSERT_TRUE(tested.scene->Enter().HasValue());

    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.scene->Step(tested.input);
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
    EXPECT_TRUE(Harness::Drew(tested.Frame(), ConnectFailedText));
}

// The same with the GS: the F4 03 opens it in one Poll and the failure comes out in the next, with no step in between
// (two frames without steps). The scene never saw it connecting, and holds the frame anyway.
TEST(LoginSceneSessionTest, AGameServerConnectThatFailsBetweenStepsHoldsTheFrame)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    tested.socket.connectResult = SocketError::Refused;
    tested.socket.reads = {AddressReply(GameHost, GamePort)};

    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.scene->Step(tested.input);
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
    EXPECT_TRUE(Harness::Drew(tested.Frame(), ConnectFailedText));
}

// With the CS open the original goes on with the login and draws while it waits for the hello: the scene releases the
// frame.
TEST(LoginSceneSessionTest, AnOpenedConnectionDrawsTheLogin)
{
    Harness tested;
    tested.socket.pollsUntilConnected = 1;
    ASSERT_TRUE(tested.scene->Enter().HasValue());

    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
}

// The connect to the GS also blocks in the original (0x4e3396): with the address, the last frame stays on screen,
// already without the list (the click closed it, 0x645e10), until the GS opens.
TEST(LoginSceneSessionTest, TheGameServerConnectHoldsTheFrame)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
    tested.socket.pollsUntilConnected = 1;
    tested.socket.reads = {AddressReply(GameHost, GamePort)};

    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    EXPECT_TRUE(tested.scene->HoldsTheLastFrame());

    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_FALSE(tested.scene->HoldsTheLastFrame());
}

// Without character models or .obj, only the dragon's owner and the logo use RNG when drawing: two common rand per
// original frame. The connected time must not produce 64 catch-up frames.
TEST(LoginSceneSessionTest, ObjectEffectsResumeWithOneFrameAfterAHeldFrame)
{
    Harness tested(true);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.clock.Advance(std::chrono::milliseconds{40});
    tested.cloth.random = Client::Crt::CrtRandom(4);
    (void)tested.Frame(tested.clock.Now());
    ASSERT_EQ(tested.cloth.random.State(), 0xc6192e9eu) << "un frame inicial de dos objetos";
    tested.socket.pollsUntilConnected = 2;
    tested.session.Start();
    tested.scene->Step(tested.input);
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    ASSERT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.clock.Advance(std::chrono::seconds{5});
    tested.Step();
    tested.Step();
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    ASSERT_FALSE(tested.scene->HoldsTheLastFrame());
    tested.cloth.random = Client::Crt::CrtRandom(4);
    (void)tested.Frame(tested.clock.Now());
    EXPECT_EQ(tested.cloth.random.State(), 0xc6192e9eu) << "solo un frame al volver a dibujar";
}

TEST(LoginSceneSessionTest, AConnectStartedByTheUiCannotAccumulateObjectFramesBetweenSteps)
{
    Harness tested(true);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.clock.Advance(std::chrono::milliseconds{40});
    (void)tested.Frame(tested.clock.Now());
    tested.socket.pollsUntilConnected = 0;
    tested.Tap(Key::Escape);
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    ASSERT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.clock.Advance(std::chrono::seconds{5});
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    // The connect already ended when the next Step comes; the event already discarded the held time.
    tested.scene->Step(tested.input);
    ASSERT_FALSE(tested.scene->HoldsTheLastFrame());
    tested.cloth.random = Client::Crt::CrtRandom(4);
    (void)tested.Frame(tested.clock.Now());
    EXPECT_EQ(tested.cloth.random.State(), 0xc6192e9eu) << "dos objetos, ningún backlog del connect";
}

TEST(LoginSceneSessionTest, AConnectThatRunsWholeBetweenStepsLeavesOneFrameOfObjectEffects)
{
    Harness tested(true);
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    tested.clock.Advance(std::chrono::milliseconds{40});
    (void)tested.Frame(tested.clock.Now());
    tested.socket.connectResult = SocketError::Refused;
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    ASSERT_TRUE(tested.scene->HoldsTheLastFrame());
    tested.clock.Advance(std::chrono::seconds{5});
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::Failed);
    tested.scene->Step(tested.input);
    ASSERT_FALSE(tested.scene->HoldsTheLastFrame());
    tested.cloth.random = Client::Crt::CrtRandom(4);
    (void)tested.Frame(tested.clock.Now());
    EXPECT_EQ(tested.cloth.random.State(), 0xc6192e9eu) << "un frame para dueño del dragón y logo";
}

// The other side closing (the FD_CLOSE of 03): with the account open, the account closes and 0x70 comes out. Text 3,
// which the original puts in the message area first (0x555190), belongs to the chat, which comes with CL8.
TEST(LoginSceneSessionTest, APeerCloseShowsTheConnectNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.socket.peerClosed = true;
    tested.Step();

    ASSERT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, ConnectFailedText));
}

// The GS's order to close the game (F1 02 with 0, Q-C106), with the account open and the GS close behind: it is not a
// GameServerLost, so 0x70 does not come out and the account stays as it was, with its title. The original runs no
// other step after the WM_DESTROY: the Esc of that same step neither cancels the account nor connects again.
// main.cpp closes the game, with the session, not the scene.
TEST(LoginSceneSessionTest, AQuitOrderLeavesTheLoginAsItWas)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.socket.reads = {LogoutResult(0)};
    tested.socket.peerClosed = true;
    tested.Tap(Key::Escape);

    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 1u);
    EXPECT_TRUE(Harness::Drew(events, "servidor Veinte-1"));
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
    EXPECT_FALSE(Harness::Drew(events, ConnectFailedText));
    EXPECT_FALSE(tested.scene->WantsToQuit());
    EXPECT_FALSE(tested.Logged(LogLevel::Info, "se cancela la cuenta"));
}

// The color of the logo's first mesh (the last in the batch, after the character), or none.
std::optional<Client::Render::Color> LogoColorOf(const std::vector<FrameEvent>& events)
{
    const auto models = std::ranges::find(events, Kind::Models, &FrameEvent::kind);
    if (models == events.end() || models->modelVertices.size() < 6)
    {
        return std::nullopt;
    }
    return models->modelVertices[models->modelVertices.size() - 6].color;
}

// Q-C106: the login world does not advance on the quit order's step either: the logo light stays as on the step
// before, which did change it.
TEST(LoginSceneSessionTest, AQuitOrderDoesNotMoveTheLoginWorld)
{
    Harness tested;
    Client::Tests::WriteLoginLogo(tested.folder.Path());
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    const std::optional<Client::Render::Color> before = LogoColorOf(tested.Frame());
    tested.Step();
    const std::optional<Client::Render::Color> lit = LogoColorOf(tested.Frame());
    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(lit.has_value());
    ASSERT_NE(lit->red, before->red);

    tested.socket.reads = {LogoutResult(0)};
    tested.socket.peerClosed = true;
    tested.Tap(Key::Escape);

    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    const std::optional<Client::Render::Color> after = LogoColorOf(tested.Frame());
    ASSERT_TRUE(after.has_value());
    EXPECT_FLOAT_EQ(after->red, lit->red);
}

// The original's connect blocks inside a step (Q-C85), and what it takes does not go into the accumulator, which
// measures from after the steps (02): while it connects no step runs, and the login world does not advance. With the
// entry's CS: the logo light, already drawn, stays as on entering however many MuRet steps pass connecting, and goes
// on when the CS opens.
TEST(LoginSceneSessionTest, TheLoginWorldWaitsForTheConnectServer)
{
    Harness tested(true);
    Client::Tests::WriteLoginLogo(tested.folder.Path());
    tested.socket.pollsUntilConnected = 3;
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    const std::optional<Client::Render::Color> entered = LogoColorOf(tested.Frame());
    ASSERT_TRUE(entered.has_value());
    const std::int32_t clothSteps = tested.cloth.logicSteps;
    // What the last draw took: the test's, because in the loop the frame stays held.
    std::uint32_t random = tested.cloth.random.State();

    int connecting = 0;
    for (tested.Step(); tested.session.State() == SessionState::ConnectingConnectServer && connecting < 10;
         tested.Step())
    {
        ++connecting;
        // Nor the cloth: the step does not run it or take a CRT rand().
        EXPECT_EQ(tested.cloth.logicSteps, clothSteps) << connecting;
        EXPECT_EQ(tested.cloth.random.State(), random) << connecting;
        const std::optional<Client::Render::Color> waiting = LogoColorOf(tested.Frame());
        ASSERT_TRUE(waiting.has_value());
        EXPECT_FLOAT_EQ(waiting->red, entered->red) << connecting;
        random = tested.cloth.random.State();
    }
    ASSERT_GE(connecting, 2);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    EXPECT_EQ(tested.cloth.logicSteps, clothSteps + 1) << "el paso en que abrió ya corre";
    const std::optional<Client::Render::Color> opened = LogoColorOf(tested.Frame());
    ASSERT_TRUE(opened.has_value());
    EXPECT_NE(opened->red, entered->red);
}

// The same with the GS (0x4e3396): with the address, the light stays as on the last step before it.
TEST(LoginSceneSessionTest, TheLoginWorldWaitsForTheGameServer)
{
    Harness tested(true);
    Client::Tests::WriteLoginLogo(tested.folder.Path());
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    (void)tested.Frame();
    tested.Step();
    const std::optional<Client::Render::Color> before = LogoColorOf(tested.Frame());
    ASSERT_TRUE(before.has_value());
    tested.socket.pollsUntilConnected = 3;
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    // The step that receives the address still runs the cloth: the connect starts in it.
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    const std::int32_t clothSteps = tested.cloth.logicSteps;

    int connecting = 0;
    for (std::uint32_t random = tested.cloth.random.State();
         tested.session.State() == SessionState::ConnectingGameServer && connecting < 10; tested.Step())
    {
        ++connecting;
        EXPECT_EQ(tested.cloth.logicSteps, clothSteps) << connecting;
        EXPECT_EQ(tested.cloth.random.State(), random) << connecting;
        const std::optional<Client::Render::Color> waiting = LogoColorOf(tested.Frame());
        ASSERT_TRUE(waiting.has_value());
        EXPECT_FLOAT_EQ(waiting->red, before->red) << connecting;
        random = tested.cloth.random.State();
    }
    ASSERT_GE(connecting, 2);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_EQ(tested.cloth.logicSteps, clothSteps + 1) << "el paso en que abrió ya corre";
    const std::optional<Client::Render::Color> opened = LogoColorOf(tested.Frame());
    ASSERT_TRUE(opened.has_value());
    EXPECT_NE(opened->red, before->red);
}

// The 0x70's OK closes the game (Q-C69): the scene asks for it with WantsToQuit, with a log line.
TEST(LoginSceneSessionTest, OkOnTheConnectNoticeQuits)
{
    Harness tested;
    tested.socket.connectResult = SocketError::Refused;
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();
    ASSERT_EQ(Harness::QuadsOf(tested.Frame(), NoticeBoxSlot), 1u);
    EXPECT_FALSE(tested.scene->WantsToQuit());

    tested.Tap(Key::Enter);

    EXPECT_TRUE(tested.scene->WantsToQuit());
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "el OK del aviso cierra el juego"));
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), NoticeBoxSlot), 0u);
}

// Another version in the GS hello: notice 0x6f, with its two texts (0x4c1e20), and its OK also closes the game.
TEST(LoginSceneSessionTest, AnotherVersionShowsItsNotice)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ChooseTheLabServer());
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    tested.socket.reads = {GameHello(1, "09908")};
    tested.Step();

    ASSERT_EQ(tested.session.Failure(), SessionFailure::VersionMismatch);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 0u);
    EXPECT_TRUE(Harness::Drew(events, VersionFirstText));
    EXPECT_TRUE(Harness::Drew(events, VersionSecondText));

    tested.Tap(Key::Escape);
    EXPECT_TRUE(tested.scene->WantsToQuit());
}

TEST(LoginSceneSessionTest, EnteringAgainForgetsTheQuit)
{
    Harness tested;
    tested.socket.connectResult = SocketError::Refused;
    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();
    tested.Tap(Key::Enter);
    ASSERT_TRUE(tested.scene->WantsToQuit());

    ASSERT_TRUE(tested.scene->Enter().HasValue());

    EXPECT_FALSE(tested.scene->WantsToQuit());
}

// Cancel in the account (0x642810): the session starts over with the CS, and with its list the list window comes
// back.
TEST(LoginSceneSessionTest, CancelGoesBackToTheList)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.Tap(Key::Escape);

    EXPECT_EQ(tested.socket.connects.size(), 3u);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), LoginBackgroundSlot), 0u);
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), GroupButtonSlot), 1u);
    EXPECT_FALSE(tested.scene->WantsToQuit());
}

// 0x642810 only closes the window and 0x641830 only shows it: after a cancel, the next server's F1 00 shows the
// account and the password that were typed, with the focus where it was. The list comes back with the group that was
// chosen (0x645860), so the server's button is there without a click on the group.
TEST(LoginSceneSessionTest, ACancelledLoginKeepsWhatWasTyped)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.Type(Account);
    tested.Tap(Key::Tab);
    tested.Type(Password);

    tested.Tap(Key::Escape);
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    tested.ClickOn(tested.ListLayout(1).serverButtons[0]);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Harness::Drew(events, Account));
    EXPECT_TRUE(Harness::Drew(events, "********"));
    tested.Tap(Key::Enter);
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
}

// 0x6415c0 and 0x6451d0, in the build of each entry (0x65f300): both EDITs empty and no group chosen in the list.
TEST(LoginSceneSessionTest, EnteringAgainEmptiesTheLoginAndForgetsTheGroup)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.Type(Account);
    tested.Tap(Key::Tab);
    tested.Type(Password);

    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.serverButtons[0]);
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);

    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 1u);
    EXPECT_FALSE(Harness::Drew(events, Account));
    EXPECT_FALSE(Harness::Drew(events, "********"));
}

// 0x641682..0x6416bb, in the build of each entry: the saved account (0x57630a0) in the account's EDIT and the focus
// on the password, so the password and Enter send both; entering again writes it again over what was typed.
TEST(LoginSceneSessionTest, TheSavedAccountFillsTheLoginOnEachEntry)
{
    Harness tested(false, nullptr, {}, Account);
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    EXPECT_TRUE(Harness::Drew(tested.Frame(), Account));

    tested.Type(Password);
    tested.Tap(Key::Enter);

    ASSERT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    const auto expected = WriteLoginRequest(LoginRequest{Account, Password, TickCountMs(tested.clock.Now())});
    ASSERT_TRUE(expected.HasValue());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 1u);
    EXPECT_TRUE(std::ranges::equal(received.packets[0].Bytes(), expected.Value().packet.Bytes()));

    ASSERT_TRUE(tested.scene->Enter().HasValue());
    tested.Step();
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    const ServerListLayout layout = tested.ListLayout(1);
    tested.ClickOn(layout.groupButtons[0]);
    tested.ClickOn(layout.serverButtons[0]);
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    tested.Step();
    tested.Step();
    tested.socket.reads = {GameHello(1, ClientVersion)};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_TRUE(Harness::Drew(events, Account));
    EXPECT_FALSE(Harness::Drew(events, "********"));
}

// The EDITs take the letters of the code page (no filter, +0x4c at 0) and the sender copies their bytes as they are
// (0x641bf0 with 0x4c1690): the F1 01 carries one byte per letter, under its XOR.
TEST(LoginSceneSessionTest, AnAccountWithAccentsTravelsInTheBytesOfTheCodePage)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());

    tested.Type("\xc3\xb1"
                "and\xc3\xba");
    tested.Tap(Key::Tab);
    tested.Type("cl\xc3\xa1ve");
    tested.Tap(Key::Enter);

    ASSERT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    const auto expected = WriteLoginRequest(LoginRequest{"\xf1"
                                                         "and\xfa",
                                                         "cl\xe1ve", TickCountMs(tested.clock.Now())});
    ASSERT_TRUE(expected.HasValue());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 1u);
    EXPECT_TRUE(std::ranges::equal(received.packets[0].Bytes(), expected.Value().packet.Bytes()));
}

TEST(LoginSceneSessionTest, LoggedInGoesToCharacterSelect)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.TypeTheCredentials();
    EXPECT_EQ(tested.scene->Next(), std::nullopt);

    tested.socket.reads = {LoginResult(1)};
    tested.Step();

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.scene->Next(), SceneId::CharacterSelect);
}

// 0x634daf: the login moves on only with [0x57678c0] at 0x14, and an F1 05 that arrives after the accepted login
// leaves 0x44 there: the login stays, logged in.
TEST(LoginSceneSessionTest, AnAccountReplyAfterTheAcceptedLoginKeepsTheLogin)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.TypeTheCredentials();

    tested.socket.reads = {LoginResult(1), Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x05, 0x01})};
    tested.Step();

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.scene->Next(), std::nullopt);
}

// 0x641caf and 0x6435ff: with what an F1 12 left in the state, the OK closes the account and sends nothing; without
// the account, its notice opens all the same (0x641c62), and the OK of that notice opens the account and writes the 2
// again: the next login goes out.
TEST(LoginSceneSessionTest, AnAccountReplyHoldsTheLoginUntilANoticeOpensTheAccountAgain)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01})};
    tested.Step();

    tested.Tap(Key::Enter);
    EXPECT_EQ(Harness::QuadsOf(tested.Frame(), NoticeBoxSlot), 1u);
    EXPECT_EQ(tested.session.AccountReplyState(), std::optional<std::uint8_t>{std::uint8_t{0x0b}});
    tested.Tap(Key::Enter);
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);
    tested.TypeTheCredentials();
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);

    tested.socket.reads = {LoginResult(0), Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01})};
    tested.Step();
    tested.Tap(Key::Enter);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);
}

// And with both fields typed, nothing opens the account again: it stays closed, with nothing sent.
TEST(LoginSceneSessionTest, WithAnAccountReplyTheOkClosesTheAccountAndSendsNothing)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.socket.reads = {Client::Tests::Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01})};
    tested.Step();

    tested.TypeTheCredentials();

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    const std::vector<FrameEvent> events = tested.Frame();
    EXPECT_EQ(Harness::QuadsOf(events, LoginBackgroundSlot), 0u);
    EXPECT_EQ(Harness::QuadsOf(events, NoticeBoxSlot), 0u);
}

// The windows follow the last frame's screen: at 1024 × 768 the account goes where LayoutLogin says for 1024 × 768,
// and so does a click on its cancel.
TEST(LoginSceneSessionTest, TheWindowsFollowTheScreenOfTheLastFrame)
{
    Harness tested;
    ASSERT_NO_FATAL_FAILURE(tested.ReachTheLogin());
    tested.target.SetScreen(PixelSize{1024, 768});
    const std::vector<FrameEvent> events = tested.Frame();
    const LoginLayout layout = LayoutLogin(PixelSize{1024, 768});
    const auto background =
        std::ranges::find_if(events, [](const FrameEvent& event) { return event.texture == LoginBackgroundSlot; });
    ASSERT_NE(background, events.end());
    // The top left corner, with y from the bottom (UiImage).
    EXPECT_EQ(background->vertices[0].x, static_cast<float>(layout.window.x));
    EXPECT_EQ(background->vertices[0].y, static_cast<float>(768 - layout.window.y));

    tested.ClickOn(layout.cancel);

    EXPECT_EQ(tested.socket.connects.size(), 3u);
}

// The screen changes while the login is on (the options' Aceptar): the windows already open, the account and a notice,
// go to where a login that began on that screen has them, in the quads of the next frame and in the zones that read the
// mouse, with the press on the middle of the cancel button.
TEST(LoginSceneSessionTest, AScreenChangedAtTheLoginKeepsTheWindowsInPlace)
{
    constexpr PixelSize Wide{1920, 1080};
    using Positions = std::vector<std::pair<std::uint32_t, std::array<float, 12>>>;
    const auto positionsOf = [](const std::vector<FrameEvent>& events)
    {
        Positions positions;
        for (const FrameEvent& event : events)
        {
            std::array<float, 12> corners{};
            for (std::size_t i = 0; i < event.vertices.size(); ++i)
            {
                corners[2 * i] = event.vertices[i].x;
                corners[2 * i + 1] = event.vertices[i].y;
            }
            positions.emplace_back(event.texture ? event.texture->value : 0u, corners);
        }
        return positions;
    };
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    const Client::Render::CanvasTransform scene = layout.Grown(Client::Render::Canvas::Scene);

    // One host per process: the login that began on the wide screen goes first, the one that changed second.
    struct Outcome
    {
        Positions quads;
        std::size_t connects = 0;
        std::size_t sent = 0;
    };
    const auto run = [&](bool changeAtTheLogin)
    {
        Outcome outcome;
        Harness tested;
        if (!changeAtTheLogin)
            tested.target.SetScreen(Wide);
        EXPECT_NO_FATAL_FAILURE(tested.ReachTheLogin());
        static_cast<void>(tested.Frame());
        tested.Tap(Key::Enter);
        static_cast<void>(tested.Frame());
        if (changeAtTheLogin)
            tested.target.SetScreen(Wide);
        outcome.quads = positionsOf(tested.Frame());

        // The notice goes away with Enter, and the press on the cancel at the wide screen's place reconnects.
        tested.Tap(Key::Enter);
        static_cast<void>(tested.Frame());
        const std::size_t connects = tested.socket.connects.size();
        tested.ClickOn(OnTheScreen(LayoutLogin(scene.area).cancel, scene));
        outcome.connects = tested.socket.connects.size() - connects;
        outcome.sent = tested.socket.sent.size();
        return outcome;
    };
    const Outcome began = run(false);
    const Outcome changed = run(true);
    ASSERT_FALSE(began.quads.empty());
    EXPECT_EQ(changed.quads, began.quads);
    EXPECT_EQ(began.connects, 1u);
    EXPECT_EQ(changed.connects, began.connects);
    EXPECT_EQ(changed.sent, began.sent);
}
// The login's windows draw right after the messages (flushes 1 and 2, the notices and the area, after the texts): they
// get the blend and the white the ported drawing left, not the texts' additive one.
TEST(LoginSceneSessionTest, TheWindowsGetTheBatchTheMessagesLeft)
{
    Client::Kernel::WorldState world;
    Harness tested(false, &world);
    ASSERT_NO_FATAL_FAILURE(EnterTheLoginWorld(tested, world));
    tested.socket.reads = {Hello()};
    tested.Step();
    tested.socket.reads = {ServerList({400})};
    tested.Step();
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    Client::Ui::MessageAreaState& area = world.States().chat.area;
    area.notices[0] = Client::Ui::NoticeRow{.text = "aviso", .highlighted = 1};
    area.noticeCount = 1;
    area.rows[static_cast<std::size_t>(area.firstShown)] =
        Client::Ui::MessageAreaRow{.name = "Zorzal", .text = "hola", .type = Client::Ui::ChatMessage};
    area.count = 120;
    std::vector<Client::Tests::BatchHandOff> atEachFlush;
    std::vector<std::vector<std::string>> texts;
    tested.target.onGui = [&tested, &atEachFlush, &texts](const Client::Render::GuiDrawList& list)
    {
        atEachFlush.push_back(Client::Tests::HandOffOf(tested.target.Sprites()));
        texts.push_back(Client::Tests::DecodedGuiTexts(list, tested.documents.store));
    };

    static_cast<void>(tested.Frame());

    tested.target.onGui = {};
    constexpr std::size_t AfterTheArea = 3;
    ASSERT_GT(atEachFlush.size(), AfterTheArea);
    const Client::Tests::BatchHandOff& out = atEachFlush[AfterTheArea];
    EXPECT_EQ(out.blend, Client::Render::BlendMode::Alpha);
    EXPECT_TRUE(out.alphaTest);
    EXPECT_EQ(out.color.red, 1.0f);
    EXPECT_EQ(out.color.alpha, 1.0f);
    // The scene's own draw: the notice and the row in their flushes, read as drawn.
    ASSERT_GT(texts.size(), AfterTheArea);
    EXPECT_NE(std::ranges::find(texts[1], "aviso"), texts[1].end()) << testing::PrintToString(texts[1]);
    EXPECT_NE(std::ranges::find(texts[2], "Zorzal: hola"), texts[2].end()) << testing::PrintToString(texts[2]);
}
} // namespace
