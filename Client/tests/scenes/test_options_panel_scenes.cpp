#include "Scenes/GameScene.h"

#include "App/ClientSettings.h"
#include "App/Config.h"
#include "App/IScreen.h"
#include "Assets/GameModels.h"
#include "Assets/SceneTextures.h"
#include "Assets/TextureSets.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/ServerListWindow.h"
#include "FrontEnd/SessionState.h"
#include "Gui/ClientSettings.h"
#include "Gui/GuiHost.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsPanel.h"
#include "I18n/Catalog.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Network/Connection.h"
#include "Network/IdentityObfuscation.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Platform/Resolution.h"
#include "Protocol/Session/BuildConstants.h"
#include "Render/TextureSlot.h"
#include "Scenes/LoginScene.h"
#include "Scenes/SceneContext.h"
#include "Session/RuntimeStates.h"
#include "Session/ServerSession.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/MenuBar.h"
#include "Ui/Widget.h"
#include "support/ChatTexts.h"
#include "support/DataWorld.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/FakeTextureStore.h"
#include "support/FixedRandom.h"
#include "support/GateFiles.h"
#include "support/GoldenDir.h"
#include "support/ItemFiles.h"
#include "support/ItemSetFiles.h"
#include "support/LetterMeasure.h"
#include "support/FakeScreen.h"
#include "support/LiveScreenSettings.h"
#include "support/LongTexts.h"
#include "support/OptionsPanelHost.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/SessionHarness.h"
#include "support/SessionPackets.h"
#include "support/SkillFiles.h"
#include "support/TemporaryFolder.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The options panel in the scenes (ADR 0036): the login's Esc window and the game's Esc menu open it in place of the
// old options windows, on the Hud canvas, with the input offered to the GUI host before the game, as Main does.
namespace
{
using Client::Input::InputEvent;
using Client::Input::Key;
using Client::Input::MouseButton;

constexpr Client::Core::PixelSize Screen{640, 480};

// The panel's controls at 640 × 480 and 100 %, where a reference unit is a pixel: the panel's top left is
// (170, 84.4) on the Hud canvas (opciones.rcss), and these are the middles of its controls.
struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};
constexpr Point SonidoTab{351.7f, 123.6f};
constexpr Point JuegoTab{415.0f, 123.6f};
// Efectos' check on Sonido.
constexpr Point SoundsCheck{441.7f, 175.3f};
constexpr Point AutoAttackCheck{441.7f, 152.8f};
// Aceptar, the first of the buttons under the rows.
constexpr Point AceptarButton{275.8f, 281.1f};
constexpr Point ResolutionField{393.3f, 153.2f};
// The second row of the resolution list, which opens under its field.
constexpr Point SecondResolution{393.3f, 183.6f};
// The language on Juego, and the second row of its list.
constexpr Point LanguageField{393.3f, 220.7f};
constexpr Point SpanishChoice{393.3f, 251.1f};
// Inside the panel, on its stone.
constexpr Point OnThePanel{320.0f, 260.0f};
// Left of the panel, over the world.
constexpr Point OverTheWorld{50.0f, 400.0f};

// The game's Esc menu (0x623f90): its buttons from x 0x104 to 0x17c, button i from y (6 + 3i) · 10.
constexpr Point AnotherCharacterButton{300.0f, 125.0f};
constexpr Point OptionsButton{300.0f, 155.0f};

// R31: what today's dialog sent (Esc, Opciones, auto attack off, close, Esc, another character), recorded before it
// went: no packet until another character, then this C1 F3 30 alone, in the clear. The panel sends the same once its
// auto attack off is accepted.
constexpr std::array<std::uint8_t, 28> RecordedOptionPacket{0xc1, 0x1c, 0xf3, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                                            0x00, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x04, 0x08, 0x04, 0x00,
                                                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

using Client::Tests::LiveScreenSettings;

// The sizes the settings offer, the display's modes too.
std::vector<Client::Platform::Resolution> ScreenSizes()
{
    return {{640, 480}, {800, 600}, {1024, 768}};
}
using Client::Tests::NewScreen;
using Client::Tests::ScreenBefore;

std::vector<std::string> WentBack()
{
    return {std::string(NewScreen), std::string(ScreenBefore)};
}

std::vector<std::vector<Client::GameGui::SettingChange>> NewScreenSaved()
{
    return {{{"Video", "Width", "800"}, {"Video", "Height", "600"}, {"Video", "DisplayMode", "windowed"}}};
}

// Main's routing (Platform::Sdl::PumpEvents with the host's offer): the game gets what no window took.
void Send(Client::Gui::GuiHost& host, Client::Input::InputState& input, const InputEvent& event)
{
    if (!host.Offer(event, input))
        input.Apply(event);
}

std::string FileText(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

// The game scene entered with a chosen character, without drawing: the dialogs' step runs (0x623e70), the world's
// does not. Its Data is a copy, so Macro.txt is written there.
class GameWithThePanel : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_NO_FATAL_FAILURE(online.LogIn());
        online.session.RequestCharacterList();
        online.ReceiveTheList({{0, "Heroe"}});
        online.session.ChooseCharacter(std::uint8_t{0});
        ASSERT_NE(online.session.ChosenCharacter(), nullptr);
        std::filesystem::copy(Client::Tests::RepoDataDir() / "Interface", data.Path() / "Interface",
                              std::filesystem::copy_options::recursive);
        const auto loaded = models->Load(Client::Tests::RepoDataDir(), store, online.log);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        ASSERT_NE(gui.host, nullptr);
    }

    void Enter(Client::GameGui::IClientSettings* settings = nullptr)
    {
        scene.emplace(Client::Scenes::SceneContext{.dataRoot = data.Path(),
                                                   .textures = store,
                                                   .log = online.log,
                                                   .cloth = &dataWorld->cloth,
                                                   .world = &World(),
                                                   .textMeasure = &letters,
                                                   .states = &dataWorld->states,
                                                   .gui = gui.host.get(),
                                                   .settings = settings},
                      &online.session, models.get(), nullptr, &models->TextureSlots(), nullptr, nullptr, &texts);
        const auto entered = scene->Enter();
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        Step();
        sentBefore = online.socket.sent.size();
    }

    Client::Kernel::WorldState& World()
    {
        return dataWorld->world;
    }

    // GameClient updates the host before each frame (BeforeSceneFrame).
    void Step()
    {
        gui.host->Update();
        scene->Step(input);
        input.ConsumeEdges();
        ASSERT_FALSE(scene->Failure().has_value()) << *scene->Failure();
    }

    void Tap(Key key)
    {
        Send(*gui.host, input, {.kind = InputEvent::Kind::KeyDown, .key = key});
        Step();
        Send(*gui.host, input, {.kind = InputEvent::Kind::KeyUp, .key = key});
        Step();
    }

    // A frame, so the panel shows what the last step changed; the mouse there for a frame, as a player moves it; and
    // the left button down, then a step.
    void Press(Point at)
    {
        Step();
        Send(*gui.host, input, {.kind = InputEvent::Kind::Motion, .x = at.x, .y = at.y});
        Step();
        Send(*gui.host, input, {.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
        Step();
    }

    void Click(Point at)
    {
        Press(at);
        Send(*gui.host, input, {.kind = InputEvent::Kind::ButtonUp, .button = MouseButton::Left});
        Step();
    }

    // Esc and the menu's Opciones.
    void OpenThePanel()
    {
        Tap(Key::Escape);
        Click(OptionsButton);
    }

    // The packets since Enter, as the GameServer reads them, in the clear.
    [[nodiscard]] std::vector<std::vector<std::uint8_t>> Sent() const
    {
        Client::Network::PacketSerials serials;
        const auto received =
            Client::Tests::AsTheGameServerReceives(std::span(online.socket.sent).subspan(sentBefore), serials);
        std::vector<std::vector<std::uint8_t>> packets;
        for (const auto& packet : received.packets)
        {
            const auto plain = Client::Network::Xor32Decode(packet);
            std::vector<std::uint8_t> bytes;
            for (const std::byte byte : plain.Bytes())
                bytes.push_back(static_cast<std::uint8_t>(byte));
            packets.push_back(std::move(bytes));
        }
        return packets;
    }

    // The client's settings over `file`, from a 640 × 480 config without audio (the sounds off, and no device), with
    // two more sizes to choose, on `screen`. They outlive the scene, as Main's do, whose panel saves to them and sends
    // the screen back through them when it goes.
    Client::App::ClientSettings* SettingsSavedIn(const std::filesystem::path& file)
    {
        Client::App::ClientConfig config;
        config.width = 640;
        config.height = 480;
        config.soundOnOff = false;
        Client::App::ClientSettings& settings = clientSettings.emplace(config, file, ScreenSizes(), online.log);
        settings.DriveScreen(&screen);
        return &settings;
    }

    [[nodiscard]] std::ptrdiff_t RestartLines() const
    {
        return std::ranges::count(online.sink.lines, "[info] opciones: lo guardado se aplica al reiniciar el juego");
    }

    // The panel opened over live settings, 800 x 600 chosen in place of 640 x 480 and accepted: the question is open.
    void AcceptANewResolution()
    {
        ASSERT_NO_FATAL_FAILURE(Enter(&live));
        OpenThePanel();
        Click(ResolutionField);
        Click(SecondResolution);
        Click(AceptarButton);
        ASSERT_TRUE(gui.KeepScreenOpen());
    }

    LiveScreenSettings live;
    Client::Tests::FakeScreen screen{
        Client::App::DisplayOffer{.monitorModes = ScreenSizes(), .desktop = Client::Platform::Resolution{1024, 768}},
        Screen};
    std::unique_ptr<Client::Tests::DataWorld> dataWorld = std::make_unique<Client::Tests::DataWorld>();
    Client::Tests::LoggedInSession online{&dataWorld->resources};
    Client::Tests::TemporaryFolder data{"options-panel-scenes"};
    Client::Tests::FakeTextureStore store;
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(Client::Tests::ChatTexts());
    std::unique_ptr<Client::Assets::GameModels> models = std::make_unique<Client::Assets::GameModels>();
    Client::Tests::LetterMeasure letters;
    Client::Tests::OptionsPanelHost gui{Screen};
    std::optional<Client::App::ClientSettings> clientSettings;
    std::optional<Client::Scenes::GameScene> scene;
    Client::Input::InputState input;
    std::size_t sentBefore = 0;
};

std::vector<std::vector<Client::GameGui::SettingChange>> SpanishSaved()
{
    return {{{"Interface", "Language", "es"}}};
}

TEST_F(GameWithThePanel, AnAcceptedLanguageIsAppliedAndSaved)
{
    ASSERT_NO_FATAL_FAILURE(Enter(&live));
    OpenThePanel();
    Click(JuegoTab);
    Click(LanguageField);
    Click(SpanishChoice);
    ASSERT_TRUE(live.languages.empty());

    Click(AceptarButton);

    EXPECT_EQ(live.languages, std::vector{1});
    EXPECT_EQ(live.saves, SpanishSaved());
}

TEST_F(GameWithThePanel, EscDropsALanguage)
{
    ASSERT_NO_FATAL_FAILURE(Enter(&live));
    OpenThePanel();
    Click(JuegoTab);
    Click(LanguageField);
    Click(SpanishChoice);

    Tap(Key::Escape);

    ASSERT_FALSE(gui.PanelOpen());
    EXPECT_TRUE(live.languages.empty());
    EXPECT_TRUE(live.saves.empty());
}

// What was said stays as it was said; what is said after the change is in the new language, and the server hears
// nothing of it.
TEST_F(GameWithThePanel, TheChatKeepsItsLinesAndTheNextNoticeIsInTheNewLanguage)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    const auto say = [this](std::string_view command)
    {
        Tap(Key::Enter);
        InputEvent typed{.kind = InputEvent::Kind::Text};
        typed.text = command;
        Send(*gui.host, input, typed);
        Step();
        Tap(Key::Enter);
    };
    say("/callar");
    const auto lines = [this]
    {
        std::vector<std::string> said;
        for (const Client::Ui::ChatEntry& entry : World().States().chat.log.entries)
            said.push_back(entry.text);
        return said;
    };
    ASSERT_EQ(lines(), std::vector<std::string>{"aviso callar"});
    const std::size_t packets = Sent().size();

    const Client::I18n::Catalog catalog = Client::Tests::CatalogOf(
        Client::Tests::PoEntry(Client::Tests::ChatWhisperOffNoticeText, "aviso callar", "whispers off") +
        Client::Tests::PoEntry(Client::Tests::ChatWhisperOnNoticeText, "aviso escuchar", "whispers on"));
    texts.Translate(&catalog);
    scene->TextsChanged();
    Step();
    EXPECT_EQ(lines(), std::vector<std::string>{"aviso callar"});
    EXPECT_EQ(Sent().size(), packets);
    // Else the line waits the steps that keep a player from flooding the chat.
    World().ChatInput().brake = 0;
    say("/escuchar");

    EXPECT_EQ(lines(), (std::vector<std::string>{"whispers on", "aviso callar"}));
}

// The Esc menu's Opciones (0x625538) opens the panel where dialog 0x93 was, and the menu closes.
TEST_F(GameWithThePanel, TheEscMenuOptionsButtonOpensThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Enter());

    OpenThePanel();

    EXPECT_TRUE(gui.PanelOpen());
    EXPECT_EQ(World().Dialogs().current, 0);
}

// R31: the panel sends nothing itself. Turning auto attack off there and leaving to the selection sends the C1 F3 30
// the old dialog sent, byte for byte, at the same moment (0x624f13).
TEST_F(GameWithThePanel, TheOptionPacketGoesWhenTheOldDialogSentIt)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Click(JuegoTab);
    Click(AutoAttackCheck);
    // The language is the client's: no packet has it.
    Click(LanguageField);
    Click(SpanishChoice);
    Click(AceptarButton);
    ASSERT_FALSE(World().GameUi().autoAttack);
    ASSERT_FALSE(gui.PanelOpen());
    EXPECT_TRUE(Sent().empty());
    Tap(Key::Escape);
    Click(AnotherCharacterButton);

    const std::vector<std::vector<std::uint8_t>> sent = Sent();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0], std::vector<std::uint8_t>(RecordedOptionPacket.begin(), RecordedOptionPacket.end()));
}

TEST_F(GameWithThePanel, AGameOptionWaitsForAceptar)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Click(JuegoTab);
    Click(AutoAttackCheck);

    EXPECT_TRUE(World().GameUi().autoAttack);
}

TEST_F(GameWithThePanel, EscDropsAGameOption)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    Click(JuegoTab);
    Click(AutoAttackCheck);

    Tap(Key::Escape);

    ASSERT_FALSE(gui.PanelOpen());
    EXPECT_TRUE(World().GameUi().autoAttack);
}

// R29: a press the panel does not take reaches the game (0x7d36874), which holds it as it held one with dialog 0x93
// open: the world does not use it (TheOpenPanelHoldsTheGameAsDialog0x93Did).
TEST_F(GameWithThePanel, ClicksOutsideThePanelReachTheGame)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Press(OverTheWorld);

    EXPECT_TRUE(World().Mouse().leftHeld);
}

// While the panel is open, the gates that read "a dialog is open" read it too (test_game_ui, test_game_hud).
TEST_F(GameWithThePanel, TheOpenPanelHoldsTheGameAsDialog0x93Did)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    ASSERT_FALSE(World().Dialogs().optionsPanel);
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());
    EXPECT_TRUE(World().Dialogs().optionsPanel);

    Click(AceptarButton);

    ASSERT_FALSE(gui.PanelOpen());
    EXPECT_FALSE(World().Dialogs().optionsPanel);
}

TEST_F(GameWithThePanel, EscLetsTheGameGo)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(World().Dialogs().optionsPanel);

    Tap(Key::Escape);

    EXPECT_FALSE(World().Dialogs().optionsPanel);
}

// The question after a new screen holds it too, until it is answered.
TEST_F(GameWithThePanel, TheQuestionHoldsTheGameUntilItIsAnswered)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());
    EXPECT_TRUE(World().Dialogs().optionsPanel);

    Tap(Key::Enter);

    ASSERT_FALSE(gui.KeepScreenOpen());
    EXPECT_FALSE(World().Dialogs().optionsPanel);
}

// The panel opens under the mouse that pressed Opciones: a second press there, the mouse still, is the panel's.
TEST_F(GameWithThePanel, APressWhereThePanelOpenedUnderTheMouseStaysInIt)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Send(*gui.host, input, {.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
    Step();

    EXPECT_FALSE(World().Mouse().leftHeld);
}

TEST_F(GameWithThePanel, PressesOnThePanelStayInIt)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Press(OnThePanel);

    EXPECT_FALSE(World().Mouse().leftHeld);
}

// Esc closes the panel, as it closed dialog 0x93 (0x623f6a, with its sound), and does not open the menu.
TEST_F(GameWithThePanel, EscClosesThePanelAndNotTheMenu)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(gui.PanelOpen());

    Tap(Key::Escape);

    EXPECT_FALSE(gui.PanelOpen());
    EXPECT_EQ(World().Dialogs().current, 0);
}

// The cursor and the map banner are documents of the game scene's (over the world Task 7): open while it is.
TEST_F(GameWithThePanel, TheSceneOpensAndClosesItsCursor)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    EXPECT_TRUE(gui.DocumentOpen("cursor.rml"));
    EXPECT_TRUE(gui.DocumentOpen("cartel-del-mapa.rml"));

    scene->Leave();

    EXPECT_FALSE(gui.DocumentOpen("cursor.rml"));
    EXPECT_FALSE(gui.DocumentOpen("cartel-del-mapa.rml"));
}

// With a list of the panel open, Esc closes the list: the panel stays, and the menu does not open.
TEST_F(GameWithThePanel, EscWithAListOpenKeepsThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    Click(ResolutionField);

    Tap(Key::Escape);

    EXPECT_TRUE(gui.PanelOpen());
    EXPECT_EQ(World().Dialogs().current, 0);
}

TEST_F(GameWithThePanel, TheEscAfterTheListClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    Click(ResolutionField);
    Tap(Key::Escape);

    Tap(Key::Escape);

    EXPECT_FALSE(gui.PanelOpen());
    EXPECT_EQ(World().Dialogs().current, 0);
}

// R29: a resolution chosen in the panel is in the config file the game started with once the player keeps it, as the
// config reads it.
TEST_F(GameWithThePanel, AKeptResolutionIsInTheConfig)
{
    const std::filesystem::path file = data.Path() / "muret-client.ini";
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(file)));
    OpenThePanel();
    Click(ResolutionField);
    Click(SecondResolution);
    Click(AceptarButton);
    ASSERT_TRUE(gui.KeepScreenOpen());

    Tap(Key::Enter);

    const auto read = Client::App::ParseConfig(FileText(file));
    ASSERT_TRUE(read.HasValue()) << read.Error().message;
    EXPECT_EQ(read.Value().width, 800);
    EXPECT_EQ(read.Value().height, 600);
}

// The game left (another character, a warp to the selection) with the panel open: as Cancelar, nothing is written.
TEST_F(GameWithThePanel, LeavingTheGameWithThePanelOpenSavesNothing)
{
    const std::filesystem::path file = data.Path() / "muret-client.ini";
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(file)));
    OpenThePanel();
    Click(ResolutionField);
    Click(SecondResolution);
    ASSERT_TRUE(gui.PanelOpen());

    scene.reset();

    EXPECT_FALSE(std::filesystem::exists(file));
}

// The world outlives the scene: leaving with the panel open lets the game go for the next time it enters.
TEST_F(GameWithThePanel, LeavingTheGameWithThePanelOpenLetsTheGameGo)
{
    ASSERT_NO_FATAL_FAILURE(Enter());
    OpenThePanel();
    ASSERT_TRUE(World().Dialogs().optionsPanel);

    scene->Leave();

    EXPECT_FALSE(World().Dialogs().optionsPanel);
}

// Review Focus 1: the window refused the resolution, so the config keeps the screen it has.
TEST_F(GameWithThePanel, ARefusedResolutionIsNotInTheConfig)
{
    const std::filesystem::path file = data.Path() / "muret-client.ini";
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(file)));
    screen.Refuse("the window could not go windowed");
    OpenThePanel();
    Click(ResolutionField);
    Click(SecondResolution);

    Click(AceptarButton);

    ASSERT_EQ(screen.Changes().size(), 1U);
    EXPECT_FALSE(std::filesystem::exists(file));
}

TEST_F(GameWithThePanel, ARefusedResolutionWaitsForNoRestart)
{
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(data.Path() / "muret-client.ini")));
    screen.Refuse("the window could not go windowed");
    OpenThePanel();
    Click(ResolutionField);
    Click(SecondResolution);

    Click(AceptarButton);

    ASSERT_EQ(screen.Changes().size(), 1U);
    EXPECT_EQ(RestartLines(), 0);
}

// R30: sounds turned on in a game that started without audio wait for the next start: the log says so once, when the
// panel is accepted.
TEST_F(GameWithThePanel, SoundsThatWaitForARestartAreLoggedOnAceptar)
{
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(data.Path() / "muret-client.ini")));
    OpenThePanel();
    Click(SonidoTab);
    Click(SoundsCheck);
    ASSERT_EQ(RestartLines(), 0);

    Click(AceptarButton);

    EXPECT_EQ(RestartLines(), 1);
}

// The countdown's way back reaches Main's window through the client's settings when the game is left.
TEST_F(GameWithThePanel, LeavingTheGameWhileItAsksSendsTheWindowBack)
{
    ASSERT_NO_FATAL_FAILURE(Enter(SettingsSavedIn(data.Path() / "muret-client.ini")));
    OpenThePanel();
    Click(ResolutionField);
    Click(SecondResolution);
    Click(AceptarButton);
    ASSERT_TRUE(gui.KeepScreenOpen());

    scene.reset();

    ASSERT_EQ(screen.Changes().size(), 2U);
    EXPECT_EQ(screen.Changes().back().size, (Client::Platform::Resolution{640, 480}));
}

// An Aceptar the window took a new screen from asks whether to keep it, in place of the panel.
TEST_F(GameWithThePanel, AnAcceptedNewResolutionAsksToKeepIt)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    EXPECT_FALSE(gui.PanelOpen());
}

TEST_F(GameWithThePanel, EnterKeepsTheNewScreen)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Enter);

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.saves, NewScreenSaved());
    EXPECT_EQ(live.screens, std::vector<std::string>{std::string(NewScreen)});
}

// The Enter is the question's: the chat does not open with it.
TEST_F(GameWithThePanel, TheEnterThatKeepsDoesNotOpenTheChat)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Enter);

    EXPECT_FALSE(World().GameUi().chatOpen);
}

// A press and its release inside one frame is still the Enter (Q-C630): the chat gets it too, so the question must.
TEST_F(GameWithThePanel, AnEnterPressedAndReleasedInOneFrameKeepsTheNewScreen)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Send(*gui.host, input, {.kind = InputEvent::Kind::KeyDown, .key = Key::Enter});
    Send(*gui.host, input, {.kind = InputEvent::Kind::KeyUp, .key = Key::Enter});
    Step();

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.saves, NewScreenSaved());
    EXPECT_FALSE(World().GameUi().chatOpen);
}

TEST_F(GameWithThePanel, EscGoesBackToTheScreenBefore)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Escape);

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.screens, WentBack());
    EXPECT_TRUE(live.saves.empty());
}

// The Esc is the question's, as the panel's was: the menu does not open.
TEST_F(GameWithThePanel, TheEscThatGoesBackDoesNotOpenTheMenu)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Escape);

    EXPECT_EQ(World().Dialogs().current, 0);
}

// The countdown is the game's time, a step at a time.
TEST_F(GameWithThePanel, FifteenSecondsOfStepsGoBackToTheScreenBefore)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());
    const Client::Core::Duration length = World().Time().Length();
    const std::int64_t steps = (Client::GameGui::KeepScreenWait + length - Client::Core::Duration{1}) / length;

    for (std::int64_t step = 1; step < steps; ++step)
        Step();
    ASSERT_TRUE(gui.KeepScreenOpen());
    Step();

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.screens, WentBack());
    EXPECT_TRUE(live.saves.empty());
}

// Review Focus 3: the game left during the countdown (another character, a warp to the selection) goes back first.
TEST_F(GameWithThePanel, LeavingTheGameWhileItAsksGoesBack)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    scene->Leave();

    EXPECT_EQ(live.screens, WentBack());
    EXPECT_TRUE(live.saves.empty());
}

// The login over a Data folder with its textures and empty tables, with the server list in: the bar, the Esc window
// and the options as the player reaches them.
class LoginWithThePanel : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_NE(gui.host, nullptr);
        const std::filesystem::path& root = folder.Path();
        Client::Tests::WriteTextureSet(root, Client::Assets::LoginTextureSet);
        Client::Tests::WriteTextureSet(root, Client::Assets::WindowTextureSet);
        Client::Tests::WriteTextureSet(root, Client::Assets::CreditIllustrationSets.front());
        Client::Tests::WriteTextTable(root, std::map<std::size_t, std::string>{{450, "Cuenta"}, {451, "Clave"}});
        Client::Tests::WriteSceneFile(root, "Gate.bmd", Client::Tests::GateTableBytes({}));
        Client::Tests::WriteSceneFile(root, "Local/Item.bmd", Client::Tests::EmptyItemTableBytes());
        Client::Tests::WriteEmptyItemSetFiles(root);
        Client::Tests::WriteEmptySkillFile(root);
        auto loaded = Client::Tables::LoadGameData(root);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        gameData = std::move(loaded).Value();
        scene.emplace(Client::Scenes::SceneContext{.dataRoot = root,
                                                   .textures = store,
                                                   .log = log,
                                                   .textMeasure = &letters,
                                                   .gui = gui.host.get(),
                                                   .settings = &live},
                      gameData, loginModels, &session, "0.0.0", Client::Tests::FixedSeed);
        const auto entered = scene->Enter();
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        socket.reads = {Client::Tests::Hello()};
        Step();
        socket.reads = {Client::Tests::ServerList({400})};
        Step();
        ASSERT_EQ(session.State(), Client::FrontEnd::SessionState::ChoosingServer);
    }

    void Step()
    {
        static_cast<void>(session.Poll());
        gui.host->Update();
        scene->Step(input);
        input.ConsumeEdges();
        ASSERT_FALSE(scene->Failure().has_value()) << *scene->Failure();
    }

    void ClickOn(const Client::Ui::Rect& rect)
    {
        const float x = static_cast<float>(rect.x) + static_cast<float>(rect.width) / 2.0f;
        const float y = static_cast<float>(rect.y) + static_cast<float>(rect.height) / 2.0f;
        Send(*gui.host, input, {.kind = InputEvent::Kind::Motion, .x = x, .y = y});
        Send(*gui.host, input, {.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
        Step();
        Send(*gui.host, input, {.kind = InputEvent::Kind::ButtonUp, .button = MouseButton::Left});
        Step();
    }

    void Tap(Key key)
    {
        Send(*gui.host, input, {.kind = InputEvent::Kind::KeyDown, .key = key});
        Step();
        Send(*gui.host, input, {.kind = InputEvent::Kind::KeyUp, .key = key});
        Step();
    }

    // A frame first, so the panel shows what the last step changed (a tab, a list), then a click there.
    void ClickOnThePanel(Point at)
    {
        Step();
        ClickOn(Client::Ui::Rect{static_cast<int>(at.x), static_cast<int>(at.y), 1, 1});
    }

    // The Esc window's options button (its third, 0x647e75).
    [[nodiscard]] Client::Ui::Rect EscapeOptionsButton() const
    {
        const auto line = store.Find(Client::Render::TextureSlot{0x72d});
        EXPECT_TRUE(line.has_value());
        const int lineHeight = line.has_value() ? line->texture.textureHeight : 0;
        return Client::FrontEnd::LayoutEscapeWindow(Screen, 6, lineHeight).buttons[2];
    }

    // The bar's menu and the Esc window's options.
    void OpenThePanel()
    {
        ClickOn(Client::Ui::LayoutMenuBar(Screen).menu);
        ClickOn(EscapeOptionsButton());
    }

    // The list's server (400, of group 20), its address and the GameServer's hello: the account window is open.
    void ReachTheLogin()
    {
        const auto line = store.Find(Client::Render::TextureSlot{0x19});
        ASSERT_TRUE(line.has_value());
        const Client::FrontEnd::ServerListLayout layout =
            Client::FrontEnd::LayoutServerList(Screen,
                                               Client::FrontEnd::DescriptionHeight(Client::Assets::TextureBufferSize{
                                                   line->texture.textureWidth, line->texture.textureHeight}),
                                               1);
        ClickOn(layout.groupButtons[0]);
        ClickOn(layout.serverButtons[0]);
        socket.reads = {Client::Tests::AddressReply("10.0.0.2", 55901)};
        Step();
        Step();
        socket.reads = {Client::Tests::GameHello(1, Client::Protocol::Session::ClientVersion)};
        Step();
        ASSERT_EQ(session.State(), Client::FrontEnd::SessionState::WaitingCredentials);
    }

    void Type(std::string text)
    {
        InputEvent typed{.kind = InputEvent::Kind::Text};
        typed.text = std::move(text);
        Send(*gui.host, input, typed);
        Step();
    }

    // A press on the account window, left of the panel and under its fields: the window takes the focus (0x65fc61)
    // the bar took when its menu was pressed, and with it Enter.
    void FocusTheLogin()
    {
        ClickOn(Client::Ui::Rect{158, 378, 4, 4});
    }

    // The account, Tab and the password, a step each.
    void TypeTheCredentials()
    {
        Type("user0001");
        Tap(Key::Tab);
        Type("pass0002");
    }

    // 800 x 600 chosen in place of 640 x 480 and accepted: the question is open.
    void AcceptANewResolution()
    {
        ASSERT_NO_FATAL_FAILURE(OpenThePanel());
        ClickOnThePanel(ResolutionField);
        ClickOnThePanel(SecondResolution);
        ClickOnThePanel(AceptarButton);
        ASSERT_TRUE(gui.KeepScreenOpen());
    }

    LiveScreenSettings live;
    Client::Tests::OptionsPanelHost gui{Screen};
    Client::Tests::TemporaryFolder folder{"options-panel-login"};
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeSocket socket;
    Client::Tests::FakeClock clock;
    Client::Network::Connection connection{socket, Client::Network::IdentityObfuscation::Shared(), clock, log, 1};
    Client::Session::ServerSession session{
        connection,
        clock,
        log,
        Client::Tests::GameClientKeys(),
        Client::Session::SessionSettings{Client::FrontEnd::ServerAddress{"10.0.0.1", 44405}},
        nullptr};
    Client::Tests::FakeTextureStore store;
    Client::Tests::LetterMeasure letters;
    Client::Tables::GameData gameData;
    Client::FrontEnd::SingleModelLibrary loginModels;
    std::optional<Client::Scenes::LoginScene> scene;
    Client::Input::InputState input;
};

TEST_F(LoginWithThePanel, AnAcceptedLanguageIsAppliedAndSaved)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    ClickOnThePanel(JuegoTab);
    ClickOnThePanel(LanguageField);
    ClickOnThePanel(SpanishChoice);
    ASSERT_TRUE(live.languages.empty());

    ClickOnThePanel(AceptarButton);

    EXPECT_EQ(live.languages, std::vector{1});
    EXPECT_EQ(live.saves, SpanishSaved());
}

TEST_F(LoginWithThePanel, TheLoginOptionsButtonOpensThePanel)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());

    EXPECT_TRUE(gui.PanelOpen());
}

// Esc closes it (the old window's 0x41ed10 with 0x19).
TEST_F(LoginWithThePanel, EscClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    ASSERT_TRUE(gui.PanelOpen());

    Tap(Key::Escape);

    EXPECT_FALSE(gui.PanelOpen());
}

TEST_F(LoginWithThePanel, EscWithAListOpenKeepsThePanel)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    ClickOnThePanel(ResolutionField);

    Tap(Key::Escape);

    EXPECT_TRUE(gui.PanelOpen());
}

TEST_F(LoginWithThePanel, TheEscAfterTheListClosesThePanel)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    ClickOnThePanel(ResolutionField);
    Tap(Key::Escape);

    Tap(Key::Escape);

    EXPECT_FALSE(gui.PanelOpen());
}

// The press that closes it does not open the Esc window again: the next Esc does, and its options open the panel.
TEST_F(LoginWithThePanel, TheEscThatClosesThePanelLeavesTheEscapeWindowClosed)
{
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    Tap(Key::Escape);
    ASSERT_FALSE(gui.PanelOpen());

    Tap(Key::Escape);
    ClickOn(EscapeOptionsButton());

    EXPECT_TRUE(gui.PanelOpen());
}

// Review Focus 5: the login never sent a C1 F3 30, and the panel sends nothing either, a game option changed or not.
TEST_F(LoginWithThePanel, ThePanelSendsNothingAtLogin)
{
    const std::size_t sent = socket.sent.size();
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    ASSERT_TRUE(gui.PanelOpen());

    ClickOnThePanel(JuegoTab);
    ClickOnThePanel(AutoAttackCheck);
    ClickOnThePanel(AceptarButton);

    ASSERT_FALSE(gui.PanelOpen());
    EXPECT_EQ(socket.sent.size(), sent);
}
// While the panel is open over the account window, what is typed does not reach its fields: the account typed then is
// not there once it closes, and the login does not go. (Tab is the panel's own, RmlUi's focus key.)
TEST_F(LoginWithThePanel, WhatIsTypedWithThePanelOpenDoesNotReachTheLogin)
{
    ASSERT_NO_FATAL_FAILURE(ReachTheLogin());
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    Type("user0001");
    Tap(Key::Escape);
    ASSERT_FALSE(gui.PanelOpen());
    FocusTheLogin();
    Tap(Key::Tab);
    Type("pass0002");

    Tap(Key::Enter);

    EXPECT_EQ(session.State(), Client::FrontEnd::SessionState::WaitingCredentials);
}

// The account window pressed while the panel is open, so that it has the focus: Enter is still the panel's.
TEST_F(LoginWithThePanel, EnterWithThePanelOpenDoesNotSendTheLogin)
{
    ASSERT_NO_FATAL_FAILURE(ReachTheLogin());
    TypeTheCredentials();
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    FocusTheLogin();
    ASSERT_TRUE(gui.PanelOpen());

    Tap(Key::Enter);

    EXPECT_EQ(session.State(), Client::FrontEnd::SessionState::WaitingCredentials);
}

// Closed, the account window has the keyboard again.
TEST_F(LoginWithThePanel, OnceThePanelClosesTheLoginTakesTheKeysAgain)
{
    ASSERT_NO_FATAL_FAILURE(ReachTheLogin());
    ASSERT_NO_FATAL_FAILURE(OpenThePanel());
    Tap(Key::Escape);
    ASSERT_FALSE(gui.PanelOpen());
    FocusTheLogin();

    TypeTheCredentials();
    Tap(Key::Enter);

    EXPECT_EQ(session.State(), Client::FrontEnd::SessionState::WaitingLoginResult);
}

TEST_F(LoginWithThePanel, EnterKeepsTheNewScreen)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Enter);

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.saves, NewScreenSaved());
}

// A press and its release inside one frame is still the Enter, as in the game (Q-C630).
TEST_F(LoginWithThePanel, AnEnterPressedAndReleasedInOneFrameKeepsTheNewScreen)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Send(*gui.host, input, {.kind = InputEvent::Kind::KeyDown, .key = Key::Enter});
    Send(*gui.host, input, {.kind = InputEvent::Kind::KeyUp, .key = Key::Enter});
    Step();

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.saves, NewScreenSaved());
}

// The account window had the keys: Enter is the question's.
TEST_F(LoginWithThePanel, TheEnterThatKeepsDoesNotSendTheLogin)
{
    ASSERT_NO_FATAL_FAILURE(ReachTheLogin());
    TypeTheCredentials();
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Enter);

    EXPECT_EQ(session.State(), Client::FrontEnd::SessionState::WaitingCredentials);
}

TEST_F(LoginWithThePanel, EscGoesBackToTheScreenBefore)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Escape);

    EXPECT_FALSE(gui.KeepScreenOpen());
    EXPECT_EQ(live.screens, WentBack());
    EXPECT_TRUE(live.saves.empty());
}

// The Esc is the question's: the Esc window does not open with it.
TEST_F(LoginWithThePanel, TheEscThatGoesBackLeavesTheEscapeWindowClosed)
{
    ASSERT_NO_FATAL_FAILURE(AcceptANewResolution());

    Tap(Key::Escape);
    ClickOn(EscapeOptionsButton());

    EXPECT_FALSE(gui.PanelOpen());
}
} // namespace
