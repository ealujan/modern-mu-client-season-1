#include "Gui/LoginWindows.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/ServerListModel.h"
#include "FrontEnd/ServerListWindow.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextStyle.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingTextDrawer.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"
#include "support/UiInput.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiModel.h"
#include "Input/Key.h"
#include "Platform/IClipboard.h"
#include "support/BarArt.h"
#include "support/CodedLetters.h"
#include "Protocol/Session/ServerList.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/WindowZones.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <memory>

// season1's login documents (front end Task 4): they draw each window as the ported drawing did (the recorded quads,
// data/front-end/quads.txt), their zones are the original's boxes, a skin without a zone keeps the original's box, and
// the password never reaches them.
namespace Client::GameGui
{
namespace
{
using Core::PixelSize;
using Render::Canvas;
using Render::CanvasTransform;
using Render::ScreenLayout;

constexpr std::array<PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

// The windows' canvas (the scene's, grown) and the credits' (the center's), whose areas they lay out on.
CanvasTransform WindowsOn(PixelSize screen)
{
    return ScreenLayout::For(screen).Grown(Canvas::Scene);
}

CanvasTransform CreditsOn(PixelSize screen)
{
    return ScreenLayout::For(screen).Grown(Canvas::Center);
}

// The buffers of the art the windows lay out with: the login's, the list's and the buttons'.
Ui::TextureSizes Sizes()
{
    return Tests::FakeTextureSizes({{0x10, {64, 128}},  {0x11, {64, 128}},   {0x12, {256, 128}},  {0x13, {512, 256}},
                                    {0x14, {256, 32}},  {0xc, {128, 128}},   {0xd, {256, 128}},   {0xe, {256, 4}},
                                    {0xf, {256, 128}},  {0x17, {4, 4}},      {0x18, {512, 16}},   {0x19, {8, 4}},
                                    {0x724, {64, 128}}, {0x725, {64, 128}},  {0x726, {64, 128}},  {0x727, {512, 128}},
                                    {0x728, {256, 32}}, {0x72a, {128, 128}}, {0x72b, {256, 128}}, {0x72c, {256, 64}},
                                    {0x72d, {8, 32}},   {0x72e, {8, 32}}});
}

constexpr int EscapeLineHeight = 16;

// A view with only its place: the other fields stay as a new window has them.
template <typename View> View ViewAt(int left, int top)
{
    View view{};
    view.left = left;
    view.top = top;
    return view;
}

std::vector<Protocol::Session::ServerEntry> TheServers()
{
    std::vector<Protocol::Session::ServerEntry> servers{{0, 10}, {20, 10}, {21, 100}, {22, 130}, {60, 50}};
    for (std::uint16_t code = 40; code < 52; ++code)
        servers.push_back({code, static_cast<std::uint8_t>(code * 3)});
    return servers;
}

class Season1LoginTest : public ::testing::Test
{
protected:
    void Open(PixelSize screen)
    {
        m_windows.reset(); // before the host they close in
        m_documents.emplace(screen);
        m_windows = m_documents->OpenWindows<LoginWindows>();
        ASSERT_NE(m_windows, nullptr);
    }

    static void ExpectRect(const std::optional<Ui::Rect>& zone, const Ui::Rect& original, std::string_view what)
    {
        ASSERT_TRUE(zone.has_value()) << what;
        EXPECT_EQ(*zone, original) << what << ": (" << zone->x << ", " << zone->y << ", " << zone->width << ", "
                                   << zone->height << ") against (" << original.x << ", " << original.y << ", "
                                   << original.width << ", " << original.height << ")";
    }

    // Every zone the windows have, at `screen`, against the original's box.
    void ExpectTheZonesOn(PixelSize screen)
    {
        const CanvasTransform windows = WindowsOn(screen);
        const PixelSize area = windows.area;
        SCOPED_TRACE(std::format("{} x {}, area {} x {}", screen.width, screen.height, area.width, area.height));

        const FrontEnd::LoginLayout login = FrontEnd::LayoutLogin(area);
        m_windows->login->Show(ViewAt<FrontEnd::LoginView>(login.window.x, login.window.y), windows);
        const Ui::WindowZones loginZones = m_windows->login->Zones();
        ExpectRect(loginZones("window", -1), login.window, "login window");
        ExpectRect(loginZones("account", -1), login.account, "login account");
        ExpectRect(loginZones("password", -1), login.password, "login password");
        ExpectRect(loginZones("ok", -1), login.ok, "login ok");
        ExpectRect(loginZones("cancel", -1), login.cancel, "login cancel");

        const Ui::MenuBarLayout bar = Ui::LayoutMenuBar(area);
        Ui::MenuBarView barView = ViewAt<Ui::MenuBarView>(bar.bar.x, bar.bar.y);
        barView.width = bar.bar.width;
        m_windows->bar->Show(barView, windows);
        const Ui::WindowZones barZones = m_windows->bar->Zones();
        ExpectRect(barZones("bar", -1), bar.bar, "bar");
        ExpectRect(barZones("menu", -1), bar.menu, "bar menu");
        ExpectRect(barZones("credit", -1), bar.credit, "bar credit");

        const CanvasTransform center = CreditsOn(screen);
        const FrontEnd::CreditsLayout credits = FrontEnd::LayoutCredits(center.area);
        FrontEnd::CreditsView creditsView;
        creditsView.scaleX = credits.scaleX;
        creditsView.scaleY = credits.scaleY;
        creditsView.decoLeft = credits.deco.x;
        creditsView.decoTop = credits.deco.y;
        m_windows->credits->Show(creditsView, center);
        ExpectRect(m_windows->credits->Zones()("close", -1), credits.close, "credits close");

        for (const int lines : {6, 10})
        {
            const FrontEnd::EscapeWindowLayout escape = FrontEnd::LayoutEscapeWindow(area, lines, EscapeLineHeight);
            FrontEnd::EscapeView escapeView = ViewAt<FrontEnd::EscapeView>(escape.frame.x, escape.frame.y);
            escapeView.height = escape.frame.height;
            escapeView.anotherServer = true;
            m_windows->menu->Show(escapeView, windows);
            const Ui::WindowZones zones = m_windows->menu->Zones();
            ExpectRect(zones("frame", -1), escape.frame, std::format("escape frame with {} lines", lines));
            for (int button = 0; button < 4; ++button)
                ExpectRect(zones("button", button), escape.buttons[static_cast<std::size_t>(button)],
                           std::format("escape button {} with {} lines", button, lines));
        }

        const Ui::NoticeLayout notice = Ui::LayoutNotice(area);
        for (const Ui::NoticeKind kind :
             {Ui::NoticeKind::NoButton, Ui::NoticeKind::Ok, Ui::NoticeKind::OkCancel, Ui::NoticeKind::Code})
        {
            const Ui::NoticeControls controls = Ui::NoticeControlsOf(kind, notice.box);
            Ui::NoticeView noticeView = ViewAt<Ui::NoticeView>(notice.box.x, notice.box.y);
            noticeView.kind = kind;
            m_windows->notice->Show(noticeView, windows);
            const Ui::WindowZones zones = m_windows->notice->Zones();
            const std::string what = std::format("notice kind {}", static_cast<int>(kind));
            ExpectRect(zones("box", -1), controls.box, what + " box");
            EXPECT_EQ(zones("ok", -1).has_value(), controls.ok.has_value()) << what;
            if (controls.ok)
                ExpectRect(zones("ok", -1), *controls.ok, what + " ok");
            EXPECT_EQ(zones("cancel", -1).has_value(), controls.cancel.has_value()) << what;
            if (controls.cancel)
                ExpectRect(zones("cancel", -1), *controls.cancel, what + " cancel");
            EXPECT_EQ(zones("code", -1).has_value(), controls.codeBox.has_value()) << what;
            if (controls.codeBox)
                ExpectRect(zones("code", -1), *controls.codeBox, what + " code");
        }
    }

    // The server list with `choose`'s group chosen, shown, against LayoutServerList for its servers.
    void ExpectTheServerListOn(PixelSize screen, std::size_t choose, std::size_t serverCount)
    {
        const CanvasTransform windows = WindowsOn(screen);
        const PixelSize area = windows.area;
        SCOPED_TRACE(
            std::format("{} x {}, group {} with {} servers", screen.width, screen.height, choose, serverCount));
        FrontEnd::ServerListWindow list(Sizes(), nullptr);
        list.Arm();
        const std::vector<Protocol::Session::ServerEntry> servers = TheServers();
        list.Open(FrontEnd::GroupServers(servers));
        const int description = FrontEnd::DescriptionHeight(Sizes()(Render::TextureSlot{0x19}));
        const FrontEnd::ServerListLayout first = FrontEnd::LayoutServerList(area, description, 0);
        Input::InputState input;
        const Ui::Rect& button = first.groupButtons[choose];
        Tests::ClickAt(input, button.x + button.width / 2, button.y + button.height / 2);
        list.Step(input, area);
        input.ConsumeEdges();

        const FrontEnd::ServerListView view = list.View(area);
        ASSERT_EQ(view.servers.size(), serverCount);
        m_windows->servers->Show(view, windows);
        const FrontEnd::ServerListLayout layout = FrontEnd::LayoutServerList(area, description, serverCount);
        const Ui::WindowZones zones = m_windows->servers->Zones();
        ExpectRect(zones("window", -1), layout.window, "list window");
        // Without Text.bmd's descriptions the window shows none, and its document hides the box.
        EXPECT_EQ(zones("description", -1).has_value(), view.descriptionShown);
        if (view.descriptionShown)
            ExpectRect(zones("description", -1), layout.description, "list description");
        for (std::size_t group = 0; group < view.groups.size(); ++group)
            ExpectRect(zones("group", static_cast<int>(group)), layout.groupButtons[group],
                       std::format("group button {}", group));
        for (std::size_t server = 0; server < serverCount; ++server)
            ExpectRect(zones("server", static_cast<int>(server)), layout.serverButtons[server],
                       std::format("server button {}", server));
    }

    // The windows close in the host: they go first.
    std::optional<Tests::SkinDocuments> m_documents;
    std::unique_ptr<LoginWindows> m_windows;

    void TearDown() override
    {
        m_windows.reset();
    }
};

// The zones of the seven documents are the original's boxes, at both sizes, after a resize and with the interface at
// 150 percent (what the documents lay out on follows the area).
TEST_F(Season1LoginTest, TheDocumentsZonesAreTheOriginalBoxes)
{
    for (const PixelSize screen : Screens)
    {
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        ExpectTheZonesOn(screen);
        ExpectTheServerListOn(screen, 0, 1);
        ExpectTheServerListOn(screen, 2, 3);
        ExpectTheServerListOn(screen, 1, 12);
    }
}

TEST_F(Season1LoginTest, TheZonesFollowAResize)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    ExpectTheZonesOn({1024, 768});
    m_documents->host->Resize({1600, 900});
    ExpectTheZonesOn({1600, 900});
}

TEST_F(Season1LoginTest, TheZonesFollowTheInterfaceSize)
{
    const Tests::ScopedInterfaceScale bigger(150);
    for (const PixelSize screen : Screens)
    {
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        ExpectTheZonesOn(screen);
    }
}

// A document with no zone for a part leaves its window's original box, and so does a document that was never shown
// (a window opened without a draw, F20): the zones answer nothing and the window takes the layout's own.
TEST_F(Season1LoginTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    const CanvasTransform windows = WindowsOn({1024, 768});
    const Ui::Rect original = FrontEnd::LayoutLogin(windows.area).window;
    const auto openedLogin = []
    {
        FrontEnd::LoginWindow login(Sizes(), nullptr);
        login.Arm();
        login.Open();
        return login;
    };

    // Never shown: no answer, the original's box.
    EXPECT_FALSE(m_windows->login->Zones()("window", -1).has_value());
    FrontEnd::LoginWindow neverShown = openedLogin();
    neverShown.SetZones(m_windows->login->Zones());
    EXPECT_EQ(neverShown.Bounds(windows.area), original);

    // Shown elsewhere: the document's box, and a zone the document does not have answers nothing.
    m_windows->login->Show(ViewAt<FrontEnd::LoginView>(100, 100), windows);
    EXPECT_FALSE(m_windows->login->Zones()("nothing", -1).has_value());
    FrontEnd::LoginWindow moved = openedLogin();
    moved.SetZones(m_windows->login->Zones());
    // Drawn once since it opened: only then does it read the document (F20).
    {
        Render::SpriteBatch batch;
        batch.Begin(windows.area);
        Tests::RecordingTextDrawer text{batch};
        Render::Text::TextColors colors{};
        Render::Text::FontKind font = Render::Text::FontKind::Bold;
        static_cast<void>(moved.View(
            Ui::OldWindowDrawContext{.screen = batch.Screen(), .measure = text, .dcFont = font, .textColors = colors},
            windows.area));
    }
    EXPECT_EQ(moved.Bounds(windows.area).x, 100);

    // A skin that gives none: the original's box.
    FrontEnd::LoginWindow bare = openedLogin();
    bare.SetZones([](std::string_view, int) { return std::optional<Ui::Rect>{}; });
    EXPECT_EQ(bare.Bounds(windows.area), original);
}

// A window's boxes are sized by the game: the documents are loaded before it gives them, and no zone is warned about.
TEST_F(Season1LoginTest, NothingIsLoggedOpeningAndDrawingTheDocuments)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    m_documents->host->Update();

    ExpectTheZonesOn({1024, 768});
    const CanvasTransform on = WindowsOn({1024, 768});
    Render::GuiDrawList list;
    m_windows->login->Draw(on, list);
    m_windows->bar->Draw(on, list);
    m_windows->menu->Draw(on, list);
    m_windows->notice->Draw(on, list);

    Tests::ExpectNoWarning(m_documents->sink);
    m_windows.reset(); // Before the list they drew into goes.
}

// Call 3 of the plan: before a window's first draw after EACH opening, its zones are the original's box. A document
// that was shown before holds the last layout of an earlier opening (another kind of notice, another screen), which a
// window reopened in a step, with no draw in between, must not read.
TEST_F(Season1LoginTest, AWindowOpenedWithoutADrawUsesItsOriginalBox)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    const CanvasTransform windows = WindowsOn({1024, 768});
    const PixelSize area = windows.area;

    // A notice with two buttons was drawn; a notice with one opens and takes its first press at the OK it lays out.
    Ui::NoticeWindow notice(Sizes(), nullptr);
    notice.SetZones(m_windows->notice->Zones());
    notice.Open(Ui::ConfirmDeletionNotice);
    m_windows->notice->Show(notice.View(area), windows);
    notice.Close();
    notice.Open(Ui::ServerFullNotice);
    const Ui::NoticeLayout layout = Ui::LayoutNotice(area);
    const std::optional<Ui::Rect> ok = Ui::NoticeControlsOf(Ui::NoticeKind::Ok, layout.box).ok;
    ASSERT_TRUE(ok.has_value());
    Input::InputState input;
    Tests::ClickAt(input, ok->x + ok->width / 2, ok->y + ok->height / 2);
    EXPECT_EQ(notice.Step(input, area), std::optional<Ui::NoticeId>{Ui::ServerFullNotice});

    // The account window was drawn on one screen and opens on another with no draw between: its original box there.
    FrontEnd::LoginWindow login(Sizes(), nullptr);
    login.SetZones(m_windows->login->Zones());
    login.Arm();
    login.Open();
    Render::SpriteBatch sprites;
    Tests::RecordingTextDrawer text(sprites);
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext context{
        .screen = sprites.Screen(), .measure = text, .dcFont = font, .textColors = colors};
    m_windows->login->Show(login.View(context, area), windows);
    login.Close();
    login.Open();
    const CanvasTransform bigger = WindowsOn({1920, 1080});
    EXPECT_EQ(login.Bounds(bigger.area), FrontEnd::LayoutLogin(bigger.area).window);
    // After its first draw it reads the document again.
    m_windows->login->Show(login.View(context, bigger.area), bigger);
    EXPECT_EQ(login.Bounds(bigger.area), *m_windows->login->Zones()("window", -1));
}

namespace
{
class PastedText final : public Platform::IClipboard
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
} // namespace

// The password the window holds reaches the documents as asterisks only: no field of the login's model, no line of the
// log and no text the documents draw holds it, typed, pasted or cancelled. The elements read the model's fields and
// draw what the list holds, so those are the two places a letter could reach them from.
class ThePasswordTest : public Season1LoginTest
{
protected:
    enum class How : std::uint8_t
    {
        Typed,
        Pasted,
        Cancelled
    };

    // `secret` put in the password field as `how` says, the window shown and drawn; what the model holds, the texts
    // the list draws and what the log says, none with the secret. Returns the stars the model shows.
    std::string ShownAfter(How how, std::string_view secret)
    {
        Open({1024, 768});
        EXPECT_FALSE(HasFatalFailure());
        const CanvasTransform windows = WindowsOn({1024, 768});
        FrontEnd::LoginWindow login(Sizes(), nullptr);
        login.Arm();
        login.Open();
        Input::InputState input;
        Tests::TypeText(input, "cuenta01");
        login.Step(input, windows.area);
        input.ConsumeEdges();
        Tests::TapKey(input, Input::Key::Tab);
        login.Step(input, windows.area);
        input.ConsumeEdges();
        if (how == How::Pasted)
        {
            PastedText clipboard{std::string(secret)};
            Tests::PressKey(input, Input::Key::CtrlLeft);
            Tests::TapKey(input, Input::Key::V);
            Tests::ReleaseKey(input, Input::Key::CtrlLeft);
            login.Step(input, windows.area, {}, &clipboard);
        }
        else
        {
            Tests::TypeText(input, std::string(secret));
            login.Step(input, windows.area);
        }
        input.ConsumeEdges();
        if (how == How::Cancelled)
        {
            Tests::TapKey(input, Input::Key::Escape);
            const std::optional<FrontEnd::LoginRequest> request = login.Step(input, windows.area);
            EXPECT_TRUE(request.has_value() && request->kind == FrontEnd::LoginRequest::Kind::Cancel);
            input.ConsumeEdges();
        }

        Render::SpriteBatch sprites;
        Tests::RecordingTextDrawer text(sprites);
        Render::Text::FontKind font = Render::Text::FontKind::Normal;
        Render::Text::TextColors colors{};
        const FrontEnd::LoginView view = login.View(
            Ui::OldWindowDrawContext{.screen = sprites.Screen(), .measure = text, .dcFont = font, .textColors = colors},
            windows.area);
        m_windows->login->Show(view, windows);
        m_documents->list.ClearCommands();
        m_windows->login->Draw(windows, m_documents->list);

        std::string stars;
        for (const Gui::GuiBinding& binding : m_windows->login->Model().Bindings())
        {
            if (std::string* const* shown = std::get_if<std::string*>(&binding.pointer))
            {
                EXPECT_EQ((*shown)->find(secret), std::string::npos) << binding.field;
                if (!(*shown)->empty() && (*shown)->find_first_not_of('*') == std::string::npos)
                    stars = **shown;
            }
            if (std::vector<std::string>* const* lines = std::get_if<std::vector<std::string>*>(&binding.pointer))
            {
                for (const std::string& line : **lines)
                    EXPECT_EQ(line.find(secret), std::string::npos) << binding.field;
            }
        }
        // The letters of every text the documents drew, as a test decodes them.
        std::vector<std::string> drawn;
        for (const Render::GuiDrawCommand& command : m_documents->list.Commands())
        {
            if (!command.texture || !Tests::IsGuiText(*command.texture))
                continue;
            const std::optional<Data::Textures::LoadedTexture> found = m_documents->store.Find(*command.texture);
            if (found)
                drawn.push_back(Tests::DecodedText(found->texture, Tests::CodedLetters::LetterWidth));
        }
        for (const std::string& letters : drawn)
            EXPECT_EQ(letters.find(secret), std::string::npos) << letters;
        for (const std::string& line : m_documents->sink.lines)
            EXPECT_EQ(line.find(secret), std::string::npos) << line;
        return stars;
    }
};

TEST_F(ThePasswordTest, ATypedPasswordIsStars)
{
    EXPECT_EQ(ShownAfter(How::Typed, "secreto"), "*******");
}

TEST_F(ThePasswordTest, APastedPasswordIsStars)
{
    EXPECT_EQ(ShownAfter(How::Pasted, "secreto"), "*******");
}

// Cancelled: the window closes (the scene stops drawing it); a frame drawn all the same holds no letter.
TEST_F(ThePasswordTest, ACancelledPasswordHoldsNoLetterEither)
{
    static_cast<void>(ShownAfter(How::Cancelled, "secreto"));
}

// Every login state of the recording (data/front-end/quads.txt), at both sizes, drawn by the documents from the
// windows' views: the quads the ported windows drew, with their art, colors and blends. A text is the letters its box
// shows (a cut tile or a caret is named by what is in it). The scene's frames replay in test_front_end_scenes.
TEST(Season1LoginParityTest, EachLoginDocumentDrawsAsThePortedWindow)
{
    const Tables::GameData data = Tables::LoadGameData(Tests::RepoDataDir()).Value();
    const std::filesystem::path quadsFile = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / "quads.txt";
    const std::vector<Tests::RecordedCase> recorded = Tests::ReadRecordedCases(quadsFile);
    std::size_t compared = 0;
    for (const PixelSize screen : Tests::FrontEndScreens)
    {
        for (const Tests::FrontEndState& state : Tests::FrontEndStates())
        {
            if (state.group != Tests::FrontEndScreen::Login)
                continue;
            const auto found = std::ranges::find_if(recorded, [&](const Tests::RecordedCase& one)
                                                    { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(found, recorded.end()) << state.name;
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const Tests::RecordedCase drawn = Tests::DrawnState(state, screen, data);
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(drawn.vertices, found->vertices);
            ++compared;
        }
    }
    EXPECT_GT(compared, 20U);
}
} // namespace
} // namespace Client::GameGui
