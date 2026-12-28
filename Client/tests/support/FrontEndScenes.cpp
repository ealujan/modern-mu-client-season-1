#include "support/FrontEndScenes.h"

#include "Data/Models/Model.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "support/PlayerActors.h"
#include "Assets/ArtSampling.h"
#include "support/RecordingSink.h"
#include "support/GuiAudit.h"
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
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "FrontEnd/ServerListWindow.h"
#include "support/BarArt.h"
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
#include "support/DocumentLedger.h"
#include "support/FixedRandom.h"
#include "support/FakeModelLibraries.h"
#include "support/GoldenDir.h"
#include "support/LetterMeasure.h"
#include "support/SceneDataFiles.h"
#include "support/SlotNamedText.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int4.hpp>

#include <algorithm>
#include <filesystem>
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
// The login's own bytes, which stay out of the lines: the credentials (its XOR32 hides them, not much). The F1 packet
// of 0x31 bytes is the only one of its size the front end sends.
constexpr std::uint8_t LoginOpcode = 0xF1;
constexpr std::size_t LoginSize = 0x31;

const Tables::GameData& TheGameData()
{
    static const Tables::GameData data = [] { return Tables::LoadGameData(RepoDataDir()).Value(); }();
    return data;
}

// What a login with its world draws and steps: a triangle on a skeleton of many bones for any model, so that the
// login's character, its arms and its effects find what they ask for. No picture of it is looked at, but its bones set
// the login's rand() counts in the cursor's recordings (data/cursor/).
class LoginBodies final : public Models::IModelLibrary
{
public:
    LoginBodies()
    {
        constexpr std::size_t Bones = 64;
        Models::SkeletonBone bone;
        bone.actions.assign(PlayerActionCount, {Models::BoneKey{}});
        m_skeleton.bones.assign(Bones, bone);
        m_skeleton.actions.assign(PlayerActionCount, {.keyCount = 1});
        Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 0}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        m_triangle.meshes.push_back(mesh);
    }

    [[nodiscard]] const Data::Models::Model* Find(Models::ModelId /*model*/) const override
    {
        return &m_triangle;
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Models::ModelId /*model*/) const override
    {
        return &m_skeleton;
    }
    [[nodiscard]] std::span<const Render::TextureSlot> MeshTextures(Models::ModelId /*model*/) const override
    {
        return m_textures;
    }

private:
    Models::Skeleton m_skeleton;
    Data::Models::Model m_triangle;
    std::array<Render::TextureSlot, 1> m_textures{Render::TextureSlot{0x300}};
};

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
          m_named(m_cacheDrawer, m_sprites), m_text(m_named, m_texts)
    {
    }

    void SetBackground(const glm::vec3& /*color*/) override {}

    Render::Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override
    {
        m_sprites.Begin(m_screen);
        m_models.Begin(Render::Pass3D{}, false);
        m_texts.clear();
        guiTextQuads.clear();
        guiArtQuads.clear();
        guiQuads.clear();
        handOffAtTheFirstGuiFlush.reset();
        m_afterTheScene.clear();
        m_pieces.clear();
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

    // Notes the texts the documents drew in a GUI list as it is flushed (front end Task 4): set by the scene.
    std::function<void(const Render::GuiDrawList&, std::vector<std::string>&)> noteGuiTexts;
    // The vertices of the documents' texts, in the order the frame flushed them (cleared with each frame).
    std::vector<DrawnVertex> guiTextQuads;
    // The vertices of the documents' art, named by the game's slot ("slot 71e"), for the loading screens (front end
    // Task 8), in the order the frame flushed them.
    std::vector<DrawnVertex> guiArtQuads;
    // The vertices of all the documents' pieces, art and texts, the art named by its slot (cleared with each frame).
    std::vector<DrawnVertex> guiQuads;
    // What the sprites' batch held at the sprite flush right before the frame's first GUI list was drawn (cleared with
    // each frame): in the selection, the batch the balloons' document comes into.
    std::optional<BatchHandOff> handOffAtTheFirstGuiFlush;

    // The texts the frame drew into the batch, in order. The GUI's (the options panel's) stay out: its letters are the
    // panel's, recorded with its own tests.
    [[nodiscard]] std::vector<std::string> Texts() const
    {
        return m_texts;
    }

    // The viewport of the last 3D pass the frame began (the create preview's, when the window is open).
    [[nodiscard]] glm::ivec4 ModelViewport() const
    {
        return m_models.Pass().viewport;
    }

    // What the frame drew after the scene's end.
    [[nodiscard]] RecordedCase After(std::string_view name) const
    {
        return RecordedCase{
            .name = std::string(name), .screen = m_screen, .vertices = m_afterTheScene, .handOff = m_handOff};
    }
    // The documents' texts the frame drew, named by their letters.
    [[nodiscard]] RecordedCase GuiTexts(std::string_view name) const
    {
        return RecordedCase{.name = std::string(name), .screen = m_screen, .vertices = guiTextQuads, .handOff = {}};
    }
    // The documents' quads the frame drew, art and texts.
    [[nodiscard]] RecordedCase GuiQuads(std::string_view name) const
    {
        return RecordedCase{.name = std::string(name), .screen = m_screen, .vertices = guiQuads, .handOff = {}};
    }
    // What each flush of the frame took, one case each.
    [[nodiscard]] std::vector<RecordedCase> Pieces(std::string_view name) const
    {
        std::vector<RecordedCase> pieces = m_pieces;
        for (std::size_t index = 0; index < pieces.size(); ++index)
            pieces[index].name = std::format("{}/{}", name, index);
        return pieces;
    }

private:
    [[nodiscard]] std::string NameOf(std::optional<Render::TextureSlot> slot) const
    {
        if (slot && slot->value >= Render::FirstTextTextureSlot.value &&
            slot->value < Render::FirstTextTextureSlot.value + Render::TextTextureSlotCount)
        {
            const std::optional<std::string> drawn = m_named.TextOf(*slot);
            return drawn ? std::format("text \"{}\"", Escaped(*drawn)) : "a text not drawn";
        }
        return slot ? std::format("slot {:x}", slot->value) : std::string{};
    }

    // The batch from its first quad after the mark (or all of it, without a mark) to now.
    void TakeTheBatch()
    {
        const std::vector<DrawnVertex> all =
            VerticesOf(m_sprites, [this](std::optional<Render::TextureSlot> slot) { return NameOf(slot); });
        const std::size_t first = m_mark.value_or(0);
        std::vector<DrawnVertex> piece;
        if (first < all.size())
            piece.assign(all.begin() + static_cast<std::ptrdiff_t>(first), all.end());
        // Step 6: over the scene only the sands come from the batch.
        for (std::size_t at = 0; m_mark && at < piece.size(); at += 6)
        {
            EXPECT_TRUE(std::ranges::any_of(Assets::SandTextureSet, [&](const auto& sand)
                                            { return piece[at].texture == std::format("slot {:x}", sand.slot); }))
                << "drawn outside the documents: " << (piece[at].texture.empty() ? "no texture" : piece[at].texture);
        }
        m_afterTheScene.insert(m_afterTheScene.end(), piece.begin(), piece.end());
        m_handOff = HandOffOf(m_sprites);
        m_pieces.push_back(
            RecordedCase{.name = {}, .screen = m_screen, .vertices = std::move(piece), .handOff = m_handOff});
        m_mark = m_mark ? std::optional<std::size_t>(0) : std::nullopt;
    }

    void FlushSprites()
    {
        m_handOffAtTheLastSpriteFlush = HandOffOf(m_sprites);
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
        if (!handOffAtTheFirstGuiFlush)
            handOffAtTheFirstGuiFlush = m_handOffAtTheLastSpriteFlush;
        if (noteGuiTexts)
            noteGuiTexts(m_gui, m_texts);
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
    RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Render::Text::TextCache m_cache;
    Render::Frame::TextCacheDrawer m_cacheDrawer;
    // Names each text slot by the string it was drawn for.
    SlotNamedText m_named;
    std::vector<std::string> m_texts;
    NotingTextDrawer m_text;
    WorldView m_world;
    std::optional<Render::Frame::SceneCanvas> m_canvas;
    std::optional<std::size_t> m_mark;
    std::vector<DrawnVertex> m_afterTheScene;
    std::vector<RecordedCase> m_pieces;
    BatchHandOff m_handOff;
    BatchHandOff m_handOffAtTheLastSpriteFlush;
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

namespace
{
// The game's slot of the art a loading document drew from GUI slot `slot`. The synthetic files of the scenes are all
// alike, so their texels cannot say which is which: the GUI loads each art once, as the document draws it, into the
// lowest free slots, so the n-th art slot of the store is the n-th image of the set (the documents draw them in the
// set's order). Which file each document names is the gui tests', over the repository's own art.
std::optional<std::uint16_t> GameSlotOfLoadingArt(const FakeTextureStore& store, Render::TextureSlot slot,
                                                  std::span<const Data::Textures::TextureSetEntry> set)
{
    std::vector<std::uint16_t> artSlots;
    for (const std::uint16_t loaded : store.loaded)
    {
        const Render::TextureSlot candidate{loaded};
        if (!IsGuiText(candidate) && store.Find(candidate) && std::ranges::find(artSlots, loaded) == artSlots.end())
            artSlots.push_back(loaded);
    }
    std::ranges::sort(artSlots);
    const auto at = std::ranges::find(artSlots, slot.value);
    if (at == artSlots.end() || static_cast<std::size_t>(at - artSlots.begin()) >= set.size())
        return std::nullopt;
    return set[static_cast<std::size_t>(at - artSlots.begin())].slot;
}
} // namespace

// What the scene owns: the frame target, the scene and its models.
struct FrontEndScene::Owned
{
    explicit Owned(Core::PixelSize size) : target(size) {}

    FrontEndTarget target;
    FrontEnd::SingleModelLibrary loginModels;
    // A login with a world takes these instead.
    LoginBodies loginBodies;
    TriangleModels selectionModels;
    LetterMeasure measure;
    std::optional<Scenes::LoginScene> login;
    std::optional<Scenes::CharacterSelectScene> selection;
    // The loading screens' own: the world they read and the scenes.
    Kernel::WorldState world;
    std::optional<Scenes::LoadingScene> loading;
    std::optional<Scenes::WorldLoadingScene> worldLoading;
    // The loading screens' set, whose slots name what their documents draw.
    std::optional<std::span<const Data::Textures::TextureSetEntry>> loadingSet;
    Scenes::IScene* scene = nullptr;
    // Where each connect's bytes start, and the GameServer's serials of the connect that is open.
    std::vector<std::size_t> connectStarts;
    Network::PacketSerials gameServerSerials;
    std::size_t sentFrom = 0;
    std::size_t connectsSeen = 0;
    std::int64_t frames = 0;
};

// The art the documents read: the repository's, except for the loading screens, whose recording was made on the art the
// scene's own folder holds (front end Task 8).
std::filesystem::path FrontEndScene::DataOfTheGui(FrontEndScreen screen) const
{
    const bool loading = screen == FrontEndScreen::Loading || screen == FrontEndScreen::WorldLoading;
    return loading ? m_folder.Path() : RepoDataDir();
}

FrontEndScene::FrontEndScene(FrontEndScreen screen, Core::PixelSize size, std::string skin)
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
        WriteTextureSet(m_folder.Path(), Assets::LoadingTextureSet);
        m_owned->loadingSet = std::span<const Data::Textures::TextureSetEntry>(Assets::LoadingTextureSet);
        break;
    case FrontEndScreen::WorldLoading:
        WriteTextureSet(m_folder.Path(), Assets::WorldLoadingTextureSet);
        m_owned->loadingSet = std::span<const Data::Textures::TextureSetEntry>(Assets::WorldLoadingTextureSet);
        break;
    }
    auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_guiTextures,
                                                         .clock = m_guiClock,
                                                         .log = m_guiLog,
                                                         .dataRoot = DataOfTheGui(m_screen),
                                                         .skins = m_skins,
                                                         .skin = std::move(skin),
                                                         .fonts = CodedLettersFor,
                                                         .artSampling = Assets::SamplingOfArt},
                                        size);
    EXPECT_TRUE(created.HasValue()) << (created.HasValue() ? "" : created.Error());
    if (created.HasValue())
        m_gui = std::move(created).Value();
    m_servers.socket.onStartConnect = [this] { m_owned->connectStarts.push_back(m_servers.socket.sent.size()); };
    // The documents' texts, in the order they are drawn, as the ported drawer's were: what each letter box of the
    // season1 texts holds (the straight text slots; the options panel's own are not).
    m_owned->target.noteGuiTexts = [this](const Render::GuiDrawList& list, std::vector<std::string>& texts)
    {
        constexpr std::size_t First = Render::FirstGuiStraightTextTextureSlot.value;
        DocumentLedger::Note(list);
        for (const Render::GuiDrawCommand& command : list.Commands())
            if (command.texture)
                m_guiSlots.push_back(command.texture->value);
        const std::vector<DrawnVertex> flushed = VerticesOf(
            list,
            [this](std::optional<Render::TextureSlot> slot) -> std::string
            {
                if (!slot)
                    return {};
                if (!IsGuiText(*slot) && m_owned->loadingSet)
                {
                    const std::optional<std::uint16_t> game =
                        GameSlotOfLoadingArt(m_guiTextures, *slot, *m_owned->loadingSet);
                    return game ? std::format("slot {:x}", *game) : "art not in the set";
                }
                if (!IsGuiText(*slot))
                    return std::format("slot {}", slot->value);
                const std::optional<Data::Textures::LoadedTexture> found = m_guiTextures.Find(*slot);
                return found ? std::format("text \"{}\"", Escaped(DecodedText(found->texture))) : "a text not drawn";
            });
        for (const DrawnVertex& vertex : flushed)
        {
            m_owned->target.guiQuads.push_back(vertex);
            if (!vertex.texture.empty() && !vertex.texture.starts_with("slot ") &&
                vertex.texture != "art not in the set")
                m_owned->target.guiTextQuads.push_back(vertex);
            else if (!vertex.texture.empty())
                m_owned->target.guiArtQuads.push_back(vertex);
        }
        // A text wider than a letter box has several: each box is noted as the text it holds.
        for (const Render::GuiDrawCommand& command : list.Commands())
        {
            if (!command.texture || command.texture->value < First ||
                command.texture->value >= First + Render::GuiStraightTextTextureSlotCount)
                continue;
            const std::optional<Data::Textures::LoadedTexture> found = m_guiTextures.Find(*command.texture);
            if (!found)
                continue;
            std::string decoded = DecodedText(found->texture);
            if (!decoded.empty())
                texts.push_back(std::move(decoded));
        }
    };
}

FrontEndScene::~FrontEndScene()
{
    if (m_owned->scene != nullptr)
        m_owned->scene->Leave();
}

void FrontEndScene::Start()
{
    if (m_screen == FrontEndScreen::Loading || m_screen == FrontEndScreen::WorldLoading)
    {
        // As the loading scenes' tests make them (no clock, input or session), with the host that draws their
        // documents.
        m_cloth.random = Crt::CrtRandom(FixedSeed);
        const Scenes::SceneContext loadingContext{.dataRoot = m_folder.Path(),
                                                  .textures = m_textures,
                                                  .log = m_servers.log,
                                                  .cloth = &m_cloth,
                                                  .world = &m_owned->world,
                                                  .gui = m_gui.get()};
        if (m_screen == FrontEndScreen::Loading)
            m_owned->scene = &m_owned->loading.emplace(loadingContext);
        else
            m_owned->scene = &m_owned->worldLoading.emplace(loadingContext);
        const auto loaded = m_owned->scene->Enter();
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        return;
    }
    // A login with a world loads the login's world, which the scene's own folder does not hold.
    const bool loadsItsWorld = m_lendsTheWorld && m_screen == FrontEndScreen::Login;
    const Scenes::SceneContext context{.dataRoot = loadsItsWorld ? RepoDataDir() : m_folder.Path(),
                                       .textures = m_textures,
                                       .log = m_servers.log,
                                       .clock = &m_servers.clock,
                                       .cloth = &m_cloth,
                                       .input = m_cursor ? &m_input : nullptr,
                                       .world = m_lendsTheWorld ? &m_owned->world : nullptr,
                                       .textMeasure = &m_owned->measure,
                                       .gui = m_gui.get()};
    if (m_screen == FrontEndScreen::Login)
    {
        const Models::IModelLibrary& loginModels =
            m_lendsTheWorld ? static_cast<const Models::IModelLibrary&>(m_owned->loginBodies) : m_owned->loginModels;
        m_owned->login.emplace(context, m_data, loginModels, &m_servers.session, "0.0.0", FixedSeed);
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

glm::ivec4 FrontEndScene::LastModelViewport() const
{
    return m_owned->target.ModelViewport();
}

int FrontEndScene::BufferHeight(Render::TextureSlot slot) const
{
    const auto found = m_textures.Find(slot);
    EXPECT_TRUE(found.has_value());
    return found ? found->texture.textureHeight : 1;
}

FrontEnd::ServerListLayout FrontEndScene::ListLayout(std::size_t serverCount) const
{
    const auto line = m_textures.Find(DescriptionLineSlot);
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

void FrontEndScene::MoveTo(Ui::Point areaPixel, Render::Canvas canvas)
{
    const Render::CanvasTransform from = Render::ScreenLayout::For(m_size).Grown(canvas);
    Send({.kind = Input::InputEvent::Kind::Motion,
          .x = static_cast<float>(from.offsetX) + (static_cast<float>(areaPixel.x) + 0.5f) * from.magnification,
          .y = static_cast<float>(from.offsetY) + (static_cast<float>(areaPixel.y) + 0.5f) * from.magnification});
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

std::string FrontEndScene::StepFrame()
{
    Owned& owned = *m_owned;
    const std::uint32_t before = m_cloth.random.State();
    if (m_screen == FrontEndScreen::Login || m_screen == FrontEndScreen::Selection)
        static_cast<void>(m_servers.session.Poll());
    owned.scene->Step(m_input);
    m_input.ConsumeEdges();
    const std::uint32_t stepped = m_cloth.random.State();
    m_stepRands = RandomsBetween(before, stepped);
    return StepState(before, stepped);
}

// The frame's draw: the scene's, unless it holds the last one. Returns the line's draw field.
std::string FrontEndScene::DrawFrame()
{
    Owned& owned = *m_owned;
    const std::uint32_t before = m_cloth.random.State();
    m_drawRands = 0;
    if (owned.scene->HoldsTheLastFrame())
        return "draw held";
    Render::Frame::SceneCanvas& canvas = owned.target.BeginFrame(std::chrono::milliseconds{40} * ++owned.frames);
    owned.scene->Render(canvas);
    owned.target.Present();
    for (const std::string& found : PortedDrawingOfTheFrontEnd(owned.target.After("audit").vertices))
        ADD_FAILURE() << "drawn outside the documents: " << found;
    const std::string texts = NewTexts();
    const std::uint32_t drawn = m_cloth.random.State();
    m_drawRands = RandomsBetween(before, drawn);
    return std::format("draw rand={:08x}+{} texts={}", drawn, m_drawRands, texts);
}

void FrontEndScene::StepOnly()
{
    static_cast<void>(StepFrame());
}

void FrontEndScene::DrawOnly()
{
    static_cast<void>(DrawFrame());
}

std::string FrontEndScene::LastRands() const
{
    return std::format("step +{} draw +{}", m_stepRands, m_drawRands);
}

std::string FrontEndScene::FrameLine(std::string_view label)
{
    Owned& owned = *m_owned;
    std::string line = std::format("{} step {}", label, StepFrame());
    m_gui->Update();
    line += " | " + DrawFrame();
    line += " | sent" + SentPackets();
    m_servers.clock.Advance(std::chrono::milliseconds{40});
    m_guiClock.Advance(std::chrono::milliseconds{40});
    if (owned.scene->Failure())
        ADD_FAILURE() << label << ": " << *owned.scene->Failure();
    return line + " | " + FrontEndProbe(*this);
}

Kernel::WorldState& FrontEndScene::World()
{
    return m_owned->world;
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

std::vector<std::string> FrontEndScene::ReceiveAndPress(std::string_view label, std::vector<std::byte> bytes,
                                                        const FrontEndPress& press)
{
    std::vector<std::string> lines;
    MoveTo(press.areaPixel, press.canvas);
    lines.push_back(FrameLine(std::format("{} move", label)));
    Send({.kind = Input::InputEvent::Kind::ButtonDown, .button = Input::MouseButton::Left});
    lines.push_back(Receive(std::format("{} down with the reply", label), std::move(bytes)));
    Send({.kind = Input::InputEvent::Kind::ButtonUp, .button = Input::MouseButton::Left});
    lines.push_back(FrameLine(std::format("{} up", label)));
    return lines;
}

RecordedCase FrontEndScene::Layer(std::string_view name)
{
    RecordedCase layer = m_owned->target.After(name);
    // The loading screens' documents draw their art on the GUI's list: it is the layer, in the game's slots.
    if (m_screen == FrontEndScreen::Loading || m_screen == FrontEndScreen::WorldLoading)
        layer.vertices = m_owned->target.guiArtQuads;
    return layer;
}

void FrontEndScene::SendTheLeftButton(bool down)
{
    Send({.kind = down ? Input::InputEvent::Kind::ButtonDown : Input::InputEvent::Kind::ButtonUp,
          .button = Input::MouseButton::Left});
}

std::optional<BatchHandOff> FrontEndScene::HandOffAtTheFirstGuiFlush() const
{
    return m_owned->target.handOffAtTheFirstGuiFlush;
}

RecordedCase FrontEndScene::GuiQuads(std::string_view name)
{
    return m_owned->target.GuiQuads(name);
}

RecordedCase FrontEndScene::GuiTexts(std::string_view name)
{
    return m_owned->target.GuiTexts(name);
}

std::vector<RecordedCase> FrontEndScene::Pieces(std::string_view name)
{
    return m_owned->target.Pieces(name);
}

std::vector<std::string> FrontEndScene::Play(const FrontEndPress& press)
{
    std::vector<std::string> lines;
    MoveTo(press.areaPixel, press.canvas);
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
    case Gesture::Text:
    case Gesture::Wheel:
    case Gesture::Drag:
    case Gesture::Held:
        ADD_FAILURE() << "the front end's scripts type with Gesture::Type and neither turn, drag nor hold: "
                      << press.note;
        break;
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
