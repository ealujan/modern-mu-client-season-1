#include "Core/PixelSize.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginDrawing.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/ServerListModel.h"
#include "FrontEnd/ServerListWindow.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/IClipboard.h"
#include "Protocol/Session/ServerList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/Credits.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Button.h"
#include "Ui/EditView.h"
#include "Ui/MenuBar.h"
#include "Ui/NewUi.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The login's windows fill views (front end Task 3): what each view holds at the point of the frame where its window is
// drawn, that the ported drawing from the views draws what the windows drew, that the password only ever shows as its
// asterisks, and that a window takes its rectangles from the zones its document gives it.
namespace
{
using Client::Core::PixelSize;
using Client::FrontEnd::CreditsWindow;
using Client::FrontEnd::EscapeWindow;
using Client::FrontEnd::LoginFocus;
using Client::FrontEnd::LoginRequest;
using Client::FrontEnd::LoginView;
using Client::FrontEnd::LoginWindow;
using Client::FrontEnd::ServerClick;
using Client::FrontEnd::ServerListWindow;
using Client::Input::InputState;
using Client::Render::Text::FontKind;
using Client::Tests::ClickAt;
using Client::Tests::MakeTextTable;
using Client::Tests::MoveMouse;
using Client::Tests::TypeText;
using Client::Ui::Rect;
using Client::Ui::WindowZones;

constexpr PixelSize Screen1024{1024, 768};
constexpr PixelSize Screen640{640, 480};

// The buffers of the lab's textures: the login's art, the list's and the buttons'.
Client::Ui::TextureSizes LabSizes()
{
    return Client::Tests::FakeTextureSizes(
        {{0x10, {64, 128}},   {0x11, {64, 128}},  {0x12, {256, 128}},  {0x13, {512, 256}},  {0x14, {256, 32}},
         {0xc, {128, 128}},   {0xd, {256, 128}},  {0xe, {256, 4}},     {0xf, {256, 128}},   {0x17, {4, 4}},
         {0x18, {512, 16}},   {0x19, {8, 4}},     {0x724, {64, 128}},  {0x725, {64, 128}},  {0x726, {64, 128}},
         {0x727, {512, 128}}, {0x728, {256, 32}}, {0x72a, {128, 128}}, {0x72b, {256, 128}}, {0x72c, {256, 64}},
         {0x72d, {8, 32}},    {0x72e, {8, 32}}});
}

// What a window draws into: a batch and the tests' ITextDrawer, with the DC the login's scene leaves.
struct Drawing
{
    Client::Render::SpriteBatch batch;
    Client::Tests::RecordingTextDrawer text{batch};
    FontKind dcFont = FontKind::Bold;
    Client::Render::Text::TextColors colors{};

    Drawing(PixelSize screen)
    {
        batch.Begin(screen);
    }
    Client::Ui::OldWindowDrawContext Context()
    {
        return Client::Ui::OldWindowDrawContext{
            .sprites = batch, .text = text, .dcFont = dcFont, .textColors = colors, .arrowHeld = false};
    }
};

LoginWindow OpenLogin(const Client::Tables::TextTable* texts, std::string_view title = "Servidor 1")
{
    LoginWindow login(LabSizes(), texts);
    login.Arm();
    login.SetTitle(std::string(title));
    login.Open();
    return login;
}

// A step with whatever is in `input`; the edges are consumed afterwards.
std::optional<LoginRequest> StepOnce(LoginWindow& login, InputState& input, PixelSize screen)
{
    std::optional<LoginRequest> request = login.Step(input, screen);
    input.ConsumeEdges();
    return request;
}

int MiddleX(const Rect& rect)
{
    return rect.x + rect.width / 2;
}

int MiddleY(const Rect& rect)
{
    return rect.y + rect.height / 2;
}

// Whether any string of the view holds `secret`.
bool AnyViewHolds(const Client::FrontEnd::ServerListView& view, std::string_view secret)
{
    const auto holds = [&](const std::string& text) { return text.find(secret) != std::string::npos; };
    return std::ranges::any_of(view.description, holds) || std::ranges::any_of(view.groupTwenty, holds) ||
           std::ranges::any_of(view.groups, [&](const auto& group) { return holds(group.label); }) ||
           std::ranges::any_of(view.servers, [&](const auto& server) { return holds(server.button.label); });
}

// Whether any text of `drawing` holds `secret`.
bool AnyTextHolds(const Drawing& drawing, std::string_view secret)
{
    return std::ranges::any_of(drawing.text.texts, [&](const Client::Tests::RecordedText& drawn)
                               { return drawn.text.find(secret) != std::string::npos; });
}

// Whether any string of the login's view holds `secret`.
bool ViewHolds(const LoginView& view, std::string_view secret)
{
    const auto holds = [&](const std::string& text) { return text.find(secret) != std::string::npos; };
    return holds(view.account.text) || holds(view.password.text) || holds(view.accountLabel) ||
           holds(view.passwordLabel) || holds(view.title) || holds(view.ok.label) || holds(view.cancel.label);
}

std::filesystem::path RecordedFile(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / name;
}

// Task 2's rand.txt: the cloth's rand() the last frame of each layer took in its draw, by "<layer> <w>x<h>".
std::map<std::string, int> RecordedDrawRands()
{
    std::map<std::string, int> drawn;
    for (const std::string& line : Client::Tests::ReadLines(RecordedFile("rand.txt")))
    {
        const std::size_t draw = line.rfind(" draw +");
        EXPECT_NE(draw, std::string::npos) << line;
        if (draw == std::string::npos)
            continue;
        const std::size_t step = line.find(" step +");
        drawn[line.substr(0, step)] = std::stoi(line.substr(draw + 7));
    }
    return drawn;
}

// The servers of the recorder's list: group 20 has one, at code 400.
std::vector<Client::Protocol::Session::ServerEntry> TheServers()
{
    return {{0, 10}, {20, 10}, {21, 100}, {22, 130}, {60, 50}, {400, 20}};
}

Client::Tables::TextTable ListTexts()
{
    return MakeTextTable({{1829, "Twenty"},
                          {560, "Full"},
                          {561, "Busy"},
                          {562, "Free"},
                          {565, "Uno"},
                          {566, ""},
                          {567, "Tres"},
                          {1717 + 16, "Una descripcion"}});
}
} // namespace

TEST(LoginViewsTest, TheViewsHoldWhatTheWindowsDraw)
{
    const Client::Tables::TextTable texts = MakeTextTable({{450, "Cuenta"}, {451, "Clave"}});
    for (const PixelSize screen : {Screen640, Screen1024})
    {
        LoginWindow login = OpenLogin(&texts);
        InputState input;
        MoveMouse(input, 0, 0);
        StepOnce(login, input, screen);
        Drawing drawing(screen);
        const LoginView view = login.View(drawing.Context(), screen);
        const Client::FrontEnd::LoginLayout layout = Client::FrontEnd::LayoutLogin(screen);
        EXPECT_EQ(view.left, layout.window.x);
        EXPECT_EQ(view.top, layout.window.y);
        EXPECT_EQ(view.focus, LoginFocus::Account);
        EXPECT_EQ(view.ok.frame, 0);
        EXPECT_EQ(view.ok.state, Client::Ui::ButtonState::Normal);
        EXPECT_EQ(view.accountLabel, "Cuenta");
        EXPECT_EQ(view.passwordLabel, "Clave");
        EXPECT_EQ(view.title, "Servidor 1");
        EXPECT_TRUE(view.password.masked);
        EXPECT_FALSE(view.account.masked);
    }
}

TEST(LoginViewsTest, TheOkButtonsFrameAndStateFollowTheMouse)
{
    LoginWindow login = OpenLogin(nullptr);
    const Rect ok = Client::FrontEnd::LayoutLogin(Screen1024).ok;
    InputState input;
    MoveMouse(input, MiddleX(ok), MiddleY(ok));
    StepOnce(login, input, Screen1024);
    Drawing drawing(Screen1024);
    EXPECT_EQ(login.View(drawing.Context(), Screen1024).ok.state, Client::Ui::ButtonState::Hover);
    EXPECT_EQ(login.View(drawing.Context(), Screen1024).ok.frame, 1);
    Client::Tests::PressLeft(input);
    StepOnce(login, input, Screen1024);
    EXPECT_EQ(login.View(drawing.Context(), Screen1024).ok.state, Client::Ui::ButtonState::Pressed);
    EXPECT_EQ(login.View(drawing.Context(), Screen1024).ok.frame, 2);
}

TEST(LoginViewsTest, TheServerListViewHoldsTheRowsAndTheLoadWidths)
{
    // The chosen group's slot has a description of its own (text 1717 + slot - 4).
    const Client::FrontEnd::ServerGroups groups = Client::FrontEnd::GroupServers(TheServers());
    const std::size_t descriptionText = 1717 + static_cast<std::size_t>(groups.groups[2].slot - 4);
    const Client::Tables::TextTable texts = MakeTextTable({{1829, "Twenty"},
                                                           {560, "Full"},
                                                           {561, "Busy"},
                                                           {562, "Free"},
                                                           {565, "Uno"},
                                                           {566, ""},
                                                           {567, "Tres"},
                                                           {descriptionText, "Una descripcion"}});
    ServerListWindow list(LabSizes(), &texts);
    list.Arm();
    list.Open(Client::FrontEnd::GroupServers(TheServers()));
    InputState input;
    const int description = Client::FrontEnd::DescriptionHeight(LabSizes()(Client::Render::TextureSlot{0x19}));
    const Client::FrontEnd::ServerListLayout layout = Client::FrontEnd::LayoutServerList(Screen1024, description, 0);
    ClickAt(input, MiddleX(layout.groupButtons[2]), MiddleY(layout.groupButtons[2]));
    list.Step(input, Screen1024);
    input.ConsumeEdges();

    const Client::FrontEnd::ServerListView view = list.View(Screen1024);
    const std::optional<std::size_t> chosen = list.Selected();
    ASSERT_TRUE(chosen.has_value());
    EXPECT_TRUE(view.descriptionShown);
    EXPECT_EQ(view.descriptionHeight, description);
    EXPECT_EQ(view.left, Client::FrontEnd::LayoutServerList(Screen1024, description, view.servers.size()).window.x);
    EXPECT_EQ(view.groups.size(), 4U);
    EXPECT_EQ(view.groups[*chosen].state, Client::Ui::ButtonState::CheckedHover);
    ASSERT_FALSE(view.servers.empty());
    for (std::size_t i = 0; i < view.servers.size(); ++i)
    {
        EXPECT_EQ(view.servers[i].row, static_cast<std::int32_t>(i));
    }
    // The bar of a server is 160 · load / 100 wide (0x640580): the chosen group's servers, in the list's order.
    ASSERT_LT(*chosen, groups.groups.size());
    ASSERT_EQ(view.servers.size(), groups.groups[*chosen].servers.size());
    for (const Client::FrontEnd::ServerButtonView& server : view.servers)
    {
        const int load = std::min<int>(groups.groups[*chosen].servers[static_cast<std::size_t>(server.row)].load, 100);
        EXPECT_EQ(server.loadWidth, 160 * load / 100);
    }
    EXPECT_EQ(view.description, (std::vector<std::string>{"Una descripcion"}));
    EXPECT_FALSE(view.frame.empty());
    EXPECT_EQ(view.frame.front().line, 0);
}

TEST(LoginViewsTest, TheCreditsViewHoldsTheNamesAndTheAlphas)
{
    const std::vector<Client::Tables::CreditEntry> table{{1, "Parte"}, {2, "Rol"},    {3, "Uno"}, {3, "Dos"},
                                                         {3, "Tres"},  {3, "Cuatro"}, {0, ""}};
    CreditsWindow credits(LabSizes(), table);
    credits.Arm();
    static_cast<void>(credits.Open());
    const Client::FrontEnd::CreditsView view = credits.View(Screen1024);
    EXPECT_EQ(view.title, "Parte");
    EXPECT_EQ(view.role, "Rol");
    ASSERT_EQ(view.names.size(), 4U);
    const std::vector<std::int32_t> columns{0, 0xa0, 0x140, 0x1e0};
    for (std::size_t i = 0; i < view.names.size(); ++i)
    {
        EXPECT_EQ(view.names[i].left, columns[i]);
        EXPECT_EQ(view.names[i].width, Screen1024.width / 4);
    }
    EXPECT_EQ(view.names[3].text, "Cuatro");
    EXPECT_EQ(view.barAlphas[0], credits.BarAlpha(0));
    EXPECT_EQ(view.illustrationAlpha, credits.IllustrationAlpha());
    EXPECT_EQ(view.illustration, credits.Illustration());
    const Client::FrontEnd::CreditsLayout layout = Client::FrontEnd::LayoutCredits(Screen1024);
    EXPECT_EQ(view.scaleX, layout.scaleX);
    EXPECT_EQ(view.decoLeft, layout.deco.x);
    EXPECT_EQ(view.decoTop, layout.deco.y);
}

TEST(LoginViewsTest, TheEscapeViewHoldsTheButtonsAndTheFrame)
{
    const Client::Tables::TextTable texts =
        MakeTextTable({{381, "Salir"}, {382, "Otro"}, {385, "Opciones"}, {388, "Cerrar"}});
    for (const Client::Ui::NewUiMode mode : {Client::Ui::NewUiMode::Login, Client::Ui::NewUiMode::Selection})
    {
        EscapeWindow escape(LabSizes(), &texts);
        escape.Arm(mode);
        escape.Open();
        const Client::FrontEnd::EscapeView view = escape.View(Screen1024);
        EXPECT_EQ(view.anotherServer, mode == Client::Ui::NewUiMode::Selection);
        EXPECT_EQ(view.buttons[0].label, "Salir");
        EXPECT_EQ(view.buttons[3].label, "Cerrar");
        EXPECT_EQ(view.buttons[1].state == Client::Ui::ButtonState::Disabled, mode == Client::Ui::NewUiMode::Login);
        EXPECT_GT(view.height, 0);
    }
}

TEST(LoginViewsTest, TheNoticeViewHoldsItsRowsAndKind)
{
    const Client::Tables::TextTable texts = MakeTextTable({{0x5c, "Un aviso"}});
    Client::Ui::NoticeWindow notice(LabSizes(), &texts);
    notice.Open(Client::Ui::ServerFullNotice);
    const Client::Ui::NoticeView view = notice.View(Screen1024);
    EXPECT_EQ(view.kind, Client::Ui::KindOf(Client::Ui::ServerFullNotice));
    const Client::Ui::NoticeLayout layout = Client::Ui::LayoutNotice(Screen1024);
    EXPECT_EQ(view.left, layout.box.x);
    EXPECT_EQ(view.top, layout.box.y);
    EXPECT_TRUE(view.code.empty());
}

TEST(LoginViewsTest, TheBarViewHoldsItsBox)
{
    Client::Ui::MenuBar bar(LabSizes());
    bar.Open();
    const Client::Ui::MenuBarView view = bar.View(Screen1024);
    const Client::Ui::MenuBarLayout layout = Client::Ui::LayoutMenuBar(Screen1024);
    EXPECT_EQ(view.left, layout.bar.x);
    EXPECT_EQ(view.top, layout.bar.y);
    EXPECT_EQ(view.width, layout.bar.width);
}

// What the windows of a login stage add to its draw's rand(): the stage's, less the texts stage's under it (the cloth's
// own two). The credits' stage holds the whole screen and draws no cloth, so its number stands as it is.
int WindowsShare(const std::map<std::string, int>& rands, std::string_view stage, PixelSize screen)
{
    const auto of = [&](std::string_view name)
    {
        const auto found = rands.find(std::format("{} {}x{}", name, screen.width, screen.height));
        EXPECT_NE(found, rands.end()) << name;
        return found == rands.end() ? 0 : found->second;
    };
    if (stage == "login-stage-credits")
        return of(stage);
    return of(stage) - of(stage == "login-stage-texts-without-text" ? stage : "login-stage-texts");
}

// The login's states of the recording, drawn by the window's draw, which is now its fill and LoginDrawing's drawing
// from the view: the same quads and the same batch after them, among them the caret's on phase and the scrolled long
// account that Task 2's fix round re-recorded. A window-level draw has no CrtRandom to take a number from, so it takes
// the number rand.txt records for the windows of a stage, which is 0 (the stage's draw less the texts' under it).
TEST(LoginViewsTest, TheSplitDrawsTheSameLogin)
{
    const Client::Tables::GameData data = Client::Tables::LoadGameData(Client::Tests::RepoDataDir()).Value();
    const std::vector<Client::Tests::RecordedCase> recorded =
        Client::Tests::ReadRecordedCases(RecordedFile("quads.txt"));
    const std::map<std::string, int> rands = RecordedDrawRands();
    std::size_t compared = 0;
    std::size_t stages = 0;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (const Client::Tests::FrontEndState& state : Client::Tests::FrontEndStates())
        {
            if (state.group != Client::Tests::FrontEndScreen::Login)
                continue;
            const auto found = std::ranges::find_if(recorded, [&](const Client::Tests::RecordedCase& one)
                                                    { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(found, recorded.end()) << state.name;
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const Client::Tests::RecordedCase drawn = Client::Tests::DrawnState(state, screen, data);
            Client::Tests::ExpectTheSameVertices(drawn.vertices, found->vertices);
            EXPECT_EQ(drawn.handOff, found->handOff);
            ++compared;
        }
        for (const auto& [key, draw] : rands)
        {
            if (!key.starts_with("login-stage-") || !key.ends_with(std::format(" {}x{}", screen.width, screen.height)))
                continue;
            const std::string stage = key.substr(0, key.find(' '));
            if (stage == "login-stage-texts" || stage == "login-stage-texts-without-text")
                continue;
            SCOPED_TRACE(key);
            // The windows' draws have no random source (no CrtRandom reaches them): the number they take is 0, and
            // that is what the recorded stage says they add.
            EXPECT_EQ(WindowsShare(rands, stage, screen), 0);
            ++stages;
        }
    }
    EXPECT_GT(compared, 20U);
    EXPECT_EQ(stages, 14U);
}

// The scene's own draw path (LoginScene::DrawTheWindows and DrawTheTexts, which fill the views and draw them with no
// Place of their own) against Task 2's recording: the login's layers and the pieces they flush (the stages' 46 new
// layers among them), their hand-offs, and the rand() of each frame's draw.
TEST(LoginViewsTest, TheScenesDrawPathLeavesTheRecordedLoginLayers)
{
    const std::vector<Client::Tests::RecordedCase> quads = Client::Tests::ReadRecordedCases(RecordedFile("quads.txt"));
    const std::vector<Client::Tests::RecordedCase> handOffs =
        Client::Tests::ReadRecordedCases(RecordedFile("handoff.txt"));
    const std::map<std::string, int> rands = RecordedDrawRands();
    std::size_t compared = 0;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const Client::Tests::SceneLayers drawn = Client::Tests::DrawnSceneLayers(screen);
        for (const Client::Tests::RecordedCase& layer : drawn.cases)
        {
            if (!layer.name.starts_with("login-"))
                continue;
            SCOPED_TRACE(std::format("{} on {} x {}", layer.name, screen.width, screen.height));
            const auto same = [&](const Client::Tests::RecordedCase& one)
            { return one.name == layer.name && one.screen == screen; };
            const auto quad = std::ranges::find_if(quads, same);
            const auto leaves = std::ranges::find_if(handOffs, same);
            ASSERT_NE(quad, quads.end());
            ASSERT_NE(leaves, handOffs.end());
            Client::Tests::ExpectTheSameVertices(layer.vertices, quad->vertices);
            EXPECT_EQ(layer.handOff, quad->handOff);
            EXPECT_EQ(layer.handOff, leaves->handOff);
            ++compared;
        }
        std::size_t counted = 0;
        for (const std::string& line : drawn.rands)
        {
            // "<layer> <w>x<h> step +A draw +B": the recorded draw count of the layer.
            const std::size_t draw = line.rfind(" draw +");
            ASSERT_NE(draw, std::string::npos) << line;
            const std::size_t step = line.find(" step +");
            const auto recorded = rands.find(line.substr(0, step));
            ASSERT_NE(recorded, rands.end()) << line;
            EXPECT_EQ(std::stoi(line.substr(draw + 7)), recorded->second) << line;
            ++counted;
        }
        EXPECT_EQ(counted, 23U);
    }
    // The first frames (two) and the nine login stages, with the pieces some of them flush, on both screens.
    EXPECT_GE(compared, 22U);
}

class PastedText final : public Client::Platform::IClipboard
{
public:
    explicit PastedText(std::string text) : m_text(std::move(text)) {}
    std::optional<std::string> ReadText() override
    {
        return m_text;
    }
    bool WriteText(std::string_view text) override
    {
        m_text = std::string(text);
        return true;
    }

private:
    std::string m_text;
};

// Ctrl+V with the clipboard's text.
void PasteInto(LoginWindow& login, InputState& input, Client::Platform::IClipboard& clipboard)
{
    Client::Tests::PressKey(input, Client::Input::Key::CtrlLeft);
    Client::Tests::TapKey(input, Client::Input::Key::V);
    Client::Tests::ReleaseKey(input, Client::Input::Key::CtrlLeft);
    login.Step(input, Screen1024, {}, &clipboard);
    input.ConsumeEdges();
}

// What every window of the login's frame shows with the letters of a password in the field: none holds them, in any
// string of its view or in the contracts' text. (The game's model has no login variable yet: its fields come with
// the documents of front end Task 4, which carry the same rule.)
void ExpectNoViewHolds(LoginWindow& login, std::string_view secret)
{
    const Client::Tables::TextTable listTexts = ListTexts();
    Drawing drawing(Screen1024);
    EXPECT_FALSE(ViewHolds(login.View(drawing.Context(), Screen1024), secret));
    ServerListWindow list(LabSizes(), &listTexts);
    list.Arm();
    list.Open(Client::FrontEnd::GroupServers(TheServers()));
    EXPECT_FALSE(AnyViewHolds(list.View(Screen1024), secret));
    const Client::Tables::TextTable noticeTexts = MakeTextTable({{0x5c, "Un aviso"}});
    Client::Ui::NoticeWindow notice(LabSizes(), &noticeTexts);
    notice.Open(Client::Ui::ServerFullNotice);
    const Client::Ui::NoticeView noticeView = notice.View(Screen1024);
    EXPECT_FALSE(std::ranges::any_of(noticeView.lines,
                                     [&](const std::string& line) { return line.find(secret) != std::string::npos; }));
    EXPECT_EQ(noticeView.code.find(secret), std::string::npos);
    EXPECT_EQ(noticeView.ok.label.find(secret), std::string::npos);
    EscapeWindow escape(LabSizes(), nullptr);
    escape.Arm(Client::Ui::NewUiMode::Login);
    escape.Open();
    for (const Client::Ui::ButtonView& button : escape.View(Screen1024).buttons)
        EXPECT_EQ(button.label.find(secret), std::string::npos);
    Client::Ui::MenuBar bar(LabSizes());
    bar.Open();
    const Client::Ui::MenuBarView barView = bar.View(Screen1024);
    EXPECT_EQ(barView.menu.label.find(secret), std::string::npos);
    EXPECT_EQ(barView.credit.label.find(secret), std::string::npos);
    const std::string contracts = [&]
    {
        std::ifstream file(Client::Tests::RepoDataDir().parent_path() / "Interface" / "contracts.md");
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }();
    EXPECT_FALSE(contracts.empty());
    EXPECT_EQ(contracts.find(secret), std::string::npos);
}

// Typed: the password reaches the view as one asterisk a letter, and no other view or text holds the letters.
TEST(LoginViewsTest, ThePasswordReachesTheViewAsAsterisksOnly)
{
    const Client::Tables::TextTable texts = MakeTextTable({{450, "Cuenta"}, {451, "Clave"}});
    LoginWindow login = OpenLogin(&texts);
    InputState input;
    TypeText(input, "cuenta01");
    StepOnce(login, input, Screen1024);
    Client::Tests::TapKey(input, Client::Input::Key::Tab);
    StepOnce(login, input, Screen1024);
    TypeText(input, "secreto");
    StepOnce(login, input, Screen1024);

    Drawing drawing(Screen1024);
    const LoginView view = login.View(drawing.Context(), Screen1024);
    EXPECT_EQ(view.password.text, "*******");
    EXPECT_FALSE(ViewHolds(view, "secreto"));
    // What the ported drawing shows of it is the same asterisks, and the account is typed as it is.
    Client::FrontEnd::DrawLoginWindow(view, login.AccountEdit(), login.PasswordEdit(), drawing.Context(), LabSizes(),
                                      Screen1024);
    EXPECT_FALSE(AnyTextHolds(drawing, "secreto"));
    EXPECT_TRUE(AnyTextHolds(drawing, "*******"));
    EXPECT_TRUE(AnyTextHolds(drawing, "cuenta01"));
    ExpectNoViewHolds(login, "secreto");
}

// Pasted: Ctrl+V into the password field shows the same way.
TEST(LoginViewsTest, APastedPasswordReachesTheViewAsAsterisksOnly)
{
    LoginWindow login = OpenLogin(nullptr);
    InputState input;
    TypeText(input, "cuenta01");
    StepOnce(login, input, Screen1024);
    Client::Tests::TapKey(input, Client::Input::Key::Tab);
    StepOnce(login, input, Screen1024);
    PastedText clipboard("secreto");
    PasteInto(login, input, clipboard);
    ASSERT_EQ(login.Password().Size(), 7U);

    Drawing drawing(Screen1024);
    const LoginView view = login.View(drawing.Context(), Screen1024);
    EXPECT_EQ(view.password.text, "*******");
    EXPECT_FALSE(ViewHolds(view, "secreto"));
    Client::FrontEnd::DrawLoginWindow(view, login.AccountEdit(), login.PasswordEdit(), drawing.Context(), LabSizes(),
                                      Screen1024);
    EXPECT_FALSE(AnyTextHolds(drawing, "secreto"));
    EXPECT_TRUE(AnyTextHolds(drawing, "*******"));
    ExpectNoViewHolds(login, "secreto");
}

// Cancelled: Esc clears the field, and the view has nothing of it.
TEST(LoginViewsTest, ACancelledPasswordLeavesNoLettersInTheView)
{
    LoginWindow login = OpenLogin(nullptr);
    InputState input;
    TypeText(input, "cuenta01");
    StepOnce(login, input, Screen1024);
    Client::Tests::TapKey(input, Client::Input::Key::Tab);
    StepOnce(login, input, Screen1024);
    TypeText(input, "secreto");
    StepOnce(login, input, Screen1024);
    Client::Tests::TapKey(input, Client::Input::Key::Escape);
    const std::optional<LoginRequest> request = StepOnce(login, input, Screen1024);
    ASSERT_TRUE(request.has_value());
    EXPECT_EQ(request->kind, LoginRequest::Kind::Cancel);
    Drawing drawing(Screen1024);
    EXPECT_FALSE(ViewHolds(login.View(drawing.Context(), Screen1024), "secreto"));
    ExpectNoViewHolds(login, "secreto");
}

// Text.bmd's texts and the table of the credits are Windows-1252: an "ñ" is 0xf1 and an "á" 0xe1.
TEST(LoginViewsTest, TextsComeComposedInUtf8)
{
    const std::string account = "Cuenta \xf1\xe1";
    const std::string password = "Contrase\xf1"
                                 "a";
    const std::string title = "Servidor \xe1";
    const Client::Tables::TextTable texts = MakeTextTable({{450, account}, {451, password}});
    LoginWindow login = OpenLogin(&texts, title);
    Drawing drawing(Screen1024);
    const LoginView view = login.View(drawing.Context(), Screen1024);
    EXPECT_EQ(view.accountLabel, "Cuenta \xc3\xb1\xc3\xa1");
    EXPECT_EQ(view.passwordLabel, "Contrase\xc3\xb1"
                                  "a");
    EXPECT_EQ(view.title, "Servidor \xc3\xa1");
    // The ported drawing gives the game its bytes back.
    Client::FrontEnd::DrawLoginWindow(view, login.AccountEdit(), login.PasswordEdit(), drawing.Context(), LabSizes(),
                                      Screen1024);
    EXPECT_TRUE(std::ranges::any_of(drawing.text.texts, [&](const auto& drawn) { return drawn.text == account; }));
    EXPECT_TRUE(std::ranges::any_of(drawing.text.texts, [&](const auto& drawn) { return drawn.text == title; }));

    // A group's name, in the server list.
    const Client::Tables::TextTable listTexts = MakeTextTable({{1829, "Grupo \xe1"}, {562, "Libre"}});
    ServerListWindow list(LabSizes(), &listTexts);
    list.Arm();
    list.Open(Client::FrontEnd::GroupServers(TheServers()));
    EXPECT_EQ(list.View(Screen1024).groups[0].label, "Grupo \xc3\xa1");

    // A name of the credits.
    const std::vector<Client::Tables::CreditEntry> table{{1, "Dise\xf1o"}, {3, "Mu\xf1oz"}, {0, ""}};
    CreditsWindow credits(LabSizes(), table);
    credits.Arm();
    static_cast<void>(credits.Open());
    const Client::FrontEnd::CreditsView creditsView = credits.View(Screen1024);
    EXPECT_EQ(creditsView.title, "Dise\xc3\xb1o");
    ASSERT_EQ(creditsView.names.size(), 1U);
    EXPECT_EQ(creditsView.names[0].text, "Mu\xc3\xb1oz");
}

// Group 20's three texts take the colour of the last label drawn (Q-C83): the last server button's, whatever state it
// is in, or white up to the first label.
TEST(LoginViewsTest, TheLastLabelsColourReachesGroupTwenty)
{
    const Client::Tables::TextTable texts = ListTexts();
    ServerListWindow list(LabSizes(), &texts);
    list.Arm();
    list.Open(Client::FrontEnd::GroupServers(TheServers()));
    InputState input;
    const int description = Client::FrontEnd::DescriptionHeight(LabSizes()(Client::Render::TextureSlot{0x19}));
    const Client::FrontEnd::ServerListLayout first = Client::FrontEnd::LayoutServerList(Screen1024, description, 0);
    ClickAt(input, MiddleX(first.groupButtons[0]), MiddleY(first.groupButtons[0]));
    list.Step(input, Screen1024);
    input.ConsumeEdges();

    const Client::FrontEnd::ServerListView resting = list.View(Screen1024);
    ASSERT_EQ(resting.servers.size(), 1U);
    ASSERT_EQ(resting.groupTwenty.size(), 3U);
    EXPECT_EQ(resting.groupTwenty[0], "Uno");
    EXPECT_EQ(resting.groupTwenty[1], "");
    EXPECT_EQ(resting.groupTwenty[2], "Tres");
    const auto colours = [&](const Client::FrontEnd::ServerButtonView& server)
    { return server.nonPvp ? Client::FrontEnd::ServerNonPvpColors : Client::FrontEnd::ServerColors; };
    EXPECT_EQ(resting.groupTwentyColor, colours(resting.servers.back()).Of(Client::Ui::ButtonState::Normal));

    const Client::FrontEnd::ServerListLayout laid = Client::FrontEnd::LayoutServerList(Screen1024, description, 1);
    MoveMouse(input, MiddleX(laid.serverButtons[0]), MiddleY(laid.serverButtons[0]));
    list.Step(input, Screen1024);
    input.ConsumeEdges();
    const Client::FrontEnd::ServerListView hovered = list.View(Screen1024);
    EXPECT_EQ(hovered.servers.back().button.state, Client::Ui::ButtonState::Hover);
    EXPECT_EQ(hovered.groupTwentyColor, colours(hovered.servers.back()).Of(Client::Ui::ButtonState::Hover));
}

TEST(LoginViewsTest, TheFillsKeepTheirWrites)
{
    const Client::Tables::TextTable texts = MakeTextTable({{450, "Cuenta"}});
    LoginWindow login = OpenLogin(&texts);
    Drawing drawing(Screen1024);
    drawing.colors = Client::Render::Text::TextColors{.text = Client::Render::PackedColor{0xff112233}};
    const std::int32_t accountDraws = login.AccountEdit().draws;
    const std::int32_t passwordDraws = login.PasswordEdit().draws;
    static_cast<void>(login.View(drawing.Context(), Screen1024));
    // The labels leave the DC at 0x5763560 with the colors in white and 0 (0x641a7a..0x641a9b).
    EXPECT_EQ(drawing.dcFont, FontKind::OtherFace12);
    EXPECT_EQ(drawing.colors.text, Client::Render::PackedColor{0xffffffff});
    EXPECT_EQ(drawing.colors.background, Client::Render::PackedColor{});
    // Both EDITs counted a draw, the one without the focus too (the caret blinks on the one that has it).
    EXPECT_EQ(login.AccountEdit().draws, accountDraws + 1);
    EXPECT_EQ(login.PasswordEdit().draws, passwordDraws + 1);

    const std::vector<Client::Tables::CreditEntry> table{{1, "Parte"}, {0, ""}};
    CreditsWindow credits(LabSizes(), table);
    credits.Arm();
    static_cast<void>(credits.Open());
    static_cast<void>(credits.View(Screen1024));
    EXPECT_EQ(credits.CloseButton().Area(), Client::FrontEnd::LayoutCredits(Screen1024).close);
}

// A document that moves the OK 40 pixels to the right: the press there sends, the one at the old place does not.
TEST(LoginViewsTest, AZoneMovesItsRectangle)
{
    const Client::FrontEnd::LoginLayout original = Client::FrontEnd::LayoutLogin(Screen1024);
    Rect moved = original.ok;
    moved.x += 40;
    const WindowZones zones = [moved](std::string_view zone, int /*index*/) -> std::optional<Rect>
    { return zone == "ok" ? std::optional<Rect>(moved) : std::nullopt; };

    const auto pressAt = [&](const Rect& where)
    {
        LoginWindow login = OpenLogin(nullptr);
        login.SetZones(zones);
        InputState input;
        TypeText(input, "cuenta01");
        StepOnce(login, input, Screen1024);
        Client::Tests::TapKey(input, Client::Input::Key::Tab);
        StepOnce(login, input, Screen1024);
        TypeText(input, "clave002");
        StepOnce(login, input, Screen1024);
        ClickAt(input, MiddleX(where), MiddleY(where));
        return StepOnce(login, input, Screen1024);
    };
    const std::optional<LoginRequest> atTheNewPlace = pressAt(moved);
    ASSERT_TRUE(atTheNewPlace.has_value());
    EXPECT_EQ(atTheNewPlace->kind, LoginRequest::Kind::Submit);
    EXPECT_FALSE(pressAt(original.ok).has_value());

    // Bounds follows `window`.
    Rect window = original.window;
    window.x += 7;
    LoginWindow login = OpenLogin(nullptr);
    login.SetZones([window](std::string_view zone, int /*index*/) -> std::optional<Rect>
                   { return zone == "window" ? std::optional<Rect>(window) : std::nullopt; });
    EXPECT_EQ(login.Bounds(Screen1024), window);
}

TEST(LoginViewsTest, AMissingZoneKeepsTheOriginalBox)
{
    const Client::FrontEnd::LoginLayout original = Client::FrontEnd::LayoutLogin(Screen1024);
    const std::vector<WindowZones> without{
        WindowZones{}, WindowZones([](std::string_view, int) -> std::optional<Rect> { return std::nullopt; })};
    for (const WindowZones& zones : without)
    {
        LoginWindow login = OpenLogin(nullptr);
        login.SetZones(zones);
        EXPECT_EQ(login.Bounds(Screen1024), original.window);
        InputState input;
        TypeText(input, "cuenta01");
        StepOnce(login, input, Screen1024);
        Client::Tests::TapKey(input, Client::Input::Key::Tab);
        StepOnce(login, input, Screen1024);
        TypeText(input, "clave002");
        StepOnce(login, input, Screen1024);
        ClickAt(input, MiddleX(original.ok), MiddleY(original.ok));
        const std::optional<LoginRequest> request = StepOnce(login, input, Screen1024);
        ASSERT_TRUE(request.has_value());
        EXPECT_EQ(request->kind, LoginRequest::Kind::Submit);
    }
}

TEST(LoginViewsTest, TheOtherWindowsReadTheirZonesToo)
{
    // The bar's credits button, 30 pixels to the left.
    Client::Ui::MenuBar bar(LabSizes());
    bar.Open();
    Rect credit = Client::Ui::LayoutMenuBar(Screen1024).credit;
    const Rect oldCredit = credit;
    credit.x -= 30;
    bar.SetZones([credit](std::string_view zone, int) -> std::optional<Rect>
                 { return zone == "credit" ? std::optional<Rect>(credit) : std::nullopt; });
    InputState input;
    ClickAt(input, MiddleX(oldCredit), MiddleY(oldCredit));
    EXPECT_FALSE(bar.Step(input, Screen1024).has_value());
    input.ConsumeEdges();
    ClickAt(input, MiddleX(credit), MiddleY(credit));
    const std::optional<Client::Ui::MenuBarClick> click = bar.Step(input, Screen1024);
    ASSERT_TRUE(click.has_value());
    EXPECT_EQ(*click, Client::Ui::MenuBarClick::Credit);

    // The credits' close button.
    const std::vector<Client::Tables::CreditEntry> table{{1, "Parte"}, {2, "Rol"}, {3, "Uno"}, {0, ""}};
    CreditsWindow credits(LabSizes(), table);
    credits.Arm();
    static_cast<void>(credits.Open());
    Rect close = Client::FrontEnd::LayoutCredits(Screen1024).close;
    close.y += 100;
    credits.SetZones([close](std::string_view zone, int) -> std::optional<Rect>
                     { return zone == "close" ? std::optional<Rect>(close) : std::nullopt; });
    InputState closing;
    ClickAt(closing, MiddleX(close), MiddleY(close));
    EXPECT_EQ(credits.Step(closing, Screen1024, 40.0).closes, 1);
}
