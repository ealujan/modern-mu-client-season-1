#include "Assets/SceneTextures.h"
#include "Assets/TextureSets.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crypto/Xor3.h"
#include "FrontEnd/SelectionViews.h"
#include "FrontEnd/CharacterBalloons.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/ServerListModel.h"
#include "FrontEnd/ServerListWindow.h"
#include "Gui/LoginWindows.h"
#include "Gui/SelectionWindows.h"
#include "Input/InputState.h"
#include "Protocol/Session/ServerList.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Tables/Credits.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/MenuBar.h"
#include "Ui/NewUi.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"
#include "support/FrontEndScenes.h"
#include "Data/Textures/TextureSet.h"
#include "Input/Key.h"
#include "Render/SpriteVertex.h"
#include "support/GuiScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/RecordingSink.h"
#include "support/SkinDocuments.h"
#include "support/SlotNamedText.h"
#include "support/UiInput.h"
#include "Core/Expected.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/SelectionViews.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <cstddef>
#include <filesystem>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The real art of one screen's group, uploaded once: the sizes the windows lay out with and the file each slot is.
class FrontEndArt
{
public:
    explicit FrontEndArt(FrontEndScreen group)
    {
        const std::filesystem::path data = RepoDataDir();
        const auto load = [&](std::span<const Data::Textures::TextureSetEntry> set)
        {
            m_sets.push_back(std::make_unique<Assets::SceneTextures>(m_store, set));
            const auto loaded = m_sets.back()->Load(data);
            EXPECT_TRUE(loaded.HasValue()) << (loaded.HasValue() ? "" : loaded.Error());
            for (const Data::Textures::TextureSetEntry& entry : set)
                m_names.emplace(entry.slot, std::string(entry.path));
        };
        switch (group)
        {
        case FrontEndScreen::Login:
            load(Assets::LoginTextureSet);
            load(Assets::WindowTextureSet);
            load(Assets::CreditIllustrationSets.front());
            break;
        case FrontEndScreen::Selection:
            load(Assets::SelectionTextureSet);
            load(Assets::WindowTextureSet);
            break;
        case FrontEndScreen::Loading:
            load(Assets::LoadingTextureSet);
            break;
        case FrontEndScreen::WorldLoading:
            load(Assets::WorldLoadingTextureSet);
            break;
        }
    }

    [[nodiscard]] Assets::TextureBufferSize BufferSize(Render::TextureSlot slot) const
    {
        const std::optional<Data::Textures::LoadedTexture> found = m_store.Find(slot);
        if (!found)
            return {};
        return Assets::TextureBufferSize{found->texture.textureWidth, found->texture.textureHeight};
    }

    [[nodiscard]] const std::map<std::uint16_t, std::string>& Names() const
    {
        return m_names;
    }

private:
    FakeTextureStore m_store;
    std::vector<std::unique_ptr<Assets::SceneTextures>> m_sets;
    std::map<std::uint16_t, std::string> m_names;
};

const FrontEndArt& ArtOf(FrontEndScreen group)
{
    static const FrontEndArt login(FrontEndScreen::Login);
    static const FrontEndArt selection(FrontEndScreen::Selection);
    static const FrontEndArt loading(FrontEndScreen::Loading);
    static const FrontEndArt worldLoading(FrontEndScreen::WorldLoading);
    switch (group)
    {
    case FrontEndScreen::Login:
        return login;
    case FrontEndScreen::Selection:
        return selection;
    case FrontEndScreen::Loading:
        return loading;
    case FrontEndScreen::WorldLoading:
        return worldLoading;
    }
    return login;
}
} // namespace

// The documents of a screen group over the real art, with the letters the state's texts are measured in: what the
// login's states are drawn with since the ported drawing went (front end Task 4), and the selection's (Task 6).
struct FrontEndDocuments
{
    static std::vector<Data::Textures::TextureSetEntry> EntriesOf(FrontEndScreen group)
    {
        std::vector<Data::Textures::TextureSetEntry> entries;
        std::vector<std::span<const Data::Textures::TextureSetEntry>> sets;
        if (group == FrontEndScreen::Login)
        {
            sets = {std::span<const Data::Textures::TextureSetEntry>(Assets::LoginTextureSet),
                    std::span<const Data::Textures::TextureSetEntry>(Assets::WindowTextureSet),
                    std::span<const Data::Textures::TextureSetEntry>(Assets::CreditIllustrationSets.front())};
        }
        else
        {
            sets = {std::span<const Data::Textures::TextureSetEntry>(Assets::SelectionTextureSet),
                    std::span<const Data::Textures::TextureSetEntry>(Assets::WindowTextureSet)};
        }
        for (const auto& set : sets)
            entries.insert(entries.end(), set.begin(), set.end());
        return entries;
    }

    FrontEndDocuments(FrontEndScreen group, Core::PixelSize size, int letters)
        : letterWidth(letters),
          documents(size,
                    [letters](const Render::ScreenLayout&)
                    {
                        return Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>(
                            std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<CodedLetters>(letters)));
                    }),
          art(RepoDataDir(), EntriesOf(group))
    {
        if (group == FrontEndScreen::Login)
            windows = documents.OpenWindows<GameGui::LoginWindows>();
        else
            selection = documents.OpenWindows<GameGui::SelectionWindows>();
    }

    // What the documents drew into `documents.list`, a text named by the letters it shows.
    [[nodiscard]] std::string NameOf(std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return {};
        if (IsGuiText(*slot))
        {
            const std::optional<Data::Textures::LoadedTexture> text = documents.store.Find(*slot);
            return text ? std::format("text \"{}\"", Escaped(DecodedText(text->texture, letterWidth)))
                        : "a text not drawn";
        }
        return art.NameOf(documents.store, slot);
    }

    // The Esc window's and the notice's documents of the group.
    [[nodiscard]] auto& Menu() const
    {
        return windows ? *windows->menu : *selection->menu;
    }
    [[nodiscard]] auto& Notice() const
    {
        return windows ? *windows->notice : *selection->notice;
    }

    int letterWidth;
    SkinDocuments documents;
    BarArt art;
    std::unique_ptr<GameGui::LoginWindows> windows;
    std::unique_ptr<GameGui::SelectionWindows> selection;
};

// What a state draws with: a batch with the state a scene's frame leaves it in, the letters (a text names itself by
// the bytes its texture codes), the group's art and Text.bmd.
struct FrontEndStage
{
    FrontEndStage(const FrontEndState& state, Core::PixelSize size, const Tables::GameData& tables)
        : art(ArtOf(state.group)), data(tables), screen(size), letters(state.letterWidth), cache(letters, textStore),
          cacheDrawer(cache, sprites, log), text(cacheDrawer, sprites)
    {
        if (state.group == FrontEndScreen::Login || state.group == FrontEndScreen::Selection)
            docs = std::make_unique<FrontEndDocuments>(state.group, size, state.letterWidth);
        sprites.Begin(size);
        // What the windows' stage finds: the sands' additive blend and a color the texts left.
        sprites.SetBlend(Render::BlendMode::Additive);
        sprites.SetColor(Render::Color{0.25f, 0.5f, 0.75f, 0.5f});
    }

    [[nodiscard]] Ui::TextureSizes Sizes() const
    {
        return [this](Render::TextureSlot slot) { return art.BufferSize(slot); };
    }
    [[nodiscard]] const Tables::TextTable* Texts() const
    {
        return data.text ? &*data.text : nullptr;
    }
    // The windows' own canvas (the scene's, grown), whose area they lay out on.
    [[nodiscard]] Render::CanvasTransform Windows() const
    {
        return Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene);
    }
    [[nodiscard]] Render::CanvasTransform Credits() const
    {
        return Render::ScreenLayout::For(screen).Grown(Render::Canvas::Center);
    }
    [[nodiscard]] Core::PixelSize Area() const
    {
        return Windows().area;
    }

    [[nodiscard]] std::string NameOf(std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return {};
        if (slot->value >= Render::FirstTextTextureSlot.value &&
            slot->value < Render::FirstTextTextureSlot.value + Render::TextTextureSlotCount)
        {
            const std::optional<std::string> drawn = text.TextOf(*slot);
            return drawn ? std::format("text \"{}\"", Escaped(*drawn)) : "a text not drawn";
        }
        const auto named = art.Names().find(slot->value);
        return named != art.Names().end() ? named->second : std::format("slot {}", slot->value);
    }

    // The mouse at a point of the windows' area, with the buttons as they are.
    void MouseAt(Ui::Point point)
    {
        MoveMouse(input, point.x, point.y);
    }
    void MouseAtMiddleOf(const Ui::Rect& rect)
    {
        MouseAt(Ui::Point{rect.x + rect.width / 2, rect.y + rect.height / 2});
    }

    const FrontEndArt& art;
    const Tables::GameData& data;
    Core::PixelSize screen;
    Render::SpriteBatch sprites;
    CodedLetters letters;
    FakeTextureStore textStore;
    Render::Text::TextCache cache;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer cacheDrawer;
    // The drawer every window draws with: it keeps the string each text slot was drawn for.
    SlotNamedText text;
    Input::InputState input;
    // The DC's font and colors, which the login's EDITs read and write.
    Render::Text::FontKind dcFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors textColors{};
    // The documents of the login's and the selection's states.
    std::unique_ptr<FrontEndDocuments> docs;
};

namespace
{
using FrontEnd::LoginView;
using Protocol::Session::ServerEntry;

// A step of a window's: the stage's input, then its edges consumed.
template <typename Window, typename... Extra> auto StepOf(FrontEndStage& stage, Window& window, Extra... extra)
{
    auto result = window.Step(stage.input, stage.Area(), extra...);
    stage.input.ConsumeEdges();
    return result;
}

void ClickAt(FrontEndStage& stage, const Ui::Rect& rect)
{
    stage.MouseAtMiddleOf(rect);
    PressLeft(stage.input);
    ReleaseLeft(stage.input);
}

Render::SpriteBatch& Batch(FrontEndStage& stage)
{
    return stage.sprites;
}

// The view shown by `window`'s document on `canvas` and drawn: the list the documents drew holds only this window.
template <typename Window, typename View>
void ShowAndDraw(FrontEndStage& stage, Window& window, const View& view, const Render::CanvasTransform& canvas)
{
    window.Show(view, canvas);
    stage.docs->documents.list.ClearCommands();
    window.Draw(canvas, stage.docs->documents.list);
}

// The same, drawn after what the list holds already (a window over another).
template <typename Window, typename View>
void ShowAndAppend(FrontEndStage& stage, Window& window, const View& view, const Render::CanvasTransform& canvas)
{
    window.Show(view, canvas);
    window.Draw(canvas, stage.docs->documents.list);
}

// The server list's servers: a group of 1 (0 to 0), of 3, of 12, and group 20's, with loads that give each text.
std::vector<ServerEntry> TheServers()
{
    std::vector<ServerEntry> servers{{0, 10}, {20, 10}, {21, 100}, {22, 130}, {60, 50}, {400, 20}};
    for (std::uint16_t code = 40; code < 52; ++code)
        servers.push_back(ServerEntry{code, static_cast<std::uint8_t>(code * 3)});
    return servers;
}

// The list open, `choose` group's button clicked (the group's index in the buttons' order) and then what `then` does.
FrontEnd::ServerListWindow OpenTheList(FrontEndStage& stage, std::optional<std::size_t> choose)
{
    FrontEnd::ServerListWindow list(stage.Sizes(), stage.Texts());
    list.Arm();
    const std::vector<ServerEntry> servers = TheServers();
    list.Open(FrontEnd::GroupServers(servers));
    StepOf(stage, list);
    if (choose)
    {
        const FrontEnd::ServerListLayout layout = FrontEnd::LayoutServerList(
            stage.Area(), FrontEnd::DescriptionHeight(stage.art.BufferSize(DescriptionLineSlot)), 0);
        ClickAt(stage, layout.groupButtons[*choose]);
        StepOf(stage, list);
    }
    return list;
}

// The list with group `index` chosen: its server buttons are laid out for `count` servers.
void DrawTheList(FrontEndStage& stage, FrontEnd::ServerListWindow& list)
{
    ShowAndDraw(stage, *stage.docs->windows->servers, list.View(stage.Area()), stage.Windows());
}

void ListWithoutGroup(FrontEndStage& stage)
{
    FrontEnd::ServerListWindow list = OpenTheList(stage, std::nullopt);
    DrawTheList(stage, list);
}

// The groups, in the buttons' order: the slot's table puts 20 first, then 16, 15, 14, 13, 11, 19, 18, 17, 10, 9 and
// so on (0x4c1860). The servers' codes above give the buttons 20 (one server), 3 (one), 2 (twelve), 1 (three) and 0
// (one).
template <std::size_t Group> void ListWithGroup(FrontEndStage& stage)
{
    FrontEnd::ServerListWindow list = OpenTheList(stage, Group);
    DrawTheList(stage, list);
}

// A group's server button: the list with the first group chosen and the mouse over, or over and pressed, the first
// server's button.
template <bool Pressed> void ListWithAServerButton(FrontEndStage& stage)
{
    FrontEnd::ServerListWindow list = OpenTheList(stage, 3);
    const FrontEnd::ServerListLayout layout = FrontEnd::LayoutServerList(
        stage.Area(), FrontEnd::DescriptionHeight(stage.art.BufferSize(DescriptionLineSlot)), 3);
    stage.MouseAtMiddleOf(layout.serverButtons[0]);
    if constexpr (Pressed)
        PressLeft(stage.input);
    StepOf(stage, list);
    DrawTheList(stage, list);
}

void ListWithAHoveredGroup(FrontEndStage& stage)
{
    FrontEnd::ServerListWindow list = OpenTheList(stage, 2);
    const FrontEnd::ServerListLayout layout = FrontEnd::LayoutServerList(
        stage.Area(), FrontEnd::DescriptionHeight(stage.art.BufferSize(DescriptionLineSlot)), 3);
    stage.MouseAtMiddleOf(layout.groupButtons[4]);
    StepOf(stage, list);
    DrawTheList(stage, list);
}

// The bottom bar: opened, with the mouse over the menu button, and with the credits one pressed.
template <int Button> void TheBar(FrontEndStage& stage)
{
    Ui::MenuBar bar(stage.Sizes());
    bar.Open();
    StepOf(stage, bar);
    if constexpr (Button >= 0)
    {
        const Ui::MenuBarLayout layout = Ui::LayoutMenuBar(stage.Area());
        stage.MouseAtMiddleOf(Button == 0 ? layout.menu : layout.credit);
        if constexpr (Button == 1)
            PressLeft(stage.input);
        StepOf(stage, bar);
    }
    ShowAndDraw(stage, *stage.docs->windows->bar, bar.View(stage.Area()), stage.Windows());
}

// The account window as a step of the login leaves it.
FrontEnd::LoginWindow TheLogin(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login(stage.Sizes(), stage.Texts());
    login.Arm();
    login.SetTitle("Servidor 1");
    login.Open();
    StepOf(stage, login);
    return login;
}

void Type(FrontEndStage& stage, FrontEnd::LoginWindow& login, std::string_view text)
{
    TypeText(stage.input, std::string(text));
    StepOf(stage, login);
}

void DrawTheLogin(FrontEndStage& stage, FrontEnd::LoginWindow& login, int draws = 1)
{
    // The caret's phase moves with each fill: the frames before the last only fill.
    LoginView view;
    for (int draw = 0; draw < draws; ++draw)
    {
        view = login.View(Ui::OldWindowDrawContext{.sprites = stage.sprites,
                                                   .text = stage.text,
                                                   .dcFont = stage.dcFont,
                                                   .textColors = stage.textColors,
                                                   .arrowHeld = false},
                          stage.Area());
    }
    ShowAndDraw(stage, *stage.docs->windows->login, view, stage.Windows());
}

void LoginEmpty(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    DrawTheLogin(stage, login);
}

// The account typed, the password typed, and which one has the focus and the caret's phase: a draw count of 0 to 11
// shows the caret and 12 to 23 hides it. A caret at the end of the text is outside the EDIT's bitmap (1.5 columns
// past the text, the caret 1 column after the cursor), so the password's cursor goes one letter back to show it.
template <bool Password, int Draws, bool CursorBack = false> void LoginTyped(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    Type(stage, login, "user0001");
    TapKey(stage.input, Input::Key::Tab);
    StepOf(stage, login);
    Type(stage, login, "pass0002");
    if constexpr (!Password)
    {
        TapKey(stage.input, Input::Key::Tab);
        StepOf(stage, login);
    }
    if constexpr (CursorBack)
    {
        TapKey(stage.input, Input::Key::Left);
        StepOf(stage, login);
    }
    DrawTheLogin(stage, login, Draws);
}

// The account's focus with a caret and no selection: Tab selects all of it (EM_SETSEL), and Left puts the caret at its
// start.
template <int Draws> void LoginAccountCaret(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    Type(stage, login, "user0001");
    TapKey(stage.input, Input::Key::Tab);
    StepOf(stage, login);
    Type(stage, login, "pass0002");
    TapKey(stage.input, Input::Key::Tab);
    StepOf(stage, login);
    TapKey(stage.input, Input::Key::Left);
    StepOf(stage, login);
    DrawTheLogin(stage, login, Draws);
}

// The account typed and the password empty, and Tab twice: the account has the focus with all of it selected.
void LoginAllSelected(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    Type(stage, login, "user0001");
    TapKey(stage.input, Input::Key::Tab);
    StepOf(stage, login);
    TapKey(stage.input, Input::Key::Tab);
    StepOf(stage, login);
    DrawTheLogin(stage, login);
}

// An account that fills its 10 bytes with letters 30 columns wide (LongLetters): 300 columns in a field that is 100
// pixels wide in the design, so the EDIT scrolls to the caret at the text's end.
void LoginLongAccount(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    Type(stage, login, "WWWWWWWWWWWW");
    DrawTheLogin(stage, login);
}

// The OK button pressed and the mouse over cancel.
void LoginWithAPressedButton(FrontEndStage& stage)
{
    FrontEnd::LoginWindow login = TheLogin(stage);
    const FrontEnd::LoginLayout layout = FrontEnd::LayoutLogin(stage.Area());
    stage.MouseAtMiddleOf(layout.ok);
    PressLeft(stage.input);
    StepOf(stage, login);
    DrawTheLogin(stage, login);
}

// The notice by the group's document.
void DrawTheNotice(FrontEndStage& stage, Ui::NoticeWindow& notice)
{
    ShowAndDraw(stage, stage.docs->Notice(), notice.View(stage.Area()), stage.Windows());
}

// A notice by its number, with the name for the one that takes it.
template <Ui::NoticeId Notice> void ANotice(FrontEndStage& stage)
{
    Ui::NoticeWindow notice(stage.Sizes(), stage.Texts());
    notice.Open(Notice, "char0001");
    StepOf(stage, notice);
    DrawTheNotice(stage, notice);
}

// The deletion code's notice with three digits typed and the mouse over OK.
void TheCodeNotice(FrontEndStage& stage)
{
    Ui::NoticeWindow notice(stage.Sizes(), stage.Texts());
    notice.Open(Ui::DeletionCodeNotice);
    StepOf(stage, notice);
    TypeText(stage.input, "123");
    StepOf(stage, notice);
    stage.MouseAtMiddleOf(*notice.Layout().ok);
    StepOf(stage, notice);
    DrawTheNotice(stage, notice);
}

// The Esc window of a mode, and with the mouse over its options button.
template <Ui::NewUiMode Mode, bool Hover> void TheEscapeWindow(FrontEndStage& stage)
{
    FrontEnd::EscapeWindow escape(stage.Sizes(), stage.Texts());
    escape.Arm(Mode);
    escape.Open();
    StepOf(stage, escape, 40.0);
    if constexpr (Hover)
    {
        const FrontEnd::EscapeWindowLayout layout = FrontEnd::LayoutEscapeWindow(
            stage.Area(), Mode == Ui::NewUiMode::Login ? 6 : 10, stage.art.BufferSize(EscapeLineSlot).height);
        stage.MouseAtMiddleOf(layout.buttons[2]);
        StepOf(stage, escape, 40.0);
    }
    ShowAndDraw(stage, stage.docs->Menu(), escape.View(stage.Area()), stage.Windows());
}

// The credits' table: a part's title, a role and `names` names, then another part, a role and a name.
std::vector<Tables::CreditEntry> CreditsOf(std::size_t names)
{
    std::vector<Tables::CreditEntry> credits{{1, "Production"}, {2, "Director"}};
    for (std::size_t name = 0; name < names; ++name)
        credits.push_back({3, std::format("Name {}", name + 1)});
    credits.push_back({1, "Art"});
    credits.push_back({2, "Painter"});
    credits.push_back({3, "Another one"});
    credits.push_back({0, ""});
    return credits;
}

// The credits `steps` steps of `stepMs` after they open, with `names` names in the first group.
template <std::size_t Names, int Steps, int StepMs> void TheCredits(FrontEndStage& stage)
{
    const std::vector<Tables::CreditEntry> credits = CreditsOf(Names);
    FrontEnd::CreditsWindow window(stage.Sizes(), credits);
    window.Arm();
    static_cast<void>(window.Open());
    const Core::PixelSize area = stage.Credits().area;
    for (int step = 0; step < Steps; ++step)
    {
        static_cast<void>(window.Step(stage.input, area, static_cast<double>(StepMs)));
        stage.input.ConsumeEdges();
    }
    ShowAndDraw(stage, *stage.docs->windows->credits, window.View(area), stage.Credits());
}

// The selection's bar.
template <bool Free, bool Chosen, bool Blocked, bool Notice, int Button> void TheSelectionBar(FrontEndStage& stage)
{
    FrontEnd::SelectionBar bar(stage.Sizes(), stage.Texts());
    bar.SetBlockedAccount(Blocked);
    bar.Enable(Free, Chosen);
    bar.Open();
    StepOf(stage, bar);
    if constexpr (Button >= 0)
    {
        const FrontEnd::SelectionBarLayout layout = FrontEnd::LayoutSelectionBar(stage.Area());
        const std::array<Ui::Rect, 4> buttons{layout.create, layout.menu, layout.connect, layout.remove};
        stage.MouseAtMiddleOf(buttons[static_cast<std::size_t>(Button)]);
        if constexpr (Button % 2 == 1)
            PressLeft(stage.input);
        StepOf(stage, bar);
    }
    ShowAndDraw(stage, *stage.docs->selection->bar,
                bar.View(Notice ? "The server's notice" : std::string_view{}, stage.Area()), stage.Windows());
}

// The create window of a class, its base and then the rest, with a name typed, with a notice over it, and for each of
// the five classes: the class button clicked.
enum class CreateLayer : std::uint8_t
{
    Base,
    Window,
    NamedWindow,
    WithNotice,
};

template <std::uint8_t Class, CreateLayer Layer> void TheCreateWindow(FrontEndStage& stage)
{
    FrontEnd::CreateCharacterWindow create(stage.Sizes(), stage.Texts());
    create.EnableClasses(5);
    create.Open();
    StepOf(stage, create);
    const FrontEnd::CreateWindowLayout layout = FrontEnd::LayoutCreateWindow(stage.Area(), create.ChosenClass());
    ClickAt(stage, layout.classes[Class]);
    StepOf(stage, create);
    if constexpr (Layer == CreateLayer::NamedWindow || Layer == CreateLayer::WithNotice)
    {
        TypeText(stage.input, "NewName");
        StepOf(stage, create);
    }
    if constexpr (Layer == CreateLayer::Base)
    {
        ShowAndDraw(stage, *stage.docs->selection->createBase, FrontEnd::CreateBaseView{}, stage.Windows());
        return;
    }
    {
        // The name is measured on the windows' canvas, as the scene's fill does.
        const Render::CanvasScope windows(Batch(stage), stage.Windows());
        ShowAndDraw(stage, *stage.docs->selection->create, create.View(stage.text, stage.Area()), stage.Windows());
    }
    if constexpr (Layer == CreateLayer::WithNotice)
    {
        Ui::NoticeWindow notice(stage.Sizes(), stage.Texts());
        notice.Open(Ui::ShortNameNotice);
        ShowAndAppend(stage, stage.docs->Notice(), notice.View(stage.Area()), stage.Windows());
    }
}

// The records of the five slots: the first four alive with a class, a level and a control code each, the fifth one
// dead, or all five alive.
std::array<FrontEnd::BalloonRecord, FrontEnd::BalloonCount> TheRecords(bool all, std::uint8_t guild)
{
    std::array<FrontEnd::BalloonRecord, FrontEnd::BalloonCount> records;
    constexpr std::array<std::uint8_t, FrontEnd::BalloonCount> Classes{0x00, 0x08, 0x10, 0x18, 0x20};
    constexpr std::array<std::uint8_t, FrontEnd::BalloonCount> Codes{0x00, 0x01, 0x08, 0x12, 0x80};
    for (std::size_t slot = 0; slot < records.size(); ++slot)
    {
        records[slot] = FrontEnd::BalloonRecord{.alive = all || slot < 4,
                                                .characterClass = Classes[slot],
                                                .level = static_cast<std::uint16_t>(slot * 100 + 7),
                                                .controlCode = Codes[slot],
                                                .name = std::format("char000{}", slot + 1),
                                                .guildStatus = guild};
    }
    return records;
}

std::array<std::optional<FrontEnd::BalloonHead>, FrontEnd::BalloonCount> TheHeads(const Core::PixelSize area)
{
    std::array<std::optional<FrontEnd::BalloonHead>, FrontEnd::BalloonCount> heads;
    for (std::size_t slot = 0; slot < heads.size(); ++slot)
    {
        heads[slot] = FrontEnd::BalloonHead{
            .point = Ui::Point{static_cast<int>(slot) * area.width / 5 + 60, 150 + static_cast<int>(slot) * 20},
            .controlCode = static_cast<std::uint8_t>(slot == 4 ? 0x80 : 0)};
    }
    return heads;
}

// The balloons on their first frame (nothing updated: nothing shown), with five characters, with a guild status that
// the table gives a rank (0x80) and with one whose rank spills into the class's line.
enum class BalloonsCase : std::uint8_t
{
    FirstFrame,
    Four,
    Five,
    TheExtraLines,
    ASpillingRank,
};

template <BalloonsCase Case> void TheBalloons(FrontEndStage& stage)
{
    std::optional<Tables::TextTable> spilling;
    const Tables::TextTable* texts = stage.Texts();
    if constexpr (Case == BalloonsCase::ASpillingRank)
    {
        spilling.emplace(TextsWith(stage.data, {{0x514, "Guild Master of all"}}));
        texts = &*spilling;
    }
    // A real frame reaches the balloons with the alpha blend (the messages before them leave it), not the windows'
    // stage's additive: the box and the letters are drawn with it (the real client's capture, front end Task 6).
    stage.sprites.SetBlend(Render::BlendMode::Alpha);
    FrontEnd::CharacterBalloons balloons(stage.Sizes(), texts);
    balloons.Build();
    if constexpr (Case != BalloonsCase::FirstFrame)
    {
        const bool all = Case != BalloonsCase::Four;
        const std::uint8_t guild = Case == BalloonsCase::ASpillingRank ? 0x80 : 0x20;
        const auto records = TheRecords(all, guild);
        const auto updated = balloons.Update(records);
        EXPECT_TRUE(updated.HasValue()) << (updated.HasValue() ? "" : updated.Error());
    }
    const Render::CanvasTransform projected = Render::ScreenLayout::For(stage.screen).Grown(Render::Canvas::Projected);
    auto heads = TheHeads(projected.area);
    if constexpr (Case == BalloonsCase::TheExtraLines)
    {
        for (std::optional<FrontEnd::BalloonHead>& head : heads)
            head->controlCode = 0x80;
    }
    // Twice, the second time from the places the first one left (each box is drawn where the last draw left it).
    FrontEnd::BalloonsView view;
    for (int draw = 0; draw < 2; ++draw)
    {
        const auto filled = balloons.View(heads, projected.area);
        EXPECT_TRUE(filled.HasValue()) << (filled.HasValue() ? "" : filled.Error());
        if (filled.HasValue())
            view = filled.Value();
    }
    ShowAndDraw(stage, *stage.docs->selection->balloons, view, projected);
}

// The columns of a letter in the state whose account is longer than its field.
constexpr int LongLetters = 30;

constexpr auto States = std::to_array<FrontEndState>({
    {"list-no-group", FrontEndScreen::Login, ListWithoutGroup},
    {"list-group-20", FrontEndScreen::Login, ListWithGroup<0>},
    {"list-group-1-server", FrontEndScreen::Login, ListWithGroup<1>},
    {"list-group-12", FrontEndScreen::Login, ListWithGroup<2>},
    {"list-group-3", FrontEndScreen::Login, ListWithGroup<3>},
    {"list-group-0", FrontEndScreen::Login, ListWithGroup<4>},
    {"list-hovered-group", FrontEndScreen::Login, ListWithAHoveredGroup},
    {"list-hovered-server", FrontEndScreen::Login, ListWithAServerButton<false>},
    {"list-pressed-server", FrontEndScreen::Login, ListWithAServerButton<true>},
    {"bar", FrontEndScreen::Login, TheBar<-1>},
    {"bar-menu-hover", FrontEndScreen::Login, TheBar<0>},
    {"bar-credit-pressed", FrontEndScreen::Login, TheBar<1>},
    {"login-empty", FrontEndScreen::Login, LoginEmpty},
    {"login-typed-account", FrontEndScreen::Login, LoginTyped<false, 1>},
    {"login-typed-password", FrontEndScreen::Login, LoginTyped<true, 1>},
    {"login-caret-on", FrontEndScreen::Login, LoginTyped<true, 1, true>},
    {"login-caret-off", FrontEndScreen::Login, LoginTyped<true, 13, true>},
    {"login-account-caret-on", FrontEndScreen::Login, LoginAccountCaret<1>},
    {"login-account-caret-off", FrontEndScreen::Login, LoginAccountCaret<13>},
    {"login-all-selected", FrontEndScreen::Login, LoginAllSelected},
    {"login-long-account", FrontEndScreen::Login, LoginLongAccount, LongLetters},
    {"login-ok-pressed", FrontEndScreen::Login, LoginWithAPressedButton},
    {"notice-server-full", FrontEndScreen::Login, ANotice<Ui::ServerFullNotice>},
    {"notice-empty-account", FrontEndScreen::Login, ANotice<Ui::EmptyAccountNotice>},
    {"notice-empty-password", FrontEndScreen::Login, ANotice<Ui::EmptyPasswordNotice>},
    {"notice-version", FrontEndScreen::Login, ANotice<Ui::VersionMismatchNotice>},
    {"notice-connect-failed", FrontEndScreen::Login, ANotice<Ui::ConnectFailedNotice>},
    {"escape-login", FrontEndScreen::Login, TheEscapeWindow<Ui::NewUiMode::Login, false>},
    {"escape-login-hover", FrontEndScreen::Login, TheEscapeWindow<Ui::NewUiMode::Login, true>},
    {"credits-open", FrontEndScreen::Login, TheCredits<3, 0, 0>},
    {"credits-mid-fade", FrontEndScreen::Login, TheCredits<3, 2, 150>},
    {"credits-names-1", FrontEndScreen::Login, TheCredits<1, 20, 100>},
    {"credits-names-2", FrontEndScreen::Login, TheCredits<2, 20, 100>},
    {"credits-names-3", FrontEndScreen::Login, TheCredits<3, 20, 100>},
    {"credits-names-4", FrontEndScreen::Login, TheCredits<4, 20, 100>},
    {"notice-before-the-list", FrontEndScreen::Selection, ANotice<Ui::PleaseWaitNotice>},
    {"notice-locked-character", FrontEndScreen::Selection, ANotice<Ui::LockedCharacterNotice>},
    {"notice-create-refused", FrontEndScreen::Selection, ANotice<Ui::CreateRefusedNotice>},
    {"notice-character-limit", FrontEndScreen::Selection, ANotice<Ui::CharacterLimitNotice>},
    {"notice-confirm-deletion", FrontEndScreen::Selection, ANotice<Ui::ConfirmDeletionNotice>},
    {"notice-deletion-code", FrontEndScreen::Selection, ANotice<Ui::DeletionCodeNotice>},
    {"notice-character-deleted", FrontEndScreen::Selection, ANotice<Ui::CharacterDeletedNotice>},
    {"notice-blocked-account", FrontEndScreen::Selection, ANotice<Ui::BlockedAccountNotice>},
    {"notice-blocked-character", FrontEndScreen::Selection, ANotice<Ui::BlockedCharacterNotice>},
    {"notice-forbidden-name", FrontEndScreen::Selection, ANotice<Ui::ForbiddenNameNotice>},
    {"notice-short-name", FrontEndScreen::Selection, ANotice<Ui::ShortNameNotice>},
    {"notice-symbol-name", FrontEndScreen::Selection, ANotice<Ui::SymbolNameNotice>},
    {"notice-high-level", FrontEndScreen::Selection, ANotice<Ui::HighLevelNotice>},
    {"notice-invalid-code", FrontEndScreen::Selection, ANotice<Ui::InvalidCodeNotice>},
    {"notice-guild-member", FrontEndScreen::Selection, ANotice<Ui::GuildMemberNotice>},
    {"notice-code-typed", FrontEndScreen::Selection, TheCodeNotice},
    {"escape-selection", FrontEndScreen::Selection, TheEscapeWindow<Ui::NewUiMode::Selection, false>},
    {"selection-bar-none", FrontEndScreen::Selection, TheSelectionBar<true, false, false, false, -1>},
    {"selection-bar-chosen", FrontEndScreen::Selection, TheSelectionBar<true, true, false, false, -1>},
    {"selection-bar-no-free-slot", FrontEndScreen::Selection, TheSelectionBar<false, true, false, false, -1>},
    {"selection-bar-blocked", FrontEndScreen::Selection, TheSelectionBar<true, true, true, false, -1>},
    {"selection-bar-notice", FrontEndScreen::Selection, TheSelectionBar<true, true, false, true, -1>},
    {"selection-bar-create-hover", FrontEndScreen::Selection, TheSelectionBar<true, true, false, false, 0>},
    {"selection-bar-menu-pressed", FrontEndScreen::Selection, TheSelectionBar<true, true, false, false, 1>},
    {"selection-bar-connect-hover", FrontEndScreen::Selection, TheSelectionBar<true, true, false, false, 2>},
    {"selection-bar-delete-pressed", FrontEndScreen::Selection, TheSelectionBar<true, true, false, false, 3>},
    {"create-base", FrontEndScreen::Selection, TheCreateWindow<0, CreateLayer::Base>},
    {"create-class-0", FrontEndScreen::Selection, TheCreateWindow<0, CreateLayer::Window>},
    {"create-class-1", FrontEndScreen::Selection, TheCreateWindow<1, CreateLayer::Window>},
    {"create-class-2", FrontEndScreen::Selection, TheCreateWindow<2, CreateLayer::Window>},
    {"create-class-3", FrontEndScreen::Selection, TheCreateWindow<3, CreateLayer::Window>},
    {"create-class-4", FrontEndScreen::Selection, TheCreateWindow<4, CreateLayer::Window>},
    {"create-named", FrontEndScreen::Selection, TheCreateWindow<2, CreateLayer::NamedWindow>},
    {"create-with-notice", FrontEndScreen::Selection, TheCreateWindow<2, CreateLayer::WithNotice>},
    {"balloons-first-frame", FrontEndScreen::Selection, TheBalloons<BalloonsCase::FirstFrame>},
    {"balloons-four", FrontEndScreen::Selection, TheBalloons<BalloonsCase::Four>},
    {"balloons-five", FrontEndScreen::Selection, TheBalloons<BalloonsCase::Five>},
    {"balloons-extra-lines", FrontEndScreen::Selection, TheBalloons<BalloonsCase::TheExtraLines>},
    {"balloons-spilling-rank", FrontEndScreen::Selection, TheBalloons<BalloonsCase::ASpillingRank>},
});
} // namespace

Tables::TextTable TextsWith(const Tables::GameData& data, const std::map<std::size_t, std::string>& changed)
{
    std::vector<std::byte> file(Tables::TextTableSize);
    for (std::size_t index = 0; index < Tables::TextCount; ++index)
    {
        const auto found = changed.find(index);
        const std::string_view text =
            found != changed.end() ? std::string_view(found->second) : data.text->Text(index).value_or("");
        for (std::size_t letter = 0; letter < text.size() && letter < Tables::TextRecordSize; ++letter)
            file[index * Tables::TextRecordSize + letter] = static_cast<std::byte>(text[letter]);
    }
    Crypto::Xor3(file);
    return Tables::LoadTextTable(file).Value();
}

std::span<const FrontEndState> FrontEndStates()
{
    return States;
}

RecordedCase DrawnState(const FrontEndState& state, Core::PixelSize screen, const Tables::GameData& data)
{
    FrontEndStage stage(state, screen, data);
    state.draw(stage);
    if (stage.docs)
    {
        // The documents' own list, and the batch the stage was given: what the scene leaves is the scenes' test.
        return RecordedCase{.name = std::string(state.name),
                            .screen = screen,
                            .vertices =
                                VerticesOf(stage.docs->documents.list, [&stage](std::optional<Render::TextureSlot> slot)
                                           { return stage.docs->NameOf(slot); }),
                            .handOff = HandOffOf(stage.sprites)};
    }
    return RecordedCase{.name = std::string(state.name),
                        .screen = screen,
                        .vertices = VerticesOf(stage.sprites, [&stage](std::optional<Render::TextureSlot> slot)
                                               { return stage.NameOf(slot); }),
                        .handOff = HandOffOf(stage.sprites)};
}
} // namespace Client::Tests

namespace Client::Tests
{
DocumentsDrawn DrawnOnTheDocuments(const FrontEndState& state, Core::PixelSize screen, const Tables::GameData& data)
{
    FrontEndStage stage(state, screen, data);
    state.draw(stage);
    DocumentsDrawn drawn;
    if (stage.docs)
    {
        drawn.pieces = PiecesOf(stage.docs->documents.list);
        drawn.textures = UploadedTo(stage.docs->documents.store);
    }
    return drawn;
}

std::vector<Data::Textures::TextureSetEntry> ArtEntriesOf(FrontEndScreen group)
{
    return FrontEndDocuments::EntriesOf(group);
}

namespace
{
// The string a vertex's text name holds, or none for art and for no texture.
std::optional<std::string_view> LettersOf(const std::string& texture)
{
    constexpr std::string_view Prefix = "text \"";
    if (!texture.starts_with(Prefix) || !texture.ends_with('"') || texture.size() < Prefix.size() + 1)
        return std::nullopt;
    return std::string_view(texture).substr(Prefix.size(), texture.size() - Prefix.size() - 1);
}
} // namespace

ShownLetters ShownLettersOf(std::string_view stateName)
{
    // Only the balloons' lines are centered in a box and cut at both sides, and the Esc window's "Selecionar Servidor"
    // (1024 x 768), a label wider than its button, cut at its left; the other texts are cut on the right.
    return stateName.starts_with("balloons-") || stateName == "escape-selection" ? ShownLetters::Anywhere
                                                                                 : ShownLetters::FromTheStart;
}

void ExpectTheSameVerticesAsTheRecordedTexts(std::vector<DrawnVertex> drawn, const std::vector<DrawnVertex>& ported,
                                             ShownLetters shown)
{
    // A text wider than a letter box is drawn in tiles, each holding the letters its box shows, and a text that fits
    // in the first leaves an empty one after it; the recording names every tile by the whole text. The letters of the
    // tiles of a text, one after the other, are exactly the recorded text: a prefix of it as they come and the whole of
    // it at the end of the text. The place, the colors and the blend are compared as they come.
    constexpr std::size_t QuadVertices = 6;
    std::string current;
    std::string collected;
    const auto closeTheText = [&](std::size_t quad)
    {
        if (collected != current)
            ADD_FAILURE() << std::format("the tiles before quad {} hold \"{}\" and the recorded text is \"{}\"", quad,
                                         collected, current);
    };
    // A line centered in a box is cut at both sides: the letters its tiles show, joined, are a piece of the recorded
    // text, and not an empty one when the recorded text is not empty.
    const auto closeTheCenteredText = [&](std::size_t quad)
    {
        if (current.empty() && collected.empty())
            return;
        if (collected.empty() || current.find(collected) == std::string::npos)
            ADD_FAILURE() << std::format(
                "the tiles before quad {} hold \"{}\", which is no piece of the recorded text \"{}\"", quad, collected,
                current);
    };
    std::size_t quads = 0;
    for (std::size_t index = 0; index + QuadVertices <= drawn.size() && index + QuadVertices <= ported.size();
         index += QuadVertices, ++quads)
    {
        const std::optional<std::string_view> seen = LettersOf(drawn[index].texture);
        const std::optional<std::string_view> recorded = LettersOf(ported[index].texture);
        if (!seen || !recorded)
            continue;
        if (shown == ShownLetters::Anywhere)
        {
            if (*recorded != current)
            {
                closeTheCenteredText(quads);
                current = std::string(*recorded);
                collected.clear();
            }
            collected += *seen;
            for (std::size_t vertex = index; vertex < index + QuadVertices; ++vertex)
                drawn[vertex].texture = ported[vertex].texture;
            continue;
        }
        const bool finished = collected == current;
        const bool trailingTile = finished && !current.empty() && *recorded == current && seen->empty();
        if (!trailingTile)
        {
            if (finished && (*recorded != current || !seen->empty()))
            {
                current = std::string(*recorded);
                collected.clear();
            }
            else if (*recorded != current)
            {
                closeTheText(quads);
                current = std::string(*recorded);
                collected.clear();
            }
            collected += *seen;
            if (!current.starts_with(collected))
                ADD_FAILURE() << std::format("quad {} holds \"{}\", which is not the next of \"{}\"", quads, *seen,
                                             current);
        }
        for (std::size_t vertex = index; vertex < index + QuadVertices; ++vertex)
            drawn[vertex].texture = ported[vertex].texture;
    }
    if (shown == ShownLetters::Anywhere)
        closeTheCenteredText(quads);
    else
        closeTheText(quads);
    ExpectTheSameVertices(drawn, ported);
}
} // namespace Client::Tests
