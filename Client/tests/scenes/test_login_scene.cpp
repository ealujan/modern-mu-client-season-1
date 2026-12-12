#include "Scenes/LoginScene.h"
#include "Audio/IMusicStream.h"
#include "Audio/Playback.h"
#include "Render/Pass3D.h"
#include "Camera/SceneCameras.h"

#include "FrontEnd/ServerAddress.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Maps/WorldFolder.h"
#include "Input/InputState.h"
#include "Network/Connection.h"
#include "Network/IdentityObfuscation.h"
#include "Network/SocketError.h"
#include "Render/OriginalQuad.h"
#include "Render/OriginalSkewedQuad.h"
#include "Render/CanvasTransform.h"
#include "Render/QuadCorner.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/PackedColor.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SceneWorlds.h"
#include "Assets/TextureSets.h"
#include "Kernel/WorldState.h"
#include "support/AppPrinters.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/FakeTextureStore.h"
#include "support/GateFiles.h"
#include "support/GoldenDir.h"
#include "support/ItemFiles.h"
#include "support/ItemSetFiles.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/SkillFiles.h"
#include "support/ScenePrinters.h"
#include "support/TemporaryFolder.h"
#include "support/TestGameServer.h"
#include "support/UiInput.h"
#include "Ui/GameCursor.h"
#include "Ui/Widget.h"
#include "FrontEnd/LoginModels.h"
#include "support/FixedRandom.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// Client::Scenes::LoginScene: scene 2 without the session asking for a window. It enters like 0x6349a0 (its
// textures, the windows' and the ConnectServer) and draws like 0x6350b0. With a synthetic Data\, the fake texture
// table and the RecordingFrameTarget, which records each quad, each text, the end of 2D and the 3D pass in order. Its
// UI with the session (CL5.5) is in test_login_scene_session.cpp. The texts are made up: Text.bmd's do not go into
// the tests.
namespace
{
using Client::Assets::LoginTextureSet;
using Client::Assets::WindowTextureSet;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::PixelSize;
using Client::FrontEnd::ServerAddress;
using Client::FrontEnd::SessionState;
using Client::FrontEnd::WorldOf;
using Client::Input::InputState;
using Client::Kernel::SceneId;
using Client::Network::Connection;
using Client::Network::IdentityObfuscation;
using Client::Network::SocketError;
using Client::Render::BlendMode;
using Client::Render::Canvas;
using Client::Render::Color;
using Client::Render::FanCorners;
using Client::Render::OriginalQuad;
using Client::Render::OriginalSkewedQuad;
using Client::Render::QuadCorner;
using Client::Render::QuadCorners;
using Client::Render::ScreenLayout;
using Client::Render::SkewedFanCorners;
using Client::Render::TextureSlot;
using Client::Render::Text::BottomAlignedAt;
using Client::Render::Text::FontKind;
using Client::Render::Text::RightAlignedAt;
using Client::Render::Text::TextColors;
using Client::Render::Text::TextExtent;
using Client::Render::Text::TextStyle;
using Client::Scenes::LoginLeftText;
using Client::Scenes::LoginRightText;
using Client::Scenes::LoginScene;
using Client::Scenes::LoginVersionText;
using Client::Scenes::PlaceVersion;
using Client::Scenes::SceneContext;
using Client::Session::ServerSession;
using Client::Session::SessionSettings;
using Client::Tables::GameData;
using Client::Tables::LoadGameData;
using Client::Tests::FakeClock;
using Client::Tests::FakeSocket;
using Client::Tests::FakeTextureStore;
using Client::Tests::FixedSeed;
using Client::Tests::FrameEvent;
using Client::Tests::GameClientKeys;
using Client::Tests::RecordedText;
using Client::Tests::RecordingFrameTarget;
using Client::Tests::RecordingSink;
using Client::Tests::RecordingTextDrawer;
using Client::Tests::TemporaryFolder;
using Client::Tests::WriteTextTable;
using Client::Tests::WriteTextureSet;
using Client::Ui::CursorQuad;
using Client::Ui::Point;

using Kind = FrameEvent::Kind;

constexpr std::string_view LeftText = "texto de la izquierda";
constexpr std::string_view RightText = "texto de la derecha";
constexpr std::string_view VersionFormat = "prueba %s fin";
constexpr std::string_view Version = "9.8.7";
constexpr std::string_view VersionPlaced = "prueba 9.8.7 fin";

// The style of the three texts: font DAT_05763554, the text in white (DAT_006c8e5c) and the background at 0x80000000
// (DAT_006c8e64).
constexpr TextStyle LoginTextStyle{FontKind::Normal, TextColors{PackedColor{0xffffffff}, PackedColor{0x80000000}}};

// The colors of 0x6350b0: the backgrounds' white, glColor3f(0.25, 0.1, 0.1) of the sand and glColor3f(0.8, 0.7, 0.6)
// of the texts.
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color SandColor{0.25f, 0.1f, 0.1f, 1.0f};
constexpr Color TextColor{0.8f, 0.7f, 0.6f, 1.0f};

// The frame clock of the tests that do not look at the sand.
constexpr std::chrono::milliseconds AnyClock{40};

std::map<std::size_t, std::string> LoginTexts()
{
    return {{LoginLeftText, std::string(LeftText)},
            {LoginRightText, std::string(RightText)},
            {LoginVersionText, std::string(VersionFormat)}};
}

QuadCorners CornersOf(const FrameEvent& event)
{
    QuadCorners corners{};
    constexpr std::array<std::size_t, 4> fan = {0, 1, 2, 5};
    for (std::size_t i = 0; i < fan.size(); ++i)
    {
        const auto& vertex = event.vertices[fan[i]];
        corners[i] = {vertex.x, vertex.y, vertex.u, vertex.v};
    }
    return corners;
}

// Where a quad laid out on `canvas`'s area lands on the screen: the fan on the area, moved by the canvas's GL shift
// (ADR 0031, ADR 0032: every size anchors, 1,280 × 1,024 included).
QuadCorners OnTheCanvas(QuadCorners corners, PixelSize screen, Canvas canvas)
{
    const Client::Render::CanvasTransform transform = ScreenLayout::For(screen).Transform(canvas);
    const glm::vec2 shift = transform.GlShift();
    for (QuadCorner& corner : corners)
    {
        corner.x += shift.x;
        corner.y += shift.y;
    }
    return corners;
}

void ExpectSameCorners(const QuadCorners& actual, const QuadCorners& expected)
{
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        SCOPED_TRACE(i);
        EXPECT_EQ(actual[i].x, expected[i].x);
        EXPECT_EQ(actual[i].y, expected[i].y);
        EXPECT_EQ(actual[i].u, expected[i].u);
        EXPECT_EQ(actual[i].v, expected[i].v);
    }
}

void ExpectColor(const FrameEvent& event, const Color& color)
{
    for (const auto& vertex : event.vertices)
    {
        EXPECT_EQ(vertex.color, color);
    }
}

// The backgrounds of 0x6350b0: 0x621b60(slot, x, 25, 320, 320, 0, 0, 1, 1, 1, 1, 0).
OriginalQuad Background(std::uint16_t slot, float x)
{
    return OriginalQuad{.slot = TextureSlot{slot},
                        .x = x,
                        .y = 25.0f,
                        .width = 320.0f,
                        .height = 320.0f,
                        .scaleSize = true,
                        .scalePosition = true};
}

// A sand's u: ((int) T % 100000) · speed, with the arithmetic on the x87 and stored as float.
float SandU(std::chrono::milliseconds clock, float speed)
{
    return static_cast<float>(static_cast<double>(clock.count() % 100000) * static_cast<double>(speed));
}

OriginalSkewedQuad Sand(std::uint16_t slot, float u, float du, float dv)
{
    return OriginalSkewedQuad{.slot = TextureSlot{slot},
                              .x = 0.0f,
                              .y = 25.0f,
                              .width = 640.0f,
                              .height = 430.0f,
                              .u = u,
                              .v = 0.0f,
                              .du = du,
                              .dv = dv};
}

TextExtent ExtentOf(std::string_view text)
{
    return {static_cast<int>(text.size()) * RecordingTextDrawer::LetterWidth, RecordingTextDrawer::Height};
}

struct Harness
{
    explicit Harness(PixelSize screen = {640, 480}, const std::map<std::size_t, std::string>& texts = LoginTexts())
        : log(sink, LogLevel::Debug), target(screen)
    {
        WriteTextureSet(folder.Path(), LoginTextureSet);
        WriteTextureSet(folder.Path(), WindowTextureSet);
        WriteTextTable(folder.Path(), texts);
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
    }

    LoginScene& Make(ServerSession* session = nullptr)
    {
        return scene.emplace(SceneContext{folder.Path(), store, log}, data, models, session, Version, FixedSeed);
    }

    LoginScene& MakeWithWorld(Client::Kernel::WorldState& world, ServerSession* session = nullptr)
    {
        return scene.emplace(
            SceneContext{.dataRoot = Client::Tests::GoldenDir(), .textures = store, .log = log, .world = &world}, data,
            models, session, Version, FixedSeed);
    }

    // With `input`'s mouse in the context, which the cursor reads in the draw.
    LoginScene& MakeWithTheMouse()
    {
        return scene.emplace(SceneContext{.dataRoot = folder.Path(), .textures = store, .log = log, .input = &input},
                             data, models, nullptr, Version, FixedSeed);
    }

    std::vector<FrameEvent> Frame(std::chrono::milliseconds clock = AnyClock)
    {
        Client::Render::Frame::SceneCanvas& canvas = target.BeginFrame(clock);
        scene->Render(canvas);
        target.Present();
        return target.frames.back().events;
    }

    TemporaryFolder folder{"login-scene"};
    FakeTextureStore store;
    RecordingSink sink;
    Log log;
    RecordingFrameTarget target;
    GameData data;
    Client::FrontEnd::SingleModelLibrary models;
    std::optional<LoginScene> scene;
    InputState input;
};

class RecordingPlayback final : public Client::Audio::IPlayback, public Client::Audio::IMusicStream
{
public:
    void PlaySound(std::int32_t, std::optional<glm::vec3>, bool) override {}
    void StopSound(std::int32_t, bool) override {}
    void Play(std::string_view path, Client::Audio::MusicRepeat) override
    {
        music.emplace_back(path);
    }
    void Stop() override {}
    [[nodiscard]] int ProgressPercent() const override
    {
        return 0;
    }
    void SetEffectsVolume(std::uint8_t) override {}
    void SetListener(glm::vec3, glm::vec3) override {}
    void ReleaseWorldSounds() override
    {
        ++worldSoundReleases;
    }

    std::vector<std::string> music;
    int worldSoundReleases = 0;
};

// A session that has not connected yet, on a FakeSocket.
struct Session
{
    Session()
        : connection(socket, IdentityObfuscation::Shared(), clock, log, 1),
          session(connection, clock, log, GameClientKeys(), SessionSettings{ServerAddress{"10.0.0.1", 44405}}, nullptr)
    {
    }

    FakeSocket socket;
    FakeClock clock;
    RecordingSink sink;
    Log log{sink, LogLevel::Debug};
    Connection connection;
    ServerSession session;
};

std::vector<Kind> KindsOf(const std::vector<FrameEvent>& events)
{
    std::vector<Kind> kinds;
    for (const FrameEvent& event : events)
    {
        kinds.push_back(event.kind);
    }
    return kinds;
}

// 0x6350b0: the two backgrounds, the end of 2D, the 3D pass, the two sands and the three texts. Two frames: the
// second starts with the additive blending the first left, and the backgrounds still go with normal.
TEST(LoginSceneTest, DrawsInTheOrderOfTheOriginal)
{
    Harness tested;
    ASSERT_TRUE(tested.Make().Enter().HasValue());
    const std::vector<Kind> expected = {Kind::Quad, Kind::Quad, Kind::Flush, Kind::Models, Kind::Quad,
                                        Kind::Quad, Kind::Text, Kind::Text,  Kind::Text};

    for (int frame = 0; frame < 2; ++frame)
    {
        SCOPED_TRACE(frame);
        const std::vector<FrameEvent> events = tested.Frame();

        ASSERT_EQ(KindsOf(events), expected);
        EXPECT_EQ(events[0].texture, TextureSlot{0x15});
        EXPECT_EQ(events[1].texture, TextureSlot{0x16});
        EXPECT_EQ(events[4].texture, TextureSlot{0x5c2});
        EXPECT_EQ(events[5].texture, TextureSlot{0x5c3});
        for (const std::size_t background : {0u, 1u})
        {
            EXPECT_EQ(events[background].blend, BlendMode::Alpha);
            EXPECT_TRUE(events[background].alphaTest);
            ExpectColor(events[background], White);
        }
        for (const std::size_t sand : {4u, 5u})
        {
            EXPECT_EQ(events[sand].blend, BlendMode::Additive);
            EXPECT_FALSE(events[sand].alphaTest);
            ExpectColor(events[sand], SandColor);
        }
        // 0x554000 does not change the blending: the texts come out additive, with GL's color.
        for (const std::size_t text : {6u, 7u, 8u})
        {
            EXPECT_EQ(events[text].blend, BlendMode::Additive);
            ExpectColor(events[text], TextColor);
        }
        EXPECT_EQ(events[6].text.text, LeftText);
        EXPECT_EQ(events[7].text.text, RightText);
        EXPECT_EQ(events[8].text.text, VersionPlaced);
    }
}

// The render scale's mark: the backgrounds, the end of the 2D, the world pass and the sands are the scene; the texts
// are the interface.
TEST(LoginSceneTest, TheLoginMarksTheSceneAfterTheSands)
{
    Harness tested;
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 9u);
    EXPECT_EQ(tested.target.frames.back().sceneEnd, std::optional<std::size_t>{6});
    EXPECT_EQ(events[5].texture, TextureSlot{0x5c3});
    EXPECT_EQ(events[6].kind, Kind::Text);
}

// 0x635560: the last thing in the frame, after the UI, is the game cursor (0x5ac2d0) at the WndProc's mouse, with
// normal blending and in white even though the texts left additive; with the button down, the CursorPush. Without
// the mouse in the context (the other tests), there is no cursor.
TEST(LoginSceneTest, DrawsTheGameCursorLast)
{
    constexpr PixelSize Screen{1024, 768};
    Harness tested(Screen);
    ASSERT_TRUE(tested.MakeWithTheMouse().Enter().HasValue());
    Client::Tests::MoveMouse(tested.input, 512, 384);

    std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 10u);
    const FrameEvent& cursor = events.back();
    EXPECT_EQ(cursor.kind, Kind::Quad);
    EXPECT_EQ(cursor.texture, TextureSlot{2});
    EXPECT_EQ(cursor.blend, BlendMode::Alpha);
    EXPECT_TRUE(cursor.alphaTest);
    ExpectColor(cursor, White);
    ExpectSameCorners(CornersOf(cursor), FanCorners(CursorQuad(Point{320, 240}, false), Screen));

    Client::Tests::PressLeft(tested.input);
    events = tested.Frame();
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.back().texture, TextureSlot{3});
}

// The backgrounds and the sands with 0x6350b0's arguments, at 640 × 480 and on another screen.
TEST(LoginSceneTest, UsesTheQuadsOfTheOriginal)
{
    constexpr std::chrono::milliseconds clock{123456};
    for (const PixelSize screen : {PixelSize{640, 480}, PixelSize{1024, 768}, PixelSize{1280, 1024}})
    {
        SCOPED_TRACE(screen.width);
        Harness tested(screen);
        ASSERT_TRUE(tested.Make().Enter().HasValue());

        const std::vector<FrameEvent> events = tested.Frame(clock);

        ASSERT_EQ(events.size(), 9u);
        const PixelSize area = ScreenLayout::For(screen).Transform(Canvas::Scene).area;
        ExpectSameCorners(CornersOf(events[0]),
                          OnTheCanvas(FanCorners(Background(0x15, 0.0f), area), screen, Canvas::Scene));
        ExpectSameCorners(CornersOf(events[1]),
                          OnTheCanvas(FanCorners(Background(0x16, 320.0f), area), screen, Canvas::Scene));
        ExpectSameCorners(
            CornersOf(events[4]),
            OnTheCanvas(SkewedFanCorners(Sand(0x5c2, SandU(clock, 0.0001f), 0.3f, 0.3f), area), screen, Canvas::Scene));
        ExpectSameCorners(
            CornersOf(events[5]),
            OnTheCanvas(SkewedFanCorners(Sand(0x5c3, SandU(clock, 0.0005f), 3.0f, 2.0f), area), screen, Canvas::Scene));
    }
}

// The scene's world is its table's, 55 (World56): without that folder, as in this one, the login goes without
// terrain, says so in the log and draws the rest.
TEST(LoginSceneTest, WithoutWorld56TheLoginStillDraws)
{
    Harness tested;
    ASSERT_TRUE(WorldOf(SceneId::Login).has_value());
    EXPECT_EQ(Client::Maps::WorldFolder(WorldOf(SceneId::Login)->map), "World56");
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 9u);
    EXPECT_EQ(events[3].kind, Kind::Models);
    bool warned = false;
    for (const auto& line : tested.sink.lines)
    {
        warned =
            warned || line.find("el login va sin el terreno: Data\\World56\\EncTerrain56.att") != std::string::npos;
    }
    EXPECT_TRUE(warned);
}

// The 3D pass goes with scene 2's fixed camera (0x635ae0) in the viewport of 0x620db0(0, 25, 640, 430): at
// 640 × 480, GL's y is 480 − 25 − 430 (CL6.3).
TEST(LoginSceneTest, TheModelsGetThePassOfTheLoginCamera)
{
    Harness tested;
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    const std::vector<FrameEvent> events = tested.Frame();

    ASSERT_EQ(events.size(), 9u);
    ASSERT_EQ(events[3].kind, Kind::Models);
    ASSERT_TRUE(events[3].pass.has_value());
    const Client::Render::Pass3D expected = Client::Render::MakePass3D(
        Client::Core::PixelSize{640, 480}, Client::Camera::WorldViewport, Client::Camera::LoginCamera());
    EXPECT_EQ(events[3].pass->viewport, glm::ivec4(0, 25, 640, 430));
    EXPECT_EQ(events[3].pass->projection, expected.projection);
    EXPECT_EQ(events[3].pass->view, expected.view);
}

// The sands' u comes from the frame clock (Q-C65): another clock, another u; 100 s later, the same, because the
// count is modulo 100000 ms.
TEST(LoginSceneTest, TheSandRunsWithTheFrameClock)
{
    Harness tested;
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    const QuadCorners first = CornersOf(tested.Frame(std::chrono::milliseconds{1234})[4]);
    const QuadCorners later = CornersOf(tested.Frame(std::chrono::milliseconds{5678})[4]);
    const QuadCorners wrapped = CornersOf(tested.Frame(std::chrono::milliseconds{101234})[4]);
    const QuadCorners fast = CornersOf(tested.Frame(std::chrono::milliseconds{1234})[5]);

    EXPECT_EQ(first[0].u, SandU(std::chrono::milliseconds{1234}, 0.0001f));
    EXPECT_NE(later[0].u, first[0].u);
    EXPECT_EQ(later[0].u, SandU(std::chrono::milliseconds{5678}, 0.0001f));
    EXPECT_EQ(wrapped[0].u, first[0].u);
    EXPECT_EQ(fast[0].u, SandU(std::chrono::milliseconds{1234}, 0.0005f));
}

// Below 100 % at 1080p the windows' scale is capped (ADR 0031 decision 10): Left, with the version, lies on the
// screen's bottom and Center in the middle, 135 pixels (80 of its rows) higher. The two texts rest on the bottom with
// the version.
TEST(LoginSceneTest, TheTextsRestOnTheBottomWithTheVersion)
{
    const Client::Tests::ScopedInterfaceScale smaller(75);
    const PixelSize screen{1920, 1080};
    Harness tested(screen);
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    tested.Frame();

    const std::vector<RecordedText>& texts = tested.target.Texts();
    ASSERT_EQ(texts.size(), 3u);
    const PixelSize area = ScreenLayout::For(screen).CanvasArea(Canvas::Center);
    ASSERT_EQ(area, (PixelSize{1080, 810}));
    EXPECT_EQ(texts[0].y, BottomAlignedAt(479, ExtentOf(LeftText), area) + 80);
    EXPECT_EQ(texts[1].y, BottomAlignedAt(479, ExtentOf(RightText), area) + 80);
    EXPECT_EQ(texts[2].y, BottomAlignedAt(479, ExtentOf(VersionPlaced), area));
}

// Resting on y 479, with TextLayout's integer division: 454 ends at x = 335, 455 starts there and the version's goes
// at x = 0.
TEST(LoginSceneTest, PlacesTheTextsLikeTheOriginal)
{
    for (const PixelSize screen : {PixelSize{640, 480}, PixelSize{1280, 1024}})
    {
        SCOPED_TRACE(screen.width);
        Harness tested(screen);
        ASSERT_TRUE(tested.Make().Enter().HasValue());

        tested.Frame();

        const std::vector<RecordedText>& texts = tested.target.Texts();
        ASSERT_EQ(texts.size(), 3u);
        // The texts lay out on their canvas's area: 1,280 × 960 at 1,280 × 1,024.
        const PixelSize area = ScreenLayout::For(screen).CanvasArea(Canvas::Center);
        EXPECT_EQ(texts[0].x, RightAlignedAt(335, ExtentOf(LeftText), area));
        EXPECT_EQ(texts[0].y, BottomAlignedAt(479, ExtentOf(LeftText), area));
        EXPECT_EQ(texts[1].x, 335);
        EXPECT_EQ(texts[1].y, BottomAlignedAt(479, ExtentOf(RightText), area));
        EXPECT_EQ(texts[2].x, 0);
        EXPECT_EQ(texts[2].y, BottomAlignedAt(479, ExtentOf(VersionPlaced), area));
        for (const RecordedText& text : texts)
        {
            EXPECT_EQ(text.style, LoginTextStyle);
        }
    }
}

// 456 with MuRet's version where the text marks it (Q-C61).
TEST(LoginSceneTest, ShowsTheVersionOfMuRet)
{
    Harness tested;
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    tested.Frame();

    ASSERT_EQ(tested.target.Texts().size(), 3u);
    EXPECT_EQ(tested.target.Texts()[2].text, VersionPlaced);
}

// Only the first "%s"; the rest of the text goes as is, and without "%s" the text stays as it is: it is never a
// format.
TEST(LoginSceneTest, PlacesTheVersionOnlyWhereTheTextMarksIt)
{
    EXPECT_EQ(PlaceVersion("a %s b", "1.2"), "a 1.2 b");
    EXPECT_EQ(PlaceVersion("%s", "1.2"), "1.2");
    EXPECT_EQ(PlaceVersion("%s y %s", "1.2"), "1.2 y %s");
    EXPECT_EQ(PlaceVersion("%d %s %n", "1.2"), "%d 1.2 %n");
    EXPECT_EQ(PlaceVersion("sin marca", "1.2"), "sin marca");
    EXPECT_EQ(PlaceVersion("", "1.2"), "");
}

// 0x6349a0: the textures, its own and the windows', and then the ConnectServer (0x4c1340).
TEST(LoginSceneTest, StartsTheSessionOnEnter)
{
    Harness tested;
    Session online;
    LoginScene& scene = tested.Make(&online.session);
    ASSERT_EQ(online.session.State(), SessionState::Idle);

    ASSERT_TRUE(scene.Enter().HasValue());

    EXPECT_EQ(online.session.State(), SessionState::ConnectingConnectServer);
    ASSERT_EQ(online.socket.connects.size(), 1u);
    EXPECT_EQ(online.socket.connects[0].host, "10.0.0.1");
    EXPECT_EQ(online.socket.connects[0].port, 44405);
    EXPECT_EQ(tested.store.Size(), LoginTextureSet.size() + WindowTextureSet.size());
    EXPECT_EQ(scene.Next(), std::nullopt);
    EXPECT_FALSE(scene.WantsToQuit());
    EXPECT_FALSE(scene.WantsTextInput());
}

TEST(LoginSceneTest, TheFirstStepRequestsTheLoginThemeOnce)
{
    RecordingPlayback playback;
    Client::Kernel::WorldState world;
    Harness tested;
    world.AudioPlayback() = &playback;
    world.Music().Attach(&playback);
    LoginScene& scene = tested.MakeWithWorld(world);

    const auto first = scene.Enter();
    ASSERT_TRUE(first.HasValue()) << first.Error();
    EXPECT_TRUE(playback.music.empty());
    scene.Step(tested.input);
    scene.Step(tested.input);
    const auto second = scene.Enter();
    ASSERT_TRUE(second.HasValue()) << second.Error();
    scene.Step(tested.input);

    ASSERT_EQ(playback.music.size(), 1u);
    EXPECT_EQ(playback.music.front(), "Music\\main_theme.mp3");
    EXPECT_EQ(playback.worldSoundReleases, 2);
}

// 0x6349a0 connects to the CS blocking (0x6349eb) before the music (0x634c31): no theme while the connect holds the
// loading frame.
TEST(LoginSceneTest, TheLoginThemeWaitsForTheConnect)
{
    RecordingPlayback playback;
    Client::Kernel::WorldState world;
    Session online;
    Harness tested;
    world.AudioPlayback() = &playback;
    world.Music().Attach(&playback);
    online.socket.pollsUntilConnected = 1;
    LoginScene& scene = tested.MakeWithWorld(world, &online.session);
    ASSERT_TRUE(scene.Enter().HasValue());
    static_cast<void>(online.session.Poll());
    ASSERT_EQ(online.session.State(), SessionState::ConnectingConnectServer);

    scene.Step(tested.input);
    EXPECT_TRUE(playback.music.empty());
    static_cast<void>(online.session.Poll());
    scene.Step(tested.input);

    ASSERT_EQ(playback.music.size(), 1u);
    EXPECT_EQ(playback.music.front(), "Music\\main_theme.mp3");
}

// 0x4c1340 returns even when the connect fails, and 0x6349a0 goes on to the music.
TEST(LoginSceneTest, AFailedConnectStillStartsTheLoginTheme)
{
    RecordingPlayback playback;
    Client::Kernel::WorldState world;
    Session online;
    Harness tested;
    world.AudioPlayback() = &playback;
    world.Music().Attach(&playback);
    online.socket.connectResult = SocketError::Refused;
    LoginScene& scene = tested.MakeWithWorld(world, &online.session);
    ASSERT_TRUE(scene.Enter().HasValue());
    static_cast<void>(online.session.Poll());
    ASSERT_NE(online.session.State(), SessionState::ConnectingConnectServer);

    scene.Step(tested.input);

    ASSERT_EQ(playback.music.size(), 1u);
    EXPECT_EQ(playback.music.front(), "Music\\main_theme.mp3");
}

// Without a server (Main without a host), the scene draws anyway and does not ask for the selection.
TEST(LoginSceneTest, WithoutASessionItDrawsAndDoesNotConnect)
{
    Harness tested;
    LoginScene& scene = tested.Make();
    ASSERT_TRUE(scene.Enter().HasValue());

    for (int step = 0; step < 100; ++step)
    {
        scene.Step(tested.input);
    }

    EXPECT_EQ(scene.Next(), std::nullopt);
    EXPECT_FALSE(scene.HoldsTheLastFrame());
    EXPECT_EQ(tested.Frame().size(), 9u);
}

// 0x6350b0 neither draws nor presents while 0x7d3a13d is 0 (0x6350b6..0x6350c4), and the entering step turns it on
// (0x634c87): with or without a connection, the login is not seen before its first step. Without a session, the
// scene holds the frame until that step; so the first one's embers are born around (0, 0, 0) (Q-C137).
TEST(LoginSceneTest, WithoutASessionItHoldsTheFrameUntilItsFirstStep)
{
    Harness tested;
    LoginScene& scene = tested.Make();
    ASSERT_TRUE(scene.Enter().HasValue());
    EXPECT_TRUE(scene.HoldsTheLastFrame());

    scene.Step(tested.input);
    EXPECT_FALSE(scene.HoldsTheLastFrame());

    ASSERT_TRUE(scene.Enter().HasValue());
    EXPECT_TRUE(scene.HoldsTheLastFrame());
}

// The started session is not enough: the selection comes with the login accepted (LoggedIn).
// test_login_scene_loopback.cpp tests it end to end.
TEST(LoginSceneTest, StaysWhileTheSessionIsNotLoggedIn)
{
    Harness tested;
    Session online;
    LoginScene& scene = tested.Make(&online.session);
    ASSERT_TRUE(scene.Enter().HasValue());
    static_cast<void>(online.session.Poll());

    scene.Step(tested.input);

    EXPECT_NE(online.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(scene.Next(), std::nullopt);
}

// A missing texture stops before uploading anything and before connecting.
TEST(LoginSceneTest, AMissingTextureFailsWithItsName)
{
    Harness tested;
    std::filesystem::remove(tested.folder.Path() / "Logo/Login_Back02.OZJ");
    Session online;
    LoginScene& scene = tested.Make(&online.session);

    const auto entered = scene.Enter();

    ASSERT_FALSE(entered.HasValue());
    EXPECT_NE(entered.Error().find("Logo\\Login_Back02.jpg"), std::string::npos) << entered.Error();
    EXPECT_EQ(tested.store.Size(), 0u);
    EXPECT_EQ(online.session.State(), SessionState::Idle);
    EXPECT_TRUE(online.socket.connects.empty());
}

// A missing window texture also stops before connecting. What was uploaded is released with the Leave, as the
// SceneManager does with an Enter that fails.
TEST(LoginSceneTest, AMissingWindowTextureFailsWithItsName)
{
    Harness tested;
    std::filesystem::remove(tested.folder.Path() / "Interface/message_back.OZT");
    Session online;
    LoginScene& scene = tested.Make(&online.session);

    const auto entered = scene.Enter();

    ASSERT_FALSE(entered.HasValue());
    EXPECT_NE(entered.Error().find("Interface\\message_back.tga"), std::string::npos) << entered.Error();
    EXPECT_EQ(online.session.State(), SessionState::Idle);
    EXPECT_TRUE(online.socket.connects.empty());
    scene.Leave();
    EXPECT_EQ(tested.store.Size(), 0u);
}

// The login's 18 and the windows' 3, in that order.
TEST(LoginSceneTest, LeaveReleasesItsTwentyOneSlots)
{
    Harness tested;
    LoginScene& scene = tested.Make();
    ASSERT_TRUE(scene.Enter().HasValue());

    scene.Leave();

    std::vector<std::uint16_t> slots;
    for (const auto& entry : LoginTextureSet)
    {
        slots.push_back(entry.slot);
    }
    for (const auto& entry : WindowTextureSet)
    {
        slots.push_back(entry.slot);
    }
    EXPECT_EQ(tested.store.released, slots);
    EXPECT_EQ(tested.store.Size(), 0u);
}

// Without Text.bmd in GameData (a test, or a table that was not read), the rest is drawn anyway.
TEST(LoginSceneTest, WithoutTextsItDrawsTheRest)
{
    Harness tested;
    tested.data = GameData{};
    ASSERT_TRUE(tested.Make().Enter().HasValue());

    const std::vector<FrameEvent> events = tested.Frame();

    EXPECT_EQ(KindsOf(events),
              (std::vector<Kind>{Kind::Quad, Kind::Quad, Kind::Flush, Kind::Models, Kind::Quad, Kind::Quad}));
    EXPECT_TRUE(tested.target.Texts().empty());
}

// The tests build scenes on the stack, and MSVC's is 1 MB: the large tables (the particles' 3000 places, the
// sprites' 1000) go on the heap, and the scene stays small.
TEST(LoginSceneTest, FitsOnTheStackOfATest)
{
    constexpr std::size_t Limit = 128 * 1024;
    EXPECT_LT(sizeof(Client::Scenes::LoginScene), Limit);
}
} // namespace
