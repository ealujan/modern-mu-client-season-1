#include "Hud/MapBannerView.h"
#include "support/CursorScenes.h"

#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "FrontEnd/SelectionInventory.h"
#include "Hud/GameHud.h"
#include "Hud/MapBanner.h"
#include "Hud/ModuleStates.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Network/Packet.h"
#include "Ui/Widget.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Session/SessionContexts.h"
#include "Session/RuntimeStates.h"
#include "Ui/CursorView.h"
#include "Ui/GameCursor.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/CursorArt.h"
#include "support/FrontEndScenes.h"
#include "support/FrontEndScripts.h"
#include "support/GuiParity.h"
#include "support/GameHudContexts.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingTextDrawer.h"
#include "support/TemporaryFolder.h"
#include "support/ViewportPackets.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The frames that settle a teleport and a viewport packet before the mouse reads them.
constexpr int TeleportFrames = 6;
constexpr int ViewportFrames = 10;
// After a teleport, until the hero can walk.
constexpr int SettleFrames = 20;
// The keys of the actors of the states.
constexpr std::uint16_t MonsterKey = 0x0123;
constexpr std::uint16_t PlayerKey = 0x0124;
constexpr std::uint16_t NpcKey = 0x0125;
constexpr std::uint8_t MonsterType = 3;
constexpr std::uint8_t NpcType = 253;

// A screen point for each of the two screens, found by sweeping the mouse over the scene and reading the targets.
struct Spot
{
    glm::vec2 full{};
    glm::vec2 xga{};
};

constexpr Spot Ground{{800.0f, 450.0f}, {400.0f, 300.0f}};
// The town's actors stand at (138, 125), three cells east of the hero.
constexpr Spot TownNpc{{1260.0f, 560.0f}, {720.0f, 400.0f}};
constexpr Spot TownActor{{1240.0f, 580.0f}, {700.0f, 400.0f}};
constexpr Spot TownItem{{1260.0f, 580.0f}, {720.0f, 400.0f}};
// The same item with the inventory open.
constexpr Spot TownItemByTheInventory{{1248.0f, 576.0f}, {703.0f, 404.0f}};
// The same item with the warehouse and the inventory open.
constexpr Spot TownItemByTheWarehouse{{1248.0f, 576.0f}, {703.0f, 404.0f}};
// The field's and the siege's, three cells east of the hero too.
constexpr Spot FieldMonster{{1240.0f, 600.0f}, {700.0f, 420.0f}};
constexpr Spot FieldPlayer{{1240.0f, 580.0f}, {700.0f, 400.0f}};
constexpr Spot SiegeMonster{{1200.0f, 620.0f}, {680.0f, 440.0f}};
// Lorencia's objects of types 0x91 (from (124, 127)) and 0x85 (from (121, 111)).
constexpr Spot SitObject{{640.0f, 740.0f}, {280.0f, 520.0f}};
constexpr Spot LeanObject{{1040.0f, 440.0f}, {580.0f, 320.0f}};

struct Cell
{
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};
constexpr Cell Field{175, 125};
constexpr Cell FieldBeside{178, 125};
constexpr Cell TownBeside{138, 125};
constexpr Cell Siege{100, 100};
constexpr Cell SiegeBeside{103, 100};
constexpr Cell SitFrom{124, 127};
constexpr Cell LeanFrom{121, 111};

// The inventory's points (the Right canvas): its first cell and its repair button.
constexpr glm::vec2 FirstCellPoint{475.0f, 210.0f};
// The cell of slot 14.
constexpr glm::vec2 FruitCellPoint{515.0f, 210.0f};
constexpr glm::vec2 RepairButtonPoint{510.0f, 407.0f};
// The warehouse's keypad button (the Right canvas).
constexpr glm::vec2 KeypadButtonPoint{398.0f, 402.0f};
// The bar's commands button and its AG gauge (the Hud canvas).
constexpr glm::vec2 CommandsButtonPoint{32.0f, 443.0f};
constexpr glm::vec2 OnTheBarPoint{558.0f, 455.0f};

std::uint32_t Normal(std::uint32_t bits)
{
    return bits == 0x80000000u ? 0u : bits;
}

// One of the watched pieces the frame drew: the GUI's flush that holds it, and its quad.
struct DrawnQuad
{
    std::size_t event = 0;
    std::vector<DrawnVertex> vertices;
};

// The quads of one GUI command, in the batch's fan order.
std::vector<DrawnVertex> VerticesOfTheCommand(const RecordedGuiCommand& command, std::size_t first,
                                              const std::string& texture)
{
    std::vector<DrawnVertex> vertices;
    for (std::size_t corner = first; corner < first + 6; ++corner)
    {
        const Render::GuiVertex& vertex = command.vertices[command.indices[corner]];
        const glm::vec2 position = vertex.position + command.command.translation;
        const float y = Render::UsesSpriteSpace(command.command.blend) ? -position.y : position.y;
        vertices.push_back({.bits = {Normal(Math::Bits(position.x)), Normal(Math::Bits(y)),
                                     Normal(Math::Bits(vertex.uv.x)), Normal(Math::Bits(vertex.uv.y))},
                            .color = {Math::Bits(vertex.color.r), Math::Bits(vertex.color.g),
                                      Math::Bits(vertex.color.b), Math::Bits(vertex.color.a)},
                            .texture = texture,
                            .blend = command.command.blend});
    }
    return vertices;
}

// A seam of the frame (a point where the batch can be read): how many of the piece's quads had been drawn, and the
// batch there.
struct Seam
{
    std::size_t events = 0;
    BatchHandOff handOff{};
    std::size_t quads = 0;
};

// The game scene with the pieces' seams read at every flush and GUI point of its frames.
class CursorScene final : public GuiScene
{
public:
    Scenes::GameChatTables ChatTables() override
    {
        return Scenes::GameChatTables{.setOptions = &m_data->itemSets->options, .itemSetTables = &*m_data->itemSets};
    }

    explicit CursorScene(Core::PixelSize screen) : GuiScene(screen) {}
    void TestBody() override {}
    using GuiScene::Send;

    // SetUp's steps with the failures of the running test.
    bool Start()
    {
        SetUp();
        if (::testing::Test::HasFatalFailure())
            return false;
        WatchTheSeams();
        return true;
    }
    void Stop()
    {
        TearDown();
    }

    // Which of the frame's pieces the state is about: the cursors or the banner.
    void WatchTheBanner()
    {
        m_watchBanner = true;
    }

    // --- openers: the server's packets and the player's inputs ---
    void Place(Cell cell, std::uint8_t map = 0)
    {
        Teleport(map, cell.x, cell.y);
        Frames(TeleportFrames);
    }
    void Monster(Cell cell, std::uint16_t key = MonsterKey, std::uint8_t type = MonsterType)
    {
        const std::array<MonsterRecordBytes, 1> records{
            {{.key = key, .typeLow = type, .x = cell.x, .y = cell.y, .targetX = cell.x, .targetY = cell.y}}};
        Put(MonstersPacket(records));
    }
    void Npc(Cell cell)
    {
        Monster(cell, NpcKey, NpcType);
    }
    void Player(Cell cell)
    {
        const std::array<ViewportPlayerRecord, 1> records{
            {{.key = PlayerKey, .x = cell.x, .y = cell.y, .name = "Otro", .targetX = cell.x, .targetY = cell.y}}};
        Put(ViewportPlayersPacket(records));
    }
    void FloorItem(Cell cell)
    {
        Receive(Bytes({0xc2, 0x00, 0x10, 0x20, 1, 0x80, 0x05, cell.x, cell.y, 0x03, 0x00, 0x2c, 0, 0, 0, 0}));
        Frames(ViewportFrames);
    }
    // F3 05: level 50, which the repair button asks for (0x5a4f34; the fruit asks for 10).
    void Level()
    {
        Receive(Bytes({0xc1, 0x12, 0xf3, 0x05, 50, 0, 0, 0, 100, 0, 100, 0, 0, 0, 0, 0, 0, 0}));
        EXPECT_EQ(World().OwnCharacter().level, 50);
    }
    // C3 30 with 2: the warehouse opens (and the inventory with it).
    void TheWarehouse()
    {
        Receive(Bytes({0xc1, 0x04, 0x30, 0x02}));
        Frames(2);
    }
    // F3 10: the inventory's list with one item in its first cell (slot 12): the sword worn down, or the fruit
    // (0x1a0f).
    void Give(bool fruit)
    {
        const std::uint8_t type = fruit ? 0x0f : 0x00;
        const std::uint8_t high = fruit ? 0xd0 : 0x00;
        Receive(Bytes({0xc2, 0x00, 0x0e, 0xf3, 0x10, 0x01, 12, type, 0, 1, 0, 0, high, 0}));
        Frames(2);
    }
    // The same list with both: the sword in the first cell and the fruit two cells to its right (slot 14).
    void GiveBoth()
    {
        Receive(
            Bytes({0xc2, 0x00, 0x16, 0xf3, 0x10, 0x02, 12, 0x00, 0, 1, 0, 0, 0x00, 0, 14, 0x0f, 0, 1, 0, 0, 0xd0, 0}));
        Frames(2);
    }
    void Point(glm::vec2 pixel)
    {
        MoveToPixel(pixel.x, pixel.y);
    }
    // The mouse there for a frame: the pick reads the position of the frame before.
    void Point(const Spot& spot)
    {
        Point(Screen().width == 1920 ? spot.full : spot.xga);
        Frames(1);
    }
    void PointOn(glm::vec2 reference, Render::Canvas canvas)
    {
        MoveTo(reference.x, reference.y, canvas);
    }
    void Down(Input::MouseButton button = Input::MouseButton::Left)
    {
        Button(button, true);
    }
    // The raw button, which the cursor reads and a dialog's step leaves as it is.
    [[nodiscard]] bool LeftButtonDown() const
    {
        return m_input.MouseMessages().leftDown;
    }
    void Up(Input::MouseButton button = Input::MouseButton::Left)
    {
        Button(button, false);
    }
    void Click(Input::MouseButton button = Input::MouseButton::Left)
    {
        Down(button);
        Frames(1);
        Up(button);
        Frames(1);
    }
    void Press(Input::Key key)
    {
        Send({.kind = Input::InputEvent::Kind::KeyDown, .key = key});
        Frames(1);
        Send({.kind = Input::InputEvent::Kind::KeyUp, .key = key});
        Frames(1);
    }
    void OpenTheInventory()
    {
        Point(Ground);
        Press(Input::Key::I);
    }
    void ClickOn(glm::vec2 reference, Render::Canvas canvas, Input::MouseButton button = Input::MouseButton::Left)
    {
        PointOn(reference, canvas);
        Frames(1);
        Click(button);
    }
    void Frames(int count)
    {
        for (int frame = 0; frame < count; ++frame)
            static_cast<void>(Frame("frame"));
    }
    // A frame's line, with its seams; the probe is read after the frame.
    std::string Frame(std::string_view label, const Probe& probe = {})
    {
        m_seams.clear();
        return FrameLine(label, probe);
    }
    // The steps at 60 a second (ADR 0030): a drawn frame's amounts are 16/45 of the original's.
    void RunAtSixty()
    {
        m_time = Kernel::StepTime(Kernel::StepRate::Sixty);
    }
    // Whether the 3D was flushed between the first and the second cursor of the last frame.
    [[nodiscard]] bool ModelsBetweenTheCursors() const
    {
        const std::vector<DrawnQuad> quads = WatchedQuads();
        if (quads.size() < 2)
            return false;
        const auto& events = m_target.frames.back().events;
        return std::any_of(events.begin() + static_cast<std::ptrdiff_t>(quads[0].event),
                           events.begin() + static_cast<std::ptrdiff_t>(quads[1].event),
                           [](const FrameEvent& event) { return event.kind == FrameEvent::Kind::Models; });
    }
    // Whether the last thing the last frame drew is a cursor's document.
    [[nodiscard]] bool TheCursorIsTheLastThingDrawn() const
    {
        const auto& events = m_target.frames.back().events;
        const auto last = std::find_if(events.rbegin(), events.rend(),
                                       [](const FrameEvent& event)
                                       {
                                           return !event.guiCommands.empty() || !event.modelCommands.empty() ||
                                                  event.kind == FrameEvent::Kind::Quad ||
                                                  event.kind == FrameEvent::Kind::Text;
                                       });
        return last != events.rend() && IsTheCursorsOrTheBanners(*last);
    }
    // The clock moved until the next draw's satisfies `wanted` (its milliseconds).
    void AdvanceUntil(const std::function<bool(float)>& wanted)
    {
        for (int tries = 0; tries < 10000; ++tries)
        {
            const auto now = std::chrono::duration<double, std::milli>(m_clock.Now()).count();
            if (wanted(static_cast<float>(now)))
                return;
            m_clock.Advance(std::chrono::milliseconds{1});
        }
        ADD_FAILURE() << "no clock satisfies the state";
    }
    void Advance(std::chrono::milliseconds time)
    {
        m_clock.Advance(time);
    }

    // The view and, over a batch left additive and grey, what ShowTheGameCursor leaves: the HUD's context as the
    // frame just drawn built it.
    void ShowTheCursorOfTheLastFrame(DrawnFrame& drawn)
    {
        Render::SpriteBatch sprites;
        sprites.Begin(Screen());
        sprites.SetBlend(Render::BlendMode::Additive);
        sprites.SetColor(Render::Color{0.5f, 0.5f, 0.5f, 0.5f});
        sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
        sprites.Restart();
        Crt::CrtRandom random;
        std::optional<Audio::SoundId> sound;
        RecordingTextDrawer text(sprites);
        Ui::GameHudContext context = HudContextOf(*m_world, random, sound, sprites, text);
        context.mouse = Ui::MouseInReferenceUnits(m_input, Screen());
        context.leftDown = m_input.MouseMessages().leftDown;
        context.controlDown = m_input.IsDown(Input::Key::Ctrl);
        context.worldClock =
            static_cast<float>(std::chrono::duration<double, std::milli>(m_target.frames.back().clock).count());
        const Ui::CursorPorts ports{.show = [&drawn](const Ui::CursorView& view) { drawn.view = view; }};
        Hud::ModuleStates states = Session::HudModuleStatesOf(*m_world);
        states.cursor = &ports;
        const auto shown = Hud::ShowTheGameCursor(context, states);
        EXPECT_TRUE(shown.HasValue()) << shown.Error();
        EXPECT_TRUE(sprites.Vertices().empty()) << "with a port, nothing is drawn";
        drawn.shown = HandOffOf(sprites);
    }

    // A draw with no step's checks: a frame whose scene fails.
    std::string FailedDraw()
    {
        Step();
        Draw();
        return m_scene->Failure().value_or("-");
    }

    Kernel::WorldState& MutableWorld()
    {
        return *m_world;
    }
    [[nodiscard]] Hud::MapBanner& Banner()
    {
        return m_world->Hud().mapBanner;
    }

    // The watched quads of the last frame, each a piece with the seams around it.
    [[nodiscard]] std::vector<DrawnPiece> Pieces(std::string_view name) const
    {
        const std::vector<DrawnQuad> quads = WatchedQuads();
        const std::vector<Seam> seams = PortedSeams(quads);
        std::vector<DrawnPiece> pieces;
        for (const DrawnQuad& quad : quads)
        {
            DrawnPiece piece;
            piece.drawn.name = std::string(name);
            piece.drawn.screen = Screen();
            piece.drawn.vertices = quad.vertices;
            Fill(piece, pieces.size(), seams);
            pieces.push_back(std::move(piece));
        }
        // Without a seam after it, a piece's batch is read at the frame's end: the last one's there is seen; an earlier
        // one's is only what the end holds (the next piece sets the whole batch again), and stays unseen.
        for (std::size_t index = 0; index < pieces.size(); ++index)
        {
            DrawnPiece& piece = pieces[index];
            if (piece.outSeen)
                continue;
            piece.drawn.handOff = HandOffOf(m_target.Sprites());
            piece.outSeen = index + 1 == pieces.size();
        }
        return pieces;
    }
    // The seams before the last frame's first watched quad.
    [[nodiscard]] std::size_t SeamsBeforeTheQuad() const
    {
        const std::vector<Seam> seams = PortedSeams(WatchedQuads());
        return static_cast<std::size_t>(std::ranges::count_if(seams, [](const Seam& seam) { return seam.quads == 0; }));
    }
    // A piece that drew nothing: the batch at the two seams where it stands, after `before` seams of the frame.
    [[nodiscard]] DrawnPiece Silent(std::string_view name, std::size_t before) const
    {
        DrawnPiece piece;
        piece.drawn.name = std::string(name);
        piece.drawn.screen = Screen();
        const std::vector<Seam> seams = PortedSeams(WatchedQuads());
        if (before == 0 || before >= seams.size())
        {
            ADD_FAILURE() << name << ": " << seams.size() << " seams, " << before << " before the piece";
            return piece;
        }
        piece.in = seams[before - 1].handOff;
        piece.drawn.handOff = seams[before].handOff;
        piece.inSeen = piece.outSeen = true;
        return piece;
    }

protected:
    // The character selection empties the grids, and a new world's chaos box looks full (its ids are 0): with it the
    // inventory does not close. The rand() is a scratch one, so the scene's stays where it was.
    void TheWorld() override
    {
        Crt::CrtRandom scratch;
        FrontEnd::ClearSelectionInventory(*m_world, m_world->States().chaosMix, scratch);
    }

private:
    // The quads of the last frame's GUI flushes that are the watched art's.
    [[nodiscard]] std::vector<DrawnQuad> WatchedQuads() const
    {
        std::vector<DrawnQuad> quads;
        const auto& events = m_target.frames.back().events;
        for (std::size_t index = 0; index < events.size(); ++index)
        {
            for (const RecordedGuiCommand& command : events[index].guiCommands)
            {
                if (!command.command.texture || !m_art.SlotOf(m_guiTextures, *command.command.texture))
                    continue;
                const std::string name = CursorArtName(m_art, m_guiTextures, command.command.texture);
                if (name.starts_with("banner-") != m_watchBanner)
                    continue;
                for (std::size_t first = 0; first + 6 <= command.indices.size(); first += 6)
                    quads.push_back({index, VerticesOfTheCommand(command, first, name)});
            }
        }
        return quads;
    }

    // The seams the recording's frames had: without the two each document's turn adds (its flush of the 2D and its
    // GUI point), each with how many of the watched quads were drawn before it.
    [[nodiscard]] std::vector<Seam> PortedSeams(const std::vector<DrawnQuad>& quads) const
    {
        std::vector<Seam> seams = m_seams;
        const auto& events = m_target.frames.back().events;
        for (std::size_t index = events.size(); index-- > 0;)
        {
            if (events[index].kind != FrameEvent::Kind::GuiFlush || !IsTheCursorsOrTheBanners(events[index]))
                continue;
            const auto after = std::ranges::find_if(seams, [index](const Seam& seam) { return seam.events > index; });
            if (after - seams.begin() >= 2)
                seams.erase(after - 2, after);
        }
        for (Seam& seam : seams)
        {
            seam.quads = static_cast<std::size_t>(
                std::ranges::count_if(quads, [&seam](const DrawnQuad& quad) { return quad.event < seam.events; }));
        }
        return seams;
    }

    [[nodiscard]] bool IsTheCursorsOrTheBanners(const FrameEvent& event) const
    {
        return std::ranges::any_of(
            event.guiCommands, [this](const RecordedGuiCommand& command)
            { return command.command.texture && m_art.SlotOf(m_guiTextures, *command.command.texture).has_value(); });
    }

    static void Fill(DrawnPiece& piece, std::size_t index, const std::vector<Seam>& seams)
    {
        for (const Seam& seam : seams)
        {
            if (seam.quads == index)
            {
                piece.in = seam.handOff;
                piece.inSeen = true;
            }
            if (seam.quads == index + 1 && !piece.outSeen)
            {
                piece.drawn.handOff = seam.handOff;
                piece.outSeen = true;
            }
        }
    }

    void NoteASeam()
    {
        m_seams.push_back({m_target.frames.back().events.size(), HandOffOf(m_target.Sprites())});
    }

    void WatchTheSeams()
    {
        m_target.onFlush = [this](const Render::SpriteBatch&) { NoteASeam(); };
        m_target.onFlushModels = [this](const Render::SpriteBatch&) { NoteASeam(); };
        auto recorded = m_target.onGui;
        m_target.onGui = [this, recorded](const Render::GuiDrawList& list)
        {
            NoteASeam();
            recorded(list);
        };
    }

    void Put(const Network::Packet& packet)
    {
        Receive(std::vector<std::byte>(packet.Bytes().begin(), packet.Bytes().end()));
        Frames(ViewportFrames);
    }

    BarArt m_art = CursorDocumentsArt();
    bool m_watchBanner = false;
    std::vector<Seam> m_seams;
};

// --------------------------------------------------------------------------------------------------------------------
// The game's cursor states.

struct GameState
{
    std::string_view name;
    void (*reach)(CursorScene& scene);
};

void AtTheGround(CursorScene& scene)
{
    scene.Point(Ground);
}

void Pressed(CursorScene& scene)
{
    scene.Point(Ground);
    scene.Frames(1);
    scene.Down();
}

// 0x2205 reads hud.pushCursor, which nothing in the client writes: set by hand.
void DontMove(CursorScene& scene)
{
    scene.MutableWorld().Hud().pushCursor = 1;
    Pressed(scene);
}

// The warehouse (C3 30 with 2) and its keypad button, then the mouse on a floor item: the keypad's step returns early
// and leaves the mouse off the UI, so the item is picked.
void KeypadOverAnItem(CursorScene& scene)
{
    scene.FloorItem(TownBeside);
    scene.TheWarehouse();
    scene.ClickOn(KeypadButtonPoint, Render::Canvas::Right);
    scene.Point(TownItemByTheWarehouse);
}

void OverAnItem(CursorScene& scene)
{
    scene.FloorItem(TownBeside);
    scene.Point(TownItem);
}

template <int Index> void Talking(CursorScene& scene)
{
    scene.Npc(TownBeside);
    scene.Point(TownNpc);
    scene.Frames(1);
    // ftol(T * 0.01) % 6, in the middle of its 100 ms.
    scene.AdvanceUntil(
        [](float now)
        {
            const auto frame = static_cast<std::int32_t>(static_cast<double>(now) * static_cast<double>(0.01f)) % 6;
            return frame == Index && std::fmod(now, 100.0f) > 40.0f && std::fmod(now, 100.0f) < 60.0f;
        });
}

void Leaning(CursorScene& scene)
{
    scene.Place(LeanFrom);
    scene.Point(LeanObject);
}

void Sitting(CursorScene& scene)
{
    scene.Place(SitFrom);
    scene.Point(SitObject);
}

void Attacking(CursorScene& scene)
{
    scene.Place(Field);
    scene.Monster(FieldBeside);
    scene.Point(FieldMonster);
}

void AttackingInTheSiege(CursorScene& scene)
{
    scene.Place(Siege, 30);
    scene.Monster(SiegeBeside);
    scene.Point(SiegeMonster);
}

void ChosenNotAttackable(CursorScene& scene)
{
    scene.Place(Field);
    scene.Player(FieldBeside);
    scene.Point(FieldPlayer);
}

// The monster attacked (auto attack keeps it chosen), then the mouse on the bar.
void ChosenOverTheUi(CursorScene& scene)
{
    Attacking(scene);
    scene.Frames(1);
    scene.Click();
    scene.Frames(4);
    scene.PointOn(OnTheBarPoint, Render::Canvas::Hud);
}

// A monster, which would be attackable outside the safe zone.
void ChosenInTheSafeZone(CursorScene& scene)
{
    scene.Monster(TownBeside);
    scene.Point(TownActor);
}

void OpenTheCommands(CursorScene& scene)
{
    scene.ClickOn(CommandsButtonPoint, Render::Canvas::Hud);
}

void Commands(CursorScene& scene)
{
    scene.Place(Field);
    OpenTheCommands(scene);
    scene.Point(FieldPlayer);
}

void CommandsWithAChosen(CursorScene& scene)
{
    ChosenNotAttackable(scene);
    scene.Frames(1);
    OpenTheCommands(scene);
    scene.Point(FieldPlayer);
}

void Repairing(CursorScene& scene)
{
    scene.Level();
    scene.Give(false);
    scene.OpenTheInventory();
    scene.ClickOn(RepairButtonPoint, Render::Canvas::Right);
    scene.Point(Ground);
}

// 0x5ac6d4: fsin(T * 0.02) <= 0 turns the hammer 45 degrees. Over the worn sword, whose tooltip sets the mode to 2.
void RepairingOverAnItem(CursorScene& scene, bool turned)
{
    Repairing(scene);
    scene.PointOn(FirstCellPoint, Render::Canvas::Right);
    scene.Frames(2);
    scene.AdvanceUntil(
        [turned](float now)
        {
            const double turn = Math::RoundedSin(static_cast<double>(now) * static_cast<double>(0.02f));
            return turned ? turn < -0.5 : turn > 0.5;
        });
}

void RepairTurned(CursorScene& scene)
{
    RepairingOverAnItem(scene, true);
}

void RepairUpright(CursorScene& scene)
{
    RepairingOverAnItem(scene, false);
}

// The fruit's dialog (0x96), opened by a right click on it.
void OpenTheFruitsDialog(CursorScene& scene)
{
    scene.Level();
    scene.Give(true);
    scene.OpenTheInventory();
    scene.ClickOn(FirstCellPoint, Render::Canvas::Right, Input::MouseButton::Right);
}

// The dialog with the left button held away from it: without the dialog the cursor would be the pressed one.
void DialogHeld(CursorScene& scene)
{
    OpenTheFruitsDialog(scene);
    scene.Point(Ground);
    scene.Frames(1);
    scene.Down();
    EXPECT_TRUE(scene.LeftButtonDown());
}

// The dialog with the mouse back over a floor item that it picked before: the dialog puts the mouse on the UI
// everywhere (onUi=1), so the item is not picked and the cursor is plain.
void Dialog(CursorScene& scene)
{
    scene.FloorItem(TownBeside);
    scene.Level();
    scene.Give(true);
    scene.OpenTheInventory();
    scene.Point(TownItemByTheInventory);
    EXPECT_EQ(scene.MutableWorld().SelectedTargets()[0], 5) << "the item under the mouse before the dialog";
    scene.ClickOn(FirstCellPoint, Render::Canvas::Right, Input::MouseButton::Right);
    scene.Point(TownItemByTheInventory);
}

void AtTheCorner(CursorScene& scene)
{
    scene.Point(glm::vec2{0.0f, 0.0f});
}

void AtTheLastPixel(CursorScene& scene)
{
    scene.Point(glm::vec2{static_cast<float>(scene.Screen().width - 1), static_cast<float>(scene.Screen().height - 1)});
}

constexpr std::array<GameState, 27> GameStates{{
    {"normal", &AtTheGround},
    {"apretado", &Pressed},
    {"a-mano-no-mover", &DontMove},
    {"recoger", &OverAnItem},
    {"hablar-0", &Talking<0>},
    {"hablar-1", &Talking<1>},
    {"hablar-2", &Talking<2>},
    {"hablar-3", &Talking<3>},
    {"hablar-4", &Talking<4>},
    {"hablar-5", &Talking<5>},
    {"apoyarse", &Leaning},
    {"sentarse", &Sitting},
    {"atacar", &Attacking},
    {"atacar-asedio", &AttackingInTheSiege},
    {"elegido-no-atacable", &ChosenNotAttackable},
    {"elegido-sobre-la-ui", &ChosenOverTheUi},
    {"elegido-en-zona-segura", &ChosenInTheSafeZone},
    {"comandos", &Commands},
    {"comandos-con-elegido", &CommandsWithAChosen},
    {"reparar", &Repairing},
    {"reparar-girado", &RepairTurned},
    {"reparar-derecho", &RepairUpright},
    {"dialogo", &Dialog},
    {"dialogo-apretado", &DialogHeld},
    {"teclado-sobre-un-item", &KeypadOverAnItem},
    {"esquina", &AtTheCorner},
    {"ultimo-pixel", &AtTheLastPixel},
}};

// Twins and repeats. The talk cursor's quarters: frames 1 and 5 are the same, and 2 and 4.
constexpr std::array<CursorState, 31> States{{
    {"normal"},
    {"apretado", "normal"},
    {"a-mano-no-mover", "apretado"},
    {"recoger", "normal"},
    {"hablar-0", "normal"},
    {"hablar-1", "hablar-0"},
    {"hablar-2", "hablar-1"},
    {"hablar-3", "hablar-2"},
    {"hablar-4", "hablar-3", "hablar-2"},
    {"hablar-5", "hablar-4", "hablar-1"},
    {"apoyarse", "normal"},
    {"sentarse", "apoyarse"},
    {"atacar", "elegido-no-atacable"},
    {"atacar-asedio", "atacar"},
    {"elegido-no-atacable", "atacar"},
    {"elegido-sobre-la-ui", "atacar"},
    {"elegido-en-zona-segura", "atacar"},
    {"comandos", "elegido-no-atacable"},
    {"comandos-con-elegido", "elegido-no-atacable", "comandos"},
    {"reparar", "normal"},
    {"reparar-girado", "reparar"},
    {"reparar-derecho", "reparar-girado"},
    {"dialogo", "recoger"},
    {"dialogo-apretado", "apretado"},
    {"teclado-sobre-un-item", "recoger"},
    {"esquina", "normal"},
    {"ultimo-pixel", "esquina"},
    {"entrada-normal"},
    {"entrada-apretado", "entrada-normal"},
    {"seleccion-normal", "entrada-apretado", "entrada-normal"},
    {"seleccion-apretado", "seleccion-normal", "entrada-apretado"},
}};

// --------------------------------------------------------------------------------------------------------------------
// The front end's.

// A point of the windows' area with nothing under it.
constexpr Ui::Point FrontEndPoint{100, 100};

// With the world and its messages, as the client makes the scene.
void ReachTheFrontEnd(FrontEndScene& scene, bool login)
{
    scene.LendTheWorld();
    scene.Start();
    if (login)
        AtTheFirstFrame(scene);
    else
        AtTheSelection(scene);
}

std::string CursorQuadsText(const std::vector<DrawnPiece>& pieces)
{
    std::string text;
    for (const DrawnPiece& piece : pieces)
    {
        const DrawnVertex& first = piece.drawn.vertices.front();
        text += std::format(" {}@{},{}", first.texture, std::bit_cast<float>(first.bits[0]),
                            std::bit_cast<float>(first.bits[1]));
    }
    return pieces.empty() ? " -" : text;
}

// The last quad the frame's documents drew: the cursor's. `in`: the batch it got, where asked for.
DrawnPiece FrontEndCursorOf(FrontEndScene& scene, std::string_view name, std::optional<BatchHandOff> in = {})
{
    const RecordedCase layer = scene.GuiQuads(name);
    DrawnPiece piece;
    piece.drawn = {
        .name = std::string(name), .screen = layer.screen, .vertices = {}, .handOff = scene.Layer(name).handOff};
    constexpr std::size_t QuadVertices = 6;
    if (layer.vertices.size() < QuadVertices || !layer.vertices.back().texture.starts_with("slot "))
    {
        ADD_FAILURE() << name << ": the frame ends with no quad";
        return piece;
    }
    piece.drawn.vertices.assign(layer.vertices.end() - QuadVertices, layer.vertices.end());
    // GuiQuads names the art by the GUI's slot: the recordings, by the game's.
    const std::uint32_t guiSlot =
        static_cast<std::uint32_t>(std::stoul(layer.vertices.back().texture.substr(std::string_view("slot ").size())));
    const std::string art = CursorArtName(CursorDocumentsArt(), scene.GuiTextures(),
                                          Render::TextureSlot{static_cast<std::uint16_t>(guiSlot)});
    for (DrawnVertex& vertex : piece.drawn.vertices)
        vertex.texture = art;
    piece.in = in.value_or(BatchHandOff{});
    piece.inSeen = in.has_value();
    piece.outSeen = true;
    return piece;
}

// The state's frame on a scene of its own; its line.
std::string FrameTheFrontEnd(FrontEndScene& scene, const CursorState& state)
{
    ReachTheFrontEnd(scene, state.name.starts_with("entrada-"));
    scene.MoveTo(FrontEndPoint);
    scene.Run("move");
    if (state.name.ends_with("-apretado"))
        scene.SendTheLeftButton(true);
    return scene.FrameLine(state.name);
}

DrawnFrame DrawnFrontEndState(const CursorState& state, Core::PixelSize screen)
{
    const FrontEndScreen front = state.name.starts_with("entrada-") ? FrontEndScreen::Login : FrontEndScreen::Selection;
    // The cursor's "in" is what the same frame ends with on a scene that draws no cursor.
    BatchHandOff in{};
    {
        FrontEndScene without(front, screen);
        without.WithoutTheCursor();
        static_cast<void>(FrameTheFrontEnd(without, state));
        in = without.Layer(state.name).handOff;
    }
    FrontEndScene scene(front, screen);
    DrawnFrame drawn;
    drawn.after = FrameTheFrontEnd(scene, state);
    drawn.pieces.push_back(FrontEndCursorOf(scene, std::format("{}/cursor-1", state.name), in));
    drawn.view = Ui::FrontEndCursorOf(scene.TheInput(), screen);
    return drawn;
}

std::vector<std::string> PlayedFrontEnd(bool login)
{
    FrontEndScene scene(login ? FrontEndScreen::Login : FrontEndScreen::Selection, {1920, 1080});
    ReachTheFrontEnd(scene, login);
    std::vector<std::string> lines;
    const auto frame = [&scene, &lines](std::string_view label)
    {
        std::string line = scene.FrameLine(label);
        line += " | cursor" + CursorQuadsText({FrontEndCursorOf(scene, label)});
        lines.push_back(std::move(line));
    };
    constexpr std::array<Ui::Point, 2> Points{{{100, 100}, {700, 400}}};
    for (const Ui::Point point : Points)
    {
        scene.MoveTo(point);
        frame("move");
        scene.SendTheLeftButton(true);
        frame("down");
        scene.SendTheLeftButton(false);
        frame("up");
    }
    frame("idle");
    return lines;
}

// --------------------------------------------------------------------------------------------------------------------
// The banner's states.

constexpr std::array<CursorState, 10> Banners{{
    {"cartel-primer-paso"},
    {"cartel-apareciendo", "cartel-primer-paso"},
    {"cartel-fijo", "cartel-apareciendo"},
    {"cartel-yendose", "cartel-fijo"},
    {"cartel-apagado", "cartel-yendose"},
    {"cartel-450", "cartel-fijo"},
    {"cartel-otro-mapa", "cartel-primer-paso"},
    {"cartel-ilegible", "cartel-otro-mapa", "cartel-primer-paso"},
    {"cartel-sin-imagen", "cartel-ilegible"},
    {"cartel-sesenta", "cartel-apareciendo"},
}};

// Frames of the fade by 0.015 a frame: in the middle of coming in, well past holding, in the middle of going out and
// well past gone.
constexpr int ComingFrames = 20;
constexpr int HoldingFrames = 80;
constexpr int GoingFrames = 20;
constexpr int GoneFrames = 90;
// Over the 5000 ms it holds (0x65dd20).
constexpr std::chrono::milliseconds HoldPassed{5100};

void Show(CursorScene& scene, std::uint8_t map)
{
    Hud::ShowTheMapBanner(scene.Banner(), Maps::MapId{map});
}

void HoldTheBanner(CursorScene& scene)
{
    Show(scene, 0);
    scene.Frames(HoldingFrames);
}

void LetItGo(CursorScene& scene, int frames)
{
    HoldTheBanner(scene);
    scene.Advance(HoldPassed);
    scene.Frames(frames);
}

// An image of Devias that exists and does not read, through the frame's own upload from another data folder.
void ShowAnUnreadableImage(CursorScene& scene)
{
    const TemporaryFolder folder("cursor-scenes-banner");
    std::filesystem::create_directories(folder.Path() / "Interface");
    std::ofstream(folder.Path() / "Interface" / "devias.OZT", std::ios::binary) << "not an image";
    Show(scene, 2);
    const auto uploaded = Hud::CheckTheMapBanner(scene.Banner(), folder.Path());
    EXPECT_TRUE(uploaded.HasValue()) << uploaded.Error();
    EXPECT_FALSE(scene.Banner().pendingImage.has_value());
}

std::string BannerText(CursorScene& scene)
{
    const Hud::MapBanner& banner = scene.Banner();
    return std::format(" | banner state={} alpha={:08x} map={} elapsed={}", static_cast<int>(banner.state),
                       Math::Bits(banner.alpha), banner.shownMap, banner.elapsed);
}

// The frame the state records, its line, and the banner's quad, or the batch where it stands when it draws none
// (`before`: the seams that came before it in the frames that drew it).
DrawnFrame RecordTheBanner(CursorScene& scene, std::string_view name, std::size_t before)
{
    DrawnFrame drawn;
    Hud::MapBannerPorts& port = scene.MutableWorld().States().mapBannerPorts;
    const auto show = port.show;
    port.show = [&drawn, &show](const Hud::MapBannerView& view)
    {
        drawn.banner = view;
        show(view);
    };
    // Two statements: the operands of + have no order, and the banner is read after its frame.
    drawn.after = scene.Frame(name);
    port.show = show;
    drawn.after += BannerText(scene);
    const std::string piece = std::format("{}/cartel", name);
    drawn.pieces = scene.Pieces(piece);
    if (drawn.pieces.empty())
        drawn.pieces.push_back(scene.Silent(piece, before));
    return drawn;
}

DrawnFrame TheBannerState(CursorScene& scene, std::string_view name)
{
    std::size_t before = 0;
    if (name == "cartel-apareciendo")
    {
        Show(scene, 0);
        scene.Frames(ComingFrames);
    }
    else if (name == "cartel-sesenta")
    {
        scene.RunAtSixty();
        Show(scene, 0);
        scene.Frames(ComingFrames);
    }
    else if (name == "cartel-fijo")
        HoldTheBanner(scene);
    else if (name == "cartel-yendose")
        LetItGo(scene, GoingFrames);
    else if (name == "cartel-apagado")
    {
        HoldTheBanner(scene);
        before = scene.SeamsBeforeTheQuad();
        scene.Advance(HoldPassed);
        scene.Frames(GoneFrames);
    }
    else if (name == "cartel-450")
    {
        scene.OpenTheInventory();
        HoldTheBanner(scene);
    }
    else if (name == "cartel-otro-mapa")
    {
        HoldTheBanner(scene);
        Show(scene, 2);
    }
    else if (name == "cartel-ilegible")
    {
        HoldTheBanner(scene);
        ShowAnUnreadableImage(scene);
    }
    else
        Show(scene, 0);
    return RecordTheBanner(scene, name, before);
}

} // namespace

std::span<const CursorState> CursorStates()
{
    return States;
}

std::span<const CursorState> BannerStates()
{
    return Banners;
}

std::string CursorProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const auto& targets = const_cast<Kernel::WorldState&>(world).SelectedTargets();
    return std::format("targets={},{},{},{},{} repair={} push={} onUi={} dialog={} keypad={} panels={:08x} safe={}",
                       targets[0], targets[1], targets[2], targets[3], targets[4], world.Panels().repairMode,
                       const_cast<Kernel::WorldState&>(world).Hud().pushCursor, world.GameUi().mouseOnUi,
                       const_cast<Kernel::WorldState&>(world).Dialogs().current, world.GameUi().field78abb20,
                       scene.OpenPanels(), world.Hero().safeZone);
}

DrawnFrame DrawnCursorState(const CursorState& state, Core::PixelSize screen)
{
    if (state.name.starts_with("entrada-") || state.name.starts_with("seleccion-"))
        return DrawnFrontEndState(state, screen);
    const auto game = std::ranges::find(GameStates, state.name, &GameState::name);
    CursorScene scene(screen);
    DrawnFrame drawn;
    if (game == GameStates.end() || !scene.Start())
    {
        ADD_FAILURE() << "no game state " << state.name;
        return drawn;
    }
    game->reach(scene);
    drawn.after = scene.Frame(state.name, &CursorProbe);
    drawn.pieces = scene.Pieces(state.name);
    drawn.modelsBetween = scene.ModelsBetweenTheCursors();
    drawn.cursorLast = scene.TheCursorIsTheLastThingDrawn();
    for (std::size_t index = 0; index < drawn.pieces.size(); ++index)
        drawn.pieces[index].drawn.name = std::format("{}/cursor-{}", state.name, index + 1);
    scene.ShowTheCursorOfTheLastFrame(drawn);
    scene.Stop();
    return drawn;
}

DrawnFrame DrawnBannerState(const CursorState& state, Core::PixelSize screen)
{
    CursorScene scene(screen);
    if (!scene.Start())
        return {};
    scene.WatchTheBanner();
    DrawnFrame drawn;
    if (state.name == "cartel-sin-imagen")
    {
        // Map 5 has no image (0x65d080): the client stops.
        Show(scene, 5);
        drawn.after = std::format("{} failure={}", state.name, Escaped(scene.FailedDraw()));
    }
    else
        drawn = TheBannerState(scene, state.name);
    scene.Stop();
    return drawn;
}

std::vector<std::string> PlayedGameScript()
{
    CursorScene scene({1920, 1080});
    std::vector<std::string> lines;
    if (!scene.Start())
        return lines;
    const auto frame = [&scene, &lines](std::string_view label)
    {
        std::string line = scene.Frame(label, &CursorProbe);
        line += " | cursor" + CursorQuadsText(scene.Pieces(label));
        lines.push_back(std::move(line));
    };
    const auto press = [&scene, &frame](std::string_view label, Input::MouseButton button = Input::MouseButton::Left)
    {
        frame(std::format("{} move", label));
        scene.Down(button);
        frame(std::format("{} down", label));
        scene.Up(button);
        frame(std::format("{} up", label));
    };
    const auto key = [&scene, &frame](std::string_view label, Input::Key pressed)
    {
        scene.Send({.kind = Input::InputEvent::Kind::KeyDown, .key = pressed});
        frame(std::format("{} keys", label));
        scene.Send({.kind = Input::InputEvent::Kind::KeyUp, .key = pressed});
        frame(std::format("{} release", label));
    };
    // Settled: the teleport hides the hero, and a walk asks for 0.7 of its alpha.
    const auto place = [&scene](Cell cell)
    {
        scene.Place(cell);
        scene.Frames(SettleFrames);
    };
    const auto idle = [&frame](std::string_view label, int frames)
    {
        for (int step = 0; step < frames; ++step)
            frame(std::format("{} idle", label));
    };
    scene.Level();
    scene.GiveBoth();
    scene.Point(Ground);
    press("ground");
    // The press walked the hero: back to where the points were found (a teleport empties the viewport).
    place(Field);
    scene.Monster(FieldBeside);
    scene.Point(FieldMonster);
    press("monster");
    idle("monster", 3);
    place(Cell{135, 125});
    scene.Npc(TownBeside);
    scene.Point(TownNpc);
    press("npc");
    idle("npc", 3);
    place(Cell{135, 125});
    scene.FloorItem(TownBeside);
    scene.Point(TownItem);
    press("item");
    idle("item", 3);
    // Lorencia's chair of (124, 127) stands on a wall's cell (a word of 2 or more), where a click does nothing: the
    // object pressed is the one to lean on.
    place(LeanFrom);
    scene.Point(LeanObject);
    press("lean");
    idle("lean", 8);
    place(Cell{135, 125});
    key("inventory", Input::Key::I);
    scene.PointOn(RepairButtonPoint, Render::Canvas::Right);
    press("repair");
    scene.PointOn(FirstCellPoint, Render::Canvas::Right);
    frame("repair over the item");
    scene.PointOn(RepairButtonPoint, Render::Canvas::Right);
    press("repair off");
    scene.PointOn(FruitCellPoint, Render::Canvas::Right);
    press("fruit", Input::MouseButton::Right);
    scene.Point(Ground);
    frame("dialog move");
    key("dialog", Input::Key::Escape);
    key("closing", Input::Key::I);
    scene.ClickOn(CommandsButtonPoint, Render::Canvas::Hud);
    scene.Point(Ground);
    frame("commands move");
    frame("idle");
    scene.Stop();
    return lines;
}

std::vector<std::string> PlayedLoginScript()
{
    return PlayedFrontEnd(true);
}

std::vector<std::string> PlayedSelectionScript()
{
    return PlayedFrontEnd(false);
}
} // namespace Client::Tests
