#include "support/FrontEndScenes.h"
#include "support/RecordingSink.h"
#include "support/GuiScenes.h"
#include "support/GuiParity.h"
#include "support/FakeTextureStore.h"
#include "Ui/Widget.h"
#include "Scenes/LoginScene.h"
#include "Scenes/IScene.h"
#include "Scenes/CharacterSelectScene.h"
#include "Render/Text/TextStyle.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"
#include "Render/Frame/SceneWorld.h"
#include "Render/TextureSlot.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Input/Key.h"
#include "Data/Textures/TextureSet.h"
#include "Core/IClock.h"
#include "Assets/SceneTextures.h"

#include "Assets/TextureSets.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/CreatePreview.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/ServerListWindow.h"
#include "Gui/GuiHost.h"
#include "Input/InputEvent.h"
#include "Kernel/WorldState.h"
#include "Network/Packet.h"
#include "Network/PacketReader.h"
#include "Network/PacketSerials.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/IWorldView.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Scenes/LoadingScene.h"
#include "Scenes/SceneContext.h"
#include "Scenes/WorldLoadingScene.h"
#include "Session/ServerSession.h"
#include "Tables/GameData.h"
#include "Ui/NewUi.h"
#include "Ui/NoticeWindow.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/FixedRandom.h"
#include "support/FakeModelLibraries.h"
#include "support/GoldenDir.h"
#include "support/LetterMeasure.h"
#include "support/SceneDataFiles.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int4.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <span>
#include <optional>
#include <memory>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::string_view Account = "user0001";
constexpr std::string_view Password = "pass0002";
// The ConnectServer's address, as the servers' harness gives it to the session; the GameServer's is the reply's.
constexpr std::uint16_t ConnectServerPort = 44405;
constexpr std::string_view GameHost = "10.0.0.2";
constexpr std::uint16_t GamePort = 55901;
// The login's own bytes, which stay out of the lines: the credentials (its XOR32 hides them, not much). The F1 packet
// of 0x31 bytes is the only one of its size the front end sends.
constexpr std::uint8_t LoginOpcode = 0xF1;
constexpr std::size_t LoginSize = 0x31;

const Tables::GameData& TheGameData()
{
    static const Tables::GameData data = [] { return Tables::LoadGameData(RepoDataDir()).Value(); }();
    return data;
}

// A text drawer that notes each text it draws and draws it into the batch through the text cache.
class NotingTextDrawer final : public Render::Frame::ITextDrawer
{
public:
    NotingTextDrawer(Render::Frame::ITextDrawer& inner, std::vector<std::string>& texts)
        : m_inner(inner), m_texts(texts)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_texts.emplace_back(text);
        m_inner.Draw(x, y, text, style);
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_texts.emplace_back(text);
        m_inner.DrawClippedAtLeft(x, y, text, style);
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        m_texts.emplace_back(text);
        m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        m_texts.emplace_back(text);
        m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        m_texts.emplace_back(text);
        m_inner.DrawBoxed(x, y, text, style, box, clampY);
    }

private:
    Render::Frame::ITextDrawer& m_inner;
    std::vector<std::string>& m_texts;
};

// The front end's frame target: a canvas with a real batch and the text cache over CodedLetters, which keeps what
// the scene drew after the scene's end (the 2D over the world) as the batch held it, and the texts of the frame.
class FrontEndTarget final : public Render::Frame::IFrameTarget
{
public:
    explicit FrontEndTarget(Core::PixelSize screen)
        : m_screen(screen), m_cache(m_letters, m_textStore), m_cacheDrawer(m_cache, m_sprites, m_log),
          m_text(m_cacheDrawer, m_texts)
    {
    }

    void SetBackground(const glm::vec3& /*color*/) override {}

    Render::Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override
    {
        m_sprites.Begin(m_screen);
        m_models.Begin(Render::Pass3D{}, false);
        m_texts.clear();
        m_guiTexts.clear();
        m_afterTheScene.clear();
        m_mark.reset();
        m_canvas.emplace(Render::Frame::SceneCanvas{.sprites = m_sprites,
                                                    .text = m_text,
                                                    .world = m_world,
                                                    .models = m_models,
                                                    .gui = m_gui,
                                                    .flushSprites = [this] { FlushSprites(); },
                                                    .flushModels = [this] { FlushModels(); },
                                                    .flushGui = [this] { FlushGui(); },
                                                    .endScene = [this] { MarkTheSceneEnd(); },
                                                    .screen = m_screen,
                                                    .frameClock = frameClock});
        return *m_canvas;
    }

    void Present() override
    {
        TakeTheBatch();
    }
    void Discard() override {}

    // The window changed.
    void SetScreen(Core::PixelSize screen)
    {
        m_screen = screen;
    }

    // The texts drawn in the frame, the batch's and the GUI's, in the order the frame drew them (the GUI's after).
    [[nodiscard]] std::vector<std::string> Texts() const
    {
        std::vector<std::string> all = m_texts;
        all.insert(all.end(), m_guiTexts.begin(), m_guiTexts.end());
        return all;
    }

    // What the frame drew after the scene's end.
    [[nodiscard]] RecordedCase After(std::string_view name, FrontEndScreen group)
    {
        RecordedCase recorded{.name = std::string(name), .screen = m_screen, .vertices = {}, .handOff = m_handOff};
        for (const DrawnVertex& vertex : m_afterTheScene)
            recorded.vertices.push_back(vertex);
        static_cast<void>(group);
        return recorded;
    }

    FakeTextureStore& TextStore()
    {
        return m_textStore;
    }
    FakeTextureStore& GuiStore()
    {
        return m_guiStore;
    }
    [[nodiscard]] Render::SpriteBatch& Sprites()
    {
        return m_sprites;
    }

    // The art's names, which the scene's textures take from their group.
    void NameBy(std::function<std::string(std::optional<Render::TextureSlot>)> art)
    {
        m_artName = std::move(art);
    }

private:
    [[nodiscard]] std::string NameOf(std::optional<Render::TextureSlot> slot) const
    {
        if (slot && slot->value >= Render::FirstTextTextureSlot.value &&
            slot->value < Render::FirstTextTextureSlot.value + Render::TextTextureSlotCount)
        {
            const std::optional<Data::Textures::LoadedTexture> found = m_textStore.Find(*slot);
            return found ? std::format("text \"{}\"", Escaped(DecodedText(found->texture))) : "a text not in the store";
        }
        if (m_artName)
            return m_artName(slot);
        return slot ? std::format("slot {:x}", slot->value) : std::string{};
    }

    // The batch from its first quad after the mark (or all of it, without a mark) to now.
    void TakeTheBatch()
    {
        const std::vector<DrawnVertex> all =
            VerticesOf(m_sprites, [this](std::optional<Render::TextureSlot> slot) { return NameOf(slot); });
        const std::size_t first = m_mark.value_or(0);
        if (first < all.size())
            m_afterTheScene.insert(m_afterTheScene.end(), all.begin() + static_cast<std::ptrdiff_t>(first), all.end());
        m_handOff = HandOffOf(m_sprites);
        m_mark = m_mark ? std::optional<std::size_t>(0) : std::nullopt;
    }

    void FlushSprites()
    {
        if (m_mark)
            TakeTheBatch();
        m_sprites.Restart();
        // What the scene's end marked is behind it now.
        if (m_mark)
            m_mark = 0;
    }
    void FlushModels()
    {
        const auto state = m_models.State();
        m_models.Begin(m_models.Pass(), false);
        m_models.SetState(state);
    }
    void FlushGui()
    {
        for (const std::string& text : DecodedGuiTexts(m_gui, m_guiStore))
            m_guiTexts.push_back(text);
        m_gui.ClearCommands();
    }
    // The vertices already in the batch are the scene's.
    void MarkTheSceneEnd()
    {
        if (!m_mark)
            m_mark = m_sprites.Vertices().size();
    }

    class WorldView final : public Render::Frame::IWorldView
    {
    public:
        void Draw(Render::Frame::SceneWorld /*world*/, const Render::Pass3D& /*pass*/) override {}
    };

    Core::PixelSize m_screen;
    Render::SpriteBatch m_sprites;
    Render::ModelBatch m_models;
    Render::GuiDrawList m_gui;
    CodedLetters m_letters;
    FakeTextureStore m_textStore;
    FakeTextureStore m_guiStore;
    RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Render::Text::TextCache m_cache;
    Render::Frame::TextCacheDrawer m_cacheDrawer;
    std::vector<std::string> m_texts;
    std::vector<std::string> m_guiTexts;
    NotingTextDrawer m_text;
    WorldView m_world;
    std::optional<Render::Frame::SceneCanvas> m_canvas;
    std::function<std::string(std::optional<Render::TextureSlot>)> m_artName;
    std::optional<std::size_t> m_mark;
    std::vector<DrawnVertex> m_afterTheScene;
    BatchHandOff m_handOff;
};

const char* NameOfTheWindow(const Ui::NewUiWindow* window, const Scenes::LoginScene::Windows& login)
{
    if (window == &login.serverList)
        return "list";
    if (window == &login.menuBar)
        return "bar";
    if (window == &login.login)
        return "login";
    if (window == &login.notice)
        return "notice";
    if (window == &login.escape)
        return "escape";
    if (window == &login.credits)
        return "credits";
    return "?";
}

const char* NameOfTheWindow(const Ui::NewUiWindow* window, const Scenes::CharacterSelectScene::Windows& selection)
{
    if (window == &selection.bar)
        return "bar";
    if (window == &selection.create)
        return "create";
    if (window == &selection.notice)
        return "notice";
    if (window == &selection.escape)
        return "escape";
    return "?";
}

// The new UI's windows from the head, each with a * if it has the focus: what the next press reaches first.
template <typename Windows> std::string OrderOf(const Windows& windows)
{
    std::string order;
    for (const Ui::NewUiWindow* window : windows.ui.Order())
    {
        if (!window->IsOpen())
            continue;
        order += NameOfTheWindow(window, windows);
        order += windows.ui.HasTheFocus(*window) ? "* " : " ";
    }
    return order.empty() ? "-" : order;
}

std::string LoginProbe(const Scenes::LoginScene& scene)
{
    const Scenes::LoginScene::Windows windows = scene.WindowsNow();
    const FrontEnd::CreditsWindow& credits = windows.credits;
    std::string probe = std::format(
        "ui={}| login focus={} account={} password={} | group={} | notice={} | escape={} | credits {} ill={}/{}/{} "
        "rows={}{}{} bars={}/{}/{} shown={}/{}/{} names={} | quit={} next={}",
        OrderOf(windows), windows.login.Focus() == FrontEnd::LoginFocus::Account ? "account" : "password",
        windows.login.Account().Size(), windows.login.Password().Size(),
        windows.serverList.Selected() ? static_cast<int>(*windows.serverList.Selected()) : -1,
        windows.notice.Notice() ? static_cast<int>(*windows.notice.Notice()) : -1,
        windows.escape.Countdown() ? *windows.escape.Countdown() : -1, credits.IsOpen() ? "open" : "closed",
        credits.IllustrationState(), credits.Illustration(), credits.IllustrationAlpha(), credits.RowState(0),
        credits.RowState(1), credits.RowState(2), credits.BarAlpha(0), credits.BarAlpha(1), credits.BarAlpha(2),
        credits.TitleIndex(), credits.RoleIndex(), credits.NextIndex(), credits.NameIndices().size(),
        scene.WantsToQuit() ? 1 : 0, scene.Next() ? static_cast<int>(*scene.Next()) : -1);
    return probe;
}

std::string SelectionProbe(const Scenes::CharacterSelectScene& scene, const Session::ServerSession& session)
{
    const Scenes::CharacterSelectScene::Windows windows = scene.WindowsNow();
    const Protocol::FrontEnd::CharacterEntry* chosen = session.ChosenCharacter();
    return std::format(
        "ui={}| chosen={} hovered={} | bar create={} connect={} delete={} | create class={} name={} | notice={} | "
        "escape={} | waiting delete={} create={} | next={}",
        OrderOf(windows), chosen ? static_cast<int>(chosen->slot) : -1,
        windows.hovered ? static_cast<int>(*windows.hovered) : -1, windows.bar.CreateButton().Enabled() ? 1 : 0,
        windows.bar.ConnectButton().Enabled() ? 1 : 0, windows.bar.DeleteButton().Enabled() ? 1 : 0,
        static_cast<int>(windows.create.ChosenClass()), windows.create.Name().size(),
        windows.notice.Notice() ? static_cast<int>(*windows.notice.Notice()) : -1,
        windows.escape.Countdown() ? *windows.escape.Countdown() : -1, windows.waitingForTheDeletion ? 1 : 0,
        windows.waitingForTheCreation ? 1 : 0, scene.Next() ? static_cast<int>(*scene.Next()) : -1);
}

// A raw packet as hex, with the login (the account and the password in it) as its length alone.
std::string PacketHex(const Network::Packet& packet)
{
    const std::span<const std::byte> bytes = packet.Bytes();
    if (bytes.size() == LoginSize && bytes[2] == std::byte{LoginOpcode})
        return std::format("login[{}]", bytes.size());
    std::string hex;
    for (const std::byte byte : bytes)
        hex += std::format("{:02x}", static_cast<unsigned>(byte));
    return hex;
}
} // namespace

Ui::Point OnTheWindowsCanvas(Core::PixelSize screen, Render::Canvas canvas, Ui::Point areaPixel)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    const Render::CanvasTransform from = layout.Grown(canvas);
    const Render::CanvasTransform windows = layout.Grown(Render::Canvas::Scene);
    const float x = static_cast<float>(from.offsetX) + (static_cast<float>(areaPixel.x) + 0.5f) * from.magnification;
    const float y = static_cast<float>(from.offsetY) + (static_cast<float>(areaPixel.y) + 0.5f) * from.magnification;
    return Ui::Point{static_cast<int>((x - static_cast<float>(windows.offsetX)) / windows.magnification),
                     static_cast<int>((y - static_cast<float>(windows.offsetY)) / windows.magnification)};
}

// What the scene owns: the frame target, the scene and its models.
struct FrontEndScene::Owned
{
    explicit Owned(Core::PixelSize size) : target(size) {}

    FrontEndTarget target;
    FrontEnd::SingleModelLibrary loginModels;
    TriangleModels selectionModels;
    LetterMeasure measure;
    std::optional<Scenes::LoginScene> login;
    std::optional<Scenes::CharacterSelectScene> selection;
    Scenes::IScene* scene = nullptr;
    // Where each connect's bytes start, and the GameServer's serials of the connect that is open.
    std::vector<std::size_t> connectStarts;
    Network::PacketSerials gameServerSerials;
    std::size_t sentFrom = 0;
    std::size_t connectsSeen = 0;
    std::int64_t frames = 0;
};

FrontEndScene::FrontEndScene(FrontEndScreen screen, Core::PixelSize size)
    : m_screen(screen), m_size(size), m_data(TheGameData()), m_owned(std::make_unique<Owned>(size))
{
    switch (screen)
    {
    case FrontEndScreen::Login:
        WriteTextureSet(m_folder.Path(), Assets::LoginTextureSet);
        WriteTextureSet(m_folder.Path(), Assets::WindowTextureSet);
        WriteTextureSet(m_folder.Path(), Assets::CreditIllustrationSets.front());
        break;
    case FrontEndScreen::Selection:
        WriteTextureSet(m_folder.Path(), Assets::SelectionTextureSet);
        WriteTextureSet(m_folder.Path(), Assets::WindowTextureSet);
        break;
    case FrontEndScreen::Loading:
    case FrontEndScreen::WorldLoading:
        break;
    }
    auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_guiTextures,
                                                         .clock = m_guiClock,
                                                         .log = m_guiLog,
                                                         .dataRoot = RepoDataDir(),
                                                         .skins = m_skins,
                                                         .fonts = CodedLettersFor},
                                        size);
    EXPECT_TRUE(created.HasValue()) << (created.HasValue() ? "" : created.Error());
    if (created.HasValue())
        m_gui = std::move(created).Value();
    m_servers.socket.onStartConnect = [this] { m_owned->connectStarts.push_back(m_servers.socket.sent.size()); };
}

FrontEndScene::~FrontEndScene()
{
    if (m_owned->scene != nullptr)
        m_owned->scene->Leave();
}

void FrontEndScene::Start()
{
    const Scenes::SceneContext context{.dataRoot = m_folder.Path(),
                                       .textures = m_textures,
                                       .log = m_servers.log,
                                       .clock = &m_servers.clock,
                                       .cloth = &m_cloth,
                                       .input = &m_input,
                                       .world = nullptr,
                                       .textMeasure = &m_owned->measure,
                                       .gui = m_gui.get()};
    if (m_screen == FrontEndScreen::Login)
    {
        m_owned->login.emplace(context, m_data, m_owned->loginModels, &m_servers.session, "0.0.0", FixedSeed);
        m_owned->scene = &*m_owned->login;
    }
    else
    {
        m_owned->selection.emplace(context, m_data, m_owned->selectionModels, &m_servers.session);
        m_owned->scene = &*m_owned->selection;
    }
    const auto entered = m_owned->scene->Enter();
    ASSERT_TRUE(entered.HasValue()) << entered.Error();
}

Core::PixelSize FrontEndScene::Area() const
{
    return Render::ScreenLayout::For(m_size).Grown(Render::Canvas::Scene).area;
}

int FrontEndScene::BufferHeight(Render::TextureSlot slot) const
{
    const auto found = m_textures.Find(slot);
    EXPECT_TRUE(found.has_value());
    return found ? found->texture.textureHeight : 1;
}

FrontEnd::ServerListLayout FrontEndScene::ListLayout(std::size_t serverCount) const
{
    const auto line = m_textures.Find(Render::TextureSlot{0x19});
    EXPECT_TRUE(line.has_value());
    const Assets::TextureBufferSize buffer =
        line ? Assets::TextureBufferSize{line->texture.textureWidth, line->texture.textureHeight}
             : Assets::TextureBufferSize{};
    return FrontEnd::LayoutServerList(Area(), FrontEnd::DescriptionHeight(buffer), serverCount);
}

const Scenes::LoginScene& FrontEndScene::Login() const
{
    return *m_owned->login;
}

const Scenes::CharacterSelectScene& FrontEndScene::Selection() const
{
    return *m_owned->selection;
}

bool FrontEndScene::DocumentOpen(std::string_view document) const
{
    const std::string ending = std::format("/{}.rml", document);
    return std::ranges::any_of(m_gui->OpenFiles(),
                               [&ending](const Gui::GuiWindowFiles& window)
                               {
                                   return std::ranges::any_of(window.skinFiles, [&ending](const std::string& file)
                                                              { return file.ends_with(ending); });
                               });
}

void FrontEndScene::Send(const Input::InputEvent& event)
{
    if (!m_gui->Offer(event, m_input))
        m_input.Apply(event);
}

void FrontEndScene::MoveTo(Ui::Point areaPixel)
{
    const Render::CanvasTransform windows = Render::ScreenLayout::For(m_size).Grown(Render::Canvas::Scene);
    Send({.kind = Input::InputEvent::Kind::Motion,
          .x = static_cast<float>(windows.offsetX) + (static_cast<float>(areaPixel.x) + 0.5f) * windows.magnification,
          .y = static_cast<float>(windows.offsetY) + (static_cast<float>(areaPixel.y) + 0.5f) * windows.magnification});
}

std::string FrontEndScene::StepState(std::uint32_t before, std::uint32_t stepped) const
{
    return std::format("rand={:08x}+{} state={}", stepped, RandomsBetween(before, stepped),
                       static_cast<int>(m_servers.session.State()));
}

std::string FrontEndScene::NewTexts()
{
    const std::vector<std::string> drawn = m_owned->target.Texts();
    std::string texts;
    for (const std::string& text : drawn)
    {
        // The credentials stay out of the lines, whatever field draws them.
        const bool secret = text == Account || text == Password;
        texts += secret ? "<credential>|" : Escaped(text) + "|";
    }
    return texts.empty() ? "-" : texts;
}

std::string FrontEndScene::SentPackets()
{
    Owned& owned = *m_owned;
    const std::vector<std::byte>& sent = m_servers.socket.sent;
    std::string packets;
    // The bytes since the last frame, one stretch for each connection they were sent on.
    std::size_t from = owned.sentFrom;
    for (; owned.connectsSeen < owned.connectStarts.size(); ++owned.connectsSeen)
    {
        const std::size_t start = owned.connectStarts[owned.connectsSeen];
        if (start > from)
            packets += PacketsOf(std::span(sent).subspan(from, start - from));
        from = std::max(from, start);
        owned.gameServerSerials = Network::PacketSerials{};
        m_connectIndex = owned.connectsSeen;
    }
    if (sent.size() > from)
        packets += PacketsOf(std::span(sent).subspan(from));
    owned.sentFrom = sent.size();
    return packets.empty() ? " -" : packets;
}

std::string FrontEndScene::PacketsOf(std::span<const std::byte> bytes)
{
    std::string packets;
    const bool toTheGameServer = m_servers.socket.connects.size() > 1 &&
                                 m_connectIndex < m_servers.socket.connects.size() &&
                                 m_servers.socket.connects[m_connectIndex].port != ConnectServerPort;
    if (toTheGameServer)
    {
        for (const Network::Packet& packet : AsTheGameServerReceives(bytes, m_owned->gameServerSerials).packets)
            packets += " " + PacketHex(packet);
        return packets;
    }
    Network::PacketReader reader;
    reader.Feed(bytes);
    while (true)
    {
        auto next = reader.Next();
        EXPECT_TRUE(next.HasValue());
        if (!next.HasValue() || !next.Value())
            break;
        packets += " " + PacketHex(*next.Value());
    }
    return packets;
}

std::string FrontEndScene::FrameLine(std::string_view label)
{
    Owned& owned = *m_owned;
    const std::uint32_t before = m_cloth.random.State();
    static_cast<void>(m_servers.session.Poll());
    owned.scene->Step(m_input);
    m_input.ConsumeEdges();
    const std::uint32_t stepped = m_cloth.random.State();
    std::string line = std::format("{} step {}", label, StepState(before, stepped));
    m_gui->Update();
    std::string texts = "-";
    if (owned.scene->HoldsTheLastFrame())
    {
        line += " | draw held";
    }
    else
    {
        Render::Frame::SceneCanvas& canvas = owned.target.BeginFrame(std::chrono::milliseconds{40} * ++owned.frames);
        owned.scene->Render(canvas);
        owned.target.Present();
        texts = NewTexts();
        const std::uint32_t drawn = m_cloth.random.State();
        line += std::format(" | draw rand={:08x}+{} texts={}", drawn, RandomsBetween(stepped, drawn), texts);
    }
    line += " | sent" + SentPackets();
    m_servers.clock.Advance(std::chrono::milliseconds{40});
    m_guiClock.Advance(std::chrono::milliseconds{40});
    if (owned.scene->Failure())
        ADD_FAILURE() << label << ": " << *owned.scene->Failure();
    return line + " | " + FrontEndProbe(*this);
}

void FrontEndScene::Run(std::string_view label)
{
    static_cast<void>(FrameLine(label));
}

std::string FrontEndScene::Receive(std::string_view label, std::vector<std::byte> bytes)
{
    m_servers.socket.reads = {std::move(bytes)};
    return FrameLine(label);
}

RecordedCase FrontEndScene::Layer(std::string_view name)
{
    return m_owned->target.After(name, m_screen);
}

std::vector<std::string> FrontEndScene::Play(const FrontEndPress& press)
{
    std::vector<std::string> lines;
    MoveTo(press.areaPixel);
    lines.push_back(FrameLine(std::format("{} move", press.note)));
    switch (press.gesture)
    {
    case Gesture::Hover:
        lines.push_back(FrameLine(std::format("{} hover", press.note)));
        break;
    case Gesture::Left:
    case Gesture::Right:
    {
        const Input::MouseButton button =
            press.gesture == Gesture::Left ? Input::MouseButton::Left : Input::MouseButton::Right;
        Send({.kind = Input::InputEvent::Kind::ButtonDown, .button = button});
        lines.push_back(FrameLine(std::format("{} down", press.note)));
        Send({.kind = Input::InputEvent::Kind::ButtonUp, .button = button});
        lines.push_back(FrameLine(std::format("{} up", press.note)));
        break;
    }
    case Gesture::Key:
    case Gesture::CtrlKey:
    {
        const bool ctrl = press.gesture == Gesture::CtrlKey;
        if (ctrl)
            Send({.kind = Input::InputEvent::Kind::KeyDown, .key = Input::Key::CtrlLeft});
        Send({.kind = Input::InputEvent::Kind::KeyDown, .key = press.key});
        lines.push_back(FrameLine(std::format("{} keys", press.note)));
        Send({.kind = Input::InputEvent::Kind::KeyUp, .key = press.key});
        if (ctrl)
            Send({.kind = Input::InputEvent::Kind::KeyUp, .key = Input::Key::CtrlLeft});
        lines.push_back(FrameLine(std::format("{} release", press.note)));
        break;
    }
    case Gesture::Type:
    {
        Input::InputEvent event{.kind = Input::InputEvent::Kind::Text};
        event.text = press.typed;
        Send(event);
        lines.push_back(FrameLine(std::format("{} typed", press.note)));
        break;
    }
    }
    return lines;
}

std::vector<std::string> FrontEndScene::DoubleClick(Ui::Point areaPixel, std::string_view note)
{
    std::vector<std::string> lines;
    MoveTo(areaPixel);
    lines.push_back(FrameLine(std::format("{} move", note)));
    const std::array<std::pair<Input::InputEvent::Kind, const char*>, 4> events{
        {{Input::InputEvent::Kind::ButtonDown, "down"},
         {Input::InputEvent::Kind::ButtonUp, "up"},
         {Input::InputEvent::Kind::ButtonDoubleClick, "double"},
         {Input::InputEvent::Kind::ButtonUp, "second up"}}};
    for (const auto& [kind, name] : events)
    {
        Send({.kind = kind, .button = Input::MouseButton::Left});
        lines.push_back(FrameLine(std::format("{} {}", note, name)));
    }
    return lines;
}

std::vector<std::string> FrontEndScene::PlayTheScript(std::span<const FrontEndPress> script)
{
    std::vector<std::string> lines;
    for (const FrontEndPress& press : script)
    {
        for (std::string& line : Play(press))
            lines.push_back(std::move(line));
    }
    return lines;
}

std::string FrontEndProbe(const FrontEndScene& scene)
{
    switch (scene.Screen())
    {
    case FrontEndScreen::Login:
        return LoginProbe(scene.Login());
    case FrontEndScreen::Selection:
        return SelectionProbe(scene.Selection(), scene.ServersOf().session);
    case FrontEndScreen::Loading:
    case FrontEndScreen::WorldLoading:
        break;
    }
    return "-";
}

namespace
{
// One frame of a scene drawn into the target, the scene's whole batch as its layer.
RecordedCase DrawnLoading(std::string_view name, Core::PixelSize screen, FrontEndScreen kind, int progress)
{
    TemporaryFolder folder("front-end-loading");
    FakeTextureStore textures;
    RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    Kernel::WorldState world;
    Models::ClothWorld cloth{.random = Crt::CrtRandom(FixedSeed)};
    Input::InputState input;
    if (kind == FrontEndScreen::Loading)
        WriteTextureSet(folder.Path(), Assets::LoadingTextureSet);
    else
        WriteTextureSet(folder.Path(), Assets::WorldLoadingTextureSet);
    const Scenes::SceneContext context{
        .dataRoot = folder.Path(), .textures = textures, .log = log, .cloth = &cloth, .world = &world};
    FrontEndTarget target(screen);
    std::optional<Scenes::LoadingScene> loading;
    std::optional<Scenes::WorldLoadingScene> worldLoading;
    Scenes::IScene* scene = nullptr;
    if (kind == FrontEndScreen::Loading)
        scene = &loading.emplace(context);
    else
        scene = &worldLoading.emplace(context);
    const auto entered = scene->Enter();
    EXPECT_TRUE(entered.HasValue()) << (entered.HasValue() ? "" : entered.Error());
    for (int step = 0; step < progress; ++step)
        scene->Step(input);
    Render::Frame::SceneCanvas& canvas = target.BeginFrame(std::chrono::milliseconds{40});
    scene->Render(canvas);
    target.Present();
    scene->Leave();
    return target.After(name, FrontEndScreen::Loading);
}
} // namespace

std::vector<RecordedCase> DrawnSceneLayers(Core::PixelSize screen)
{
    std::vector<RecordedCase> layers;
    for (const bool withTheTexts : {true, false})
    {
        FrontEndScene scene(FrontEndScreen::Login, screen);
        if (!withTheTexts)
            scene.Data().text.reset();
        scene.Start();
        scene.Run("first");
        layers.push_back(scene.Layer(withTheTexts ? "login-first-frame" : "login-first-frame-without-text"));
    }
    for (const int progress : {0, 5, 10})
        layers.push_back(DrawnLoading(std::format("loading-{}", progress), screen, FrontEndScreen::Loading, progress));
    layers.push_back(DrawnLoading("world-loading", screen, FrontEndScreen::WorldLoading, 0));
    return layers;
}

std::vector<std::string> PreviewViewports(Core::PixelSize screen)
{
    std::vector<std::string> lines;
    const Render::CanvasTransform windows = Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene);
    Render::SpriteBatch sprites;
    sprites.Begin(screen);
    const Render::CanvasScope scope(sprites, windows);
    for (std::uint8_t characterClass = 0; characterClass < FrontEnd::CreatableClassCount; ++characterClass)
    {
        const Ui::Rect box = FrontEnd::LayoutCreateWindow(sprites.Screen(), characterClass).box;
        const glm::ivec4 viewport =
            Render::ScreenLayout::For(screen).PanelViewport(windows, FrontEnd::PreviewViewport(box, sprites.Screen()));
        lines.push_back(std::format("{}x{} class {} viewport {} {} {} {}", screen.width, screen.height,
                                    static_cast<int>(characterClass), viewport.x, viewport.y, viewport.z, viewport.w));
    }
    return lines;
}
} // namespace Client::Tests
