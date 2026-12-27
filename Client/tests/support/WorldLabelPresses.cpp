#include "support/WorldLabelScenes.h"

#include "Combat/DamageNumbers.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "FrontEnd/SelectionInventory.h"
#include "Hud/HealthBars.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldTextQueue.h"
#include "Network/Packet.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Party/PartyView.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "Render/Text/FontSet.h"
#include "Ui/GameUiState.h"
#include "support/Bytes.h"
#include "support/FontRecord.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ViewportPackets.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize FullHd{1920, 1080};
// The frames that settle a teleport and a viewport packet.
constexpr int TeleportFrames = 6;
constexpr int ViewportFrames = 10;
constexpr std::uint16_t MonsterKey = 0x0123;
constexpr std::uint16_t PlayerKey = 0x0124;
constexpr std::uint16_t NpcKey = 0x0125;
constexpr std::uint8_t MonsterType = 3;
constexpr std::uint8_t NpcType = 253;
// The blacksmith, whose model says no line by itself: its name is drawn only for its pick.
constexpr std::uint8_t SilentNpcType = 251;
// Its name's bytes as a frame's line writes them: an actor holds the first eleven.
constexpr std::string_view SilentNpcInALine = R"(\xb4\xeb\xc0\xe5\xc0\xe5\xc0\xcc \xc7\xd1)";
constexpr std::uint8_t ChaosCastle = 18;
// The life stone, whose bar is drawn (0x42a2b0).
constexpr std::uint16_t LifeStoneType = 0x1a8;
// Who the pick's targets[] are of.
constexpr std::size_t ItemTarget = 0;
constexpr std::size_t NpcTarget = 1;
constexpr std::size_t CharacterTarget = 2;
// The name of the monster of type 3 (CP949), as a frame's line writes it.
constexpr std::string_view MonsterNameInALine = R"(\xb0\xc5\xb9\xcc)";
// A point with nothing under it.
constexpr glm::vec2 Away{300.0f, 200.0f};

struct Cell
{
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};
// Around the hero, who enters Lorencia near (135, 125): apart, so that no pick covers another's.
constexpr Cell MonsterCell{138, 125};
constexpr Cell NpcCell{135, 128};
constexpr Cell PlayerCell{132, 125};
constexpr Cell ItemCell{135, 122};
// The hero's own.
constexpr Cell HeroCell{135, 125};
constexpr Cell CastleCell{100, 100};
constexpr Cell BesideInTheCastle{103, 100};
constexpr Cell ItemInTheCastle{100, 97};

bool IsALabelsText(Render::TextureSlot slot)
{
    return slot.value >= Render::FirstGuiLabelTextTextureSlot.value &&
           slot.value < Render::FirstGuiLabelTextTextureSlot.value + Render::GuiLabelTextTextureSlotCount;
}

class LabelGameScene final : public GuiScene
{
public:
    explicit LabelGameScene(Core::PixelSize screen = FullHd) : GuiScene(screen) {}
    void TestBody() override {}

    bool Start()
    {
        SetUp();
        return !::testing::Test::HasFatalFailure();
    }
    void Stop()
    {
        TearDown();
    }

    void Frames(int count)
    {
        for (int frame = 0; frame < count; ++frame)
            Run("frame");
    }
    [[nodiscard]] std::string Line(std::string_view label)
    {
        if (!m_fontInTheLines)
            return FrameLine(label, &LabelProbe);
        return FrameLine(label, [](const GuiScene& scene)
                         { return std::format("{} font={}", LabelProbe(scene), FontName(Font(scene))); });
    }
    // The DC's font after a frame, which the picked monster's name draws with in the next one.
    void PutTheFontInTheLines()
    {
        m_fontInTheLines = true;
    }
    static Render::Text::FontKind Font(const GuiScene& scene)
    {
        return scene.World().Hud().dcFont;
    }
    // F4 until the chat log is in its window.
    void PutTheLogInItsWindow()
    {
        for (int tap = 0; tap < 8 && m_world->GameUi().chatModes.placement != 1; ++tap)
        {
            Key(Input::Key::F4, true);
            Frames(1);
            Key(Input::Key::F4, false);
            Frames(1);
        }
        EXPECT_EQ(m_world->GameUi().chatModes.placement, 1) << "F4 never gave the log its window";
    }
    void Place(Cell cell, std::uint8_t map)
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
    // The 20: a zen pile, at the floor's entry `key`.
    void ZenPile(Cell cell, std::uint8_t key = 5, std::uint8_t zen = 44)
    {
        Receive(Bytes({0xc2, 0x00, 0x10, 0x20, 1, 0x00, key, cell.x, cell.y, 0x0f, 0x00, 0x00, 0x00, zen, 0xe0, 0}));
        Frames(ViewportFrames);
    }
    void Point(glm::vec2 pixel)
    {
        MoveToPixel(pixel.x, pixel.y);
    }
    // The pick reads the position of the frame before.
    [[nodiscard]] std::int32_t PickedAt(glm::vec2 pixel, std::size_t target)
    {
        Point(pixel);
        Frames(2);
        return m_world->SelectedTargets()[target];
    }
    void Key(Input::Key key, bool down)
    {
        Send({.kind = down ? Input::InputEvent::Kind::KeyDown : Input::InputEvent::Kind::KeyUp, .key = key});
    }
    void QueueAText(std::string_view text)
    {
        Kernel::QueueWorldText(m_world->WorldTexts(), text, m_world->Hero().position);
    }

    // A frame read at the GUI flush of the labels' first document: the batch then, and the look of its first quad.
    struct LabelsDrawn
    {
        BatchHandOff batch{};
        BatchHandOff quad{};
    };
    [[nodiscard]] LabelsDrawn AtTheLabels()
    {
        std::optional<LabelsDrawn> at;
        m_target.onGui = [this, &at](const Render::GuiDrawList& list)
        {
            for (const Render::GuiDrawCommand& command : list.Commands())
            {
                if (at.has_value() || !command.texture.has_value() || !IsALabelsText(*command.texture))
                    continue;
                const glm::vec4 color = list.Vertices(command.mesh).front().color;
                at = LabelsDrawn{.batch = HandOffOf(m_target.Sprites()),
                                 .quad = {.color = {color.r, color.g, color.b, color.a},
                                          .blend = command.blend == Render::GuiBlend::Opaque ? Render::BlendMode::Opaque
                                                                                             : Render::BlendMode::Alpha,
                                          .alphaTest = command.blend == Render::GuiBlend::Alpha,
                                          .texture = true}};
            }
        };
        Run("measured");
        m_target.onGui = {};
        EXPECT_TRUE(at.has_value()) << "no label was drawn";
        return at.value_or(LabelsDrawn{});
    }
    // A frame whose batch is read at the party's bars, after their own show.
    [[nodiscard]] BatchHandOff AtTheParty()
    {
        const Render::SpriteBatch* batch = nullptr;
        m_target.onFlush = [&batch](const Render::SpriteBatch& flushed) { batch = &flushed; };
        Run("learn-the-batch");
        auto& ports = m_world->States().partyWindow.ports;
        const auto party = ports.show;
        std::optional<BatchHandOff> at;
        ports.show = [&](Party::PartyLayer layer, const Party::PartyView& view)
        {
            if (party)
                party(layer, view);
            if (layer == Party::PartyLayer::Life && batch != nullptr)
                at = HandOffOf(*batch);
        };
        Run("measured");
        ports.show = party;
        m_target.onFlush = {};
        EXPECT_TRUE(at.has_value()) << "the party's bars were never shown";
        return at.value_or(BatchHandOff{});
    }
    [[nodiscard]] std::vector<std::size_t> FlushesOfAFrame()
    {
        Run("measured");
        const RecordedFrame& frame = m_target.frames.back();
        std::vector<std::size_t> flushes;
        EXPECT_TRUE(frame.sceneEnd.has_value());
        for (std::size_t at = frame.sceneEnd.value_or(0); at < frame.events.size(); ++at)
        {
            if (frame.events[at].kind != FrameEvent::Kind::GuiFlush)
                continue;
            flushes.push_back(static_cast<std::size_t>(std::ranges::count_if(
                frame.events[at].guiCommands, [](const RecordedGuiCommand& drawn)
                { return drawn.command.texture.has_value() && IsALabelsText(*drawn.command.texture); })));
        }
        return flushes;
    }
    // A life stone's bar at the hero (0x42a2b0), `height` over him.
    void QueueABar(float height = 0.0f)
    {
        const auto actor = std::make_unique<Kernel::ActorState>();
        actor->type = LifeStoneType;
        actor->byte93 = 3;
        actor->position = m_world->Hero().position;
        actor->position.z += height;
        Hud::QueueTheHealthBar(*actor, m_world->HealthBars());
    }
    // Whether the flush draws a life bar's quads: untextured, the shadow's alpha one and three additive ones.
    [[nodiscard]] static bool DrawsABar(const std::vector<RecordedGuiCommand>& commands)
    {
        std::size_t alpha = 0;
        std::size_t additive = 0;
        for (const RecordedGuiCommand& drawn : commands)
        {
            if (drawn.command.texture.has_value())
                continue;
            alpha += drawn.command.blend == Render::GuiBlend::AlphaNoTest ? drawn.indices.size() / 6 : 0;
            additive += drawn.command.blend == Render::GuiBlend::Additive ? drawn.indices.size() / 6 : 0;
        }
        return alpha == 1 && additive == 3;
    }
    // The places, among the last frame's flushes after its scene's end, of those with a bar.
    [[nodiscard]] std::vector<std::size_t> FlushesWithABar() const
    {
        const RecordedFrame& frame = m_target.frames.back();
        std::vector<std::size_t> at;
        std::size_t flush = 0;
        for (std::size_t event = frame.sceneEnd.value_or(0); event < frame.events.size(); ++event)
        {
            if (frame.events[event].kind != FrameEvent::Kind::GuiFlush)
                continue;
            if (DrawsABar(frame.events[event].guiCommands))
                at.push_back(flush);
            ++flush;
        }
        return at;
    }
    // A number born at the hero (0x548e40), `height` over it.
    void NumberAtTheHero(float height)
    {
        glm::vec3 position = m_world->Hero().position;
        position.z += height;
        Combat::CreateDamageNumber(*m_world, position, 120, {1.0f, 1.0f, 1.0f}, 20.0f, false);
    }
    [[nodiscard]] static CanvasBox BoxOf(const std::vector<RecordedGuiCommand>& commands)
    {
        CanvasBox box{.left = 1e9f, .bottom = 1e9f, .right = -1e9f, .top = -1e9f};
        for (const RecordedGuiCommand& drawn : commands)
        {
            for (const Render::GuiVertex& vertex : drawn.vertices)
            {
                const glm::vec2 at = vertex.position + drawn.command.translation;
                box = {.left = std::min(box.left, at.x),
                       .bottom = std::min(box.bottom, at.y),
                       .right = std::max(box.right, at.x),
                       .top = std::max(box.top, at.y)};
            }
        }
        return box;
    }
    // An image's draw: its texture and its box.
    using ImageDraw = std::array<float, 5>;
    [[nodiscard]] static ImageDraw DrawOf(const RecordedGuiCommand& one)
    {
        const CanvasBox box = BoxOf({one});
        return {static_cast<float>(one.command.texture->value), box.left, box.bottom, box.right, box.top};
    }
    // The images that the next frame draws, the labels' texts left out.
    [[nodiscard]] std::vector<ImageDraw> ImagesOfAFrame()
    {
        Run("measured");
        std::vector<ImageDraw> images;
        for (const FrameEvent& event : m_target.frames.back().events)
        {
            for (const RecordedGuiCommand& one : event.guiCommands)
            {
                if (one.command.texture.has_value() && !IsALabelsText(*one.command.texture))
                    images.push_back(DrawOf(one));
            }
        }
        return images;
    }
    // What the next frame draws over the world. A number is an image draw that `before`, a frame without numbers, did
    // not have: the digits' atlas is the HUD's too, so its texture alone does not say it.
    [[nodiscard]] OverTheWorld OverTheWorldOfAFrame(const std::vector<ImageDraw>& before)
    {
        Run("measured");
        const RecordedFrame& frame = m_target.frames.back();
        OverTheWorld drawn;
        std::size_t flush = 0;
        for (const FrameEvent& event : frame.events)
        {
            if (event.kind != FrameEvent::Kind::GuiFlush)
                continue;
            ReadTheFlush(event.guiCommands, flush, before, drawn);
            ++flush;
        }
        return drawn;
    }
    static void ReadTheFlush(const std::vector<RecordedGuiCommand>& commands, std::size_t flush,
                             const std::vector<ImageDraw>& before, OverTheWorld& drawn)
    {
        std::vector<RecordedGuiCommand> numbers;
        std::ranges::copy_if(commands, std::back_inserter(numbers),
                             [&before](const RecordedGuiCommand& one)
                             {
                                 return one.command.texture.has_value() && !IsALabelsText(*one.command.texture) &&
                                        std::ranges::find(before, DrawOf(one)) == before.end();
                             });
        if (!numbers.empty())
        {
            drawn.damage = flush;
            drawn.damageBox = BoxOf(numbers);
        }
        const auto names =
            std::ranges::count_if(commands, [](const RecordedGuiCommand& one)
                                  { return one.command.texture.has_value() && IsALabelsText(*one.command.texture); });
        if (DrawsABar(commands))
        {
            drawn.bar = flush;
            drawn.barBox = BoxOf(commands);
        }
        else if (names == 1)
            drawn.texts = flush;
        else if (names == 2)
        {
            drawn.names = flush;
            for (const RecordedGuiCommand& one : commands)
                drawn.nameBoxes.push_back(BoxOf({one}));
        }
    }
    [[nodiscard]] BatchHandOff BatchNow() const
    {
        return HandOffOf(m_target.Sprites());
    }

protected:
    // As the character selection leaves the grids: with them full the inventory does not close.
    void TheWorld() override
    {
        Crt::CrtRandom scratch;
        FrontEnd::ClearSelectionInventory(*m_world, m_world->States().chaosMix, scratch);
    }

private:
    void Put(const Network::Packet& packet)
    {
        Receive(std::vector<std::byte>(packet.Bytes().begin(), packet.Bytes().end()));
        Frames(ViewportFrames);
    }

    bool m_fontInTheLines = false;
};

// ---- the edges ---------------------------------------------------------------------------------------------------

// The pixels on each side of the four edges of a pick.
struct Edge
{
    std::string_view name;
    glm::vec2 inside{};
    glm::vec2 outside{};
};

// The first pixel of a coarse sweep that picks something of `target`.
std::optional<glm::vec2> FindThePick(LabelGameScene& scout, std::size_t target)
{
    constexpr int Step = 40;
    for (int y = 260; y < 800; y += Step)
    {
        for (int x = 420; x < 1500; x += Step)
        {
            const glm::vec2 pixel{static_cast<float>(x), static_cast<float>(y)};
            if (scout.PickedAt(pixel, target) != -1)
                return pixel;
        }
    }
    return std::nullopt;
}

// The last pixel from `inside` along `step` that still picks it, by halving.
glm::vec2 LastInside(LabelGameScene& scout, glm::vec2 inside, glm::vec2 step, std::size_t target)
{
    int in = 0;
    int out = 512;
    while (out - in > 1)
    {
        const int middle = (in + out) / 2;
        if (scout.PickedAt(inside + step * static_cast<float>(middle), target) != -1)
            in = middle;
        else
            out = middle;
    }
    return inside + step * static_cast<float>(in);
}

std::vector<Edge> EdgesOf(LabelGameScene& scout, std::size_t target)
{
    const std::optional<glm::vec2> found = FindThePick(scout, target);
    if (!found)
    {
        ADD_FAILURE() << "no pixel picks the target " << target;
        return {};
    }
    // The middle of its row and then of its column.
    const float left = LastInside(scout, *found, {-1, 0}, target).x;
    const float right = LastInside(scout, *found, {1, 0}, target).x;
    const glm::vec2 column{static_cast<float>(static_cast<int>((left + right) / 2)), found->y};
    const float top = LastInside(scout, column, {0, -1}, target).y;
    const float bottom = LastInside(scout, column, {0, 1}, target).y;
    const glm::vec2 middle{column.x, static_cast<float>(static_cast<int>((top + bottom) / 2))};
    std::vector<Edge> edges;
    constexpr std::array<std::pair<std::string_view, glm::vec2>, 4> Sides{
        {{"left", {-1, 0}}, {"right", {1, 0}}, {"top", {0, -1}}, {"bottom", {0, 1}}}};
    for (const auto& [name, step] : Sides)
    {
        const glm::vec2 inside = LastInside(scout, middle, step, target);
        edges.push_back({name, inside, inside + step});
    }
    return edges;
}

// ---- the script --------------------------------------------------------------------------------------------------

class Script
{
public:
    // Two frames at the point: the move, and the one whose pick reads it.
    void Hover(LabelGameScene& scene, std::string_view label, glm::vec2 pixel)
    {
        scene.Point(pixel);
        m_lines.push_back(scene.Line(std::format("{}@{},{} move", label, pixel.x, pixel.y)));
        m_lines.push_back(scene.Line(std::format("{} hover", label)));
    }
    // `name` is what a frame at the point draws, empty for a pick that no text tells apart. A name `gone` leaves with
    // the pick; a bubble stays for its time.
    void OnAndOff(LabelGameScene& scene, std::string_view who, const std::vector<Edge>& edges, std::size_t target,
                  std::string_view name = {}, bool gone = false)
    {
        for (const Edge& edge : edges)
        {
            Hover(scene, std::format("{} {} in", who, edge.name), edge.inside);
            EXPECT_NE(scene.World().SelectedTargets()[target], -1) << who << ' ' << edge.name << " in";
            EXPECT_NE(Last().find(name), std::string::npos) << who << ' ' << edge.name << " in";
            Hover(scene, std::format("{} {} out", who, edge.name), edge.outside);
            EXPECT_EQ(scene.World().SelectedTargets()[target], -1) << who << ' ' << edge.name << " out";
            if (gone)
            {
                EXPECT_EQ(Last().find(name), std::string::npos) << who << ' ' << edge.name << " out";
            }
        }
    }
    void Frame(LabelGameScene& scene, std::string_view label)
    {
        m_lines.push_back(scene.Line(label));
    }
    void Tap(LabelGameScene& scene, std::string_view label, Input::Key key)
    {
        scene.Key(key, true);
        Frame(scene, std::format("{} keys", label));
        scene.Key(key, false);
        Frame(scene, std::format("{} release", label));
    }
    // The latched flag and whether the last frame drew the pile's name.
    void ExpectNames(LabelGameScene& scene, int latched, bool drawn) const
    {
        EXPECT_EQ(scene.World().GameUi().altNames, latched) << Last().substr(0, 40);
        EXPECT_EQ(Last().find("Zen 44") != std::string::npos, drawn) << Last().substr(0, 40);
    }
    [[nodiscard]] bool Draws(std::string_view name) const
    {
        return Last().find(name) != std::string::npos;
    }
    [[nodiscard]] const std::string& Last() const
    {
        return m_lines.back();
    }
    [[nodiscard]] std::vector<std::string> Take()
    {
        return std::move(m_lines);
    }

private:
    std::vector<std::string> m_lines;
};

void PutTheTown(LabelGameScene& scene)
{
    scene.Monster(MonsterCell);
    scene.Npc(NpcCell);
    scene.Player(PlayerCell);
    scene.ZenPile(ItemCell);
}

struct TownEdges
{
    std::vector<Edge> monster;
    std::vector<Edge> npc;
    std::vector<Edge> player;
    std::vector<Edge> item;
    // With the inventory open the camera's view is narrower.
    std::vector<Edge> monsterByTheInventory;
};

void OpenTheInventory(LabelGameScene& scene)
{
    scene.Point(Away);
    scene.Key(Input::Key::I, true);
    scene.Frames(1);
    scene.Key(Input::Key::I, false);
    scene.Frames(1);
}

// One GUI host lives at a time (RmlUi has one state per process), so each scout is gone before the next scene.
void ScoutWithTheTown(TownEdges& edges)
{
    LabelGameScene scout;
    if (!scout.Start())
        return;
    PutTheTown(scout);
    edges.npc = EdgesOf(scout, NpcTarget);
    edges.item = EdgesOf(scout, ItemTarget);
    scout.Stop();
}

// Each character alone, so that the sweep does not find the other first.
void ScoutTheMonsterAlone(TownEdges& edges)
{
    LabelGameScene scout;
    if (!scout.Start())
        return;
    scout.Monster(MonsterCell);
    edges.monster = EdgesOf(scout, CharacterTarget);
    OpenTheInventory(scout);
    edges.monsterByTheInventory = EdgesOf(scout, CharacterTarget);
    scout.Stop();
}

void ScoutThePlayerAlone(TownEdges& edges)
{
    LabelGameScene scout;
    if (!scout.Start())
        return;
    scout.Player(PlayerCell);
    edges.player = EdgesOf(scout, CharacterTarget);
    scout.Stop();
}

glm::vec2 MiddleOf(const std::vector<Edge>& edges)
{
    if (edges.size() != 4)
        return Away;
    return {static_cast<float>(static_cast<int>((edges[0].inside.x + edges[1].inside.x) / 2)),
            static_cast<float>(static_cast<int>((edges[2].inside.y + edges[3].inside.y) / 2))};
}

// A tap flips the latch of the names (0x5bbd6a); held, the names are drawn whatever the latch says.
void PlayAlt(Script& script, LabelGameScene& scene, const TownEdges& edges)
{
    script.Tap(scene, "alt on", Input::Key::AltLeft);
    script.Frame(scene, "alt on idle");
    script.ExpectNames(scene, 1, true);
    script.Tap(scene, "alt off", Input::Key::AltLeft);
    script.Frame(scene, "alt off idle");
    script.ExpectNames(scene, 0, false);
    script.Hover(scene, "item for alt", MiddleOf(edges.item));
    scene.Key(Input::Key::AltLeft, true);
    script.Frame(scene, "alt held down");
    script.Frame(scene, "alt held");
    script.ExpectNames(scene, 1, true);
    script.Hover(scene, "alt held away", Away);
    script.ExpectNames(scene, 1, true);
    scene.Key(Input::Key::AltLeft, false);
    script.Frame(scene, "alt held up");
    script.ExpectNames(scene, 1, true);
    script.Tap(scene, "alt again", Input::Key::AltLeft);
    script.ExpectNames(scene, 0, false);
}

void PlayTheTown(Script& script)
{
    TownEdges edges;
    ScoutWithTheTown(edges);
    ScoutTheMonsterAlone(edges);
    ScoutThePlayerAlone(edges);
    LabelGameScene scene;
    if (!scene.Start())
        return;
    PutTheTown(scene);
    script.OnAndOff(scene, "monster", edges.monster, CharacterTarget, MonsterNameInALine, true);
    script.OnAndOff(scene, "npc", edges.npc, NpcTarget);
    script.OnAndOff(scene, "player", edges.player, CharacterTarget, "Otro");
    script.OnAndOff(scene, "item", edges.item, ItemTarget, "Zen 44", true);
    script.Hover(scene, "away", Away);
    PlayAlt(script, scene, edges);
    script.Tap(scene, "inventory", Input::Key::I);
    script.OnAndOff(scene, "monster by the inventory", edges.monsterByTheInventory, CharacterTarget, MonsterNameInALine,
                    true);
    script.Frame(scene, "idle");
    scene.Stop();
}

// The pick's middle, found on a scout with the same actor alone.
glm::vec2 MiddleOfTheSilentNpc(std::uint8_t map, Cell hero, Cell npc)
{
    LabelGameScene scout;
    if (!scout.Start())
        return Away;
    if (map != 0)
        scout.Place(hero, map);
    scout.Monster(npc, NpcKey, SilentNpcType);
    const std::vector<Edge> edges = EdgesOf(scout, NpcTarget);
    scout.Stop();
    return MiddleOf(edges);
}

// The picked NPC in Chaos Castle returns before any name: its own, and the floor's with Alt on.
void PlayTheCastle(Script& script)
{
    const glm::vec2 npc = MiddleOfTheSilentNpc(ChaosCastle, CastleCell, BesideInTheCastle);
    LabelGameScene scene;
    if (!scene.Start())
        return;
    scene.PutTheFontInTheLines();
    scene.Place(CastleCell, ChaosCastle);
    scene.Monster(BesideInTheCastle, NpcKey, SilentNpcType);
    scene.ZenPile(ItemInTheCastle);
    scene.Point(Away);
    script.Tap(scene, "castle alt on", Input::Key::AltLeft);
    script.Frame(scene, "castle names");
    EXPECT_TRUE(script.Draws("Zen 44"));
    script.Hover(scene, "castle npc", npc);
    EXPECT_NE(scene.World().SelectedTargets()[NpcTarget], -1);
    EXPECT_FALSE(script.Draws("Zen 44")) << "the floor's names stayed with the NPC picked";
    EXPECT_FALSE(script.Draws(SilentNpcInALine)) << "the NPC's name was drawn";
    script.Hover(scene, "castle away", Away);
    EXPECT_EQ(scene.World().SelectedTargets()[NpcTarget], -1);
    EXPECT_TRUE(script.Draws("Zen 44")) << "the floor's names did not return";
    script.Frame(scene, "castle idle");
    scene.Stop();
}

void PlayTheSilentNpc(Script& script, LabelGameScene& scene, glm::vec2 npc)
{
    script.Frame(scene, "before the npc");
    EXPECT_FALSE(script.Draws(SilentNpcInALine)) << "the NPC chatters by itself";
    script.Hover(scene, "silent npc", npc);
    EXPECT_NE(scene.World().SelectedTargets()[NpcTarget], -1);
    EXPECT_TRUE(script.Draws(SilentNpcInALine)) << "no bubble on the pick";
}

void PlayTheQuiet(Script& script)
{
    const glm::vec2 npc = MiddleOfTheSilentNpc(0, {}, NpcCell);
    glm::vec2 monster = Away;
    {
        LabelGameScene scout;
        if (!scout.Start())
            return;
        scout.Monster(MonsterCell);
        monster = MiddleOf(EdgesOf(scout, CharacterTarget));
        scout.Stop();
    }
    LabelGameScene scene;
    if (!scene.Start())
        return;
    scene.PutTheFontInTheLines();
    scene.Monster(MonsterCell);
    scene.Monster(NpcCell, NpcKey, SilentNpcType);
    scene.Point(Away);
    PlayTheSilentNpc(script, scene, npc);
    script.Hover(scene, "monster with the log out", monster);
    EXPECT_TRUE(script.Draws("font=bold"));
    scene.Point(Away);
    scene.PutTheLogInItsWindow();
    script.Frame(scene, "log in its window");
    script.Hover(scene, "monster with the log in", monster);
    EXPECT_TRUE(script.Draws(MonsterNameInALine));
    EXPECT_TRUE(script.Draws("font=normal"));
    script.Frame(scene, "quiet idle");
    scene.Stop();
}

// The still hero turns to the pointer (0x59b74c) with a C1 05 18. It is a clock, not the distance of a move: every 40th
// step it looks at the pointer and sends if it is in another eighth (GameHeroFacing.cpp). These three frames are the
// script's updates 80, 120 and 160, so a frame added before them moves the packets to other labels.
void ExpectTheTurns(const std::vector<std::string>& lines)
{
    std::vector<std::string> turned;
    for (const std::string& line : lines)
    {
        if (line.find("| sent -") != std::string::npos)
            continue;
        EXPECT_NE(line.find("| sent c10518"), std::string::npos) << line.substr(0, 60);
        turned.push_back(line.substr(0, std::min(line.find('@'), line.find(" step "))));
    }
    const std::vector<std::string> expected{"monster top in", "item left in",
                                            "monster by the inventory right in hover"};
    EXPECT_EQ(turned, expected);
}
} // namespace

RealFrameSeams ReadTheRealFrames(Core::PixelSize screen)
{
    RealFrameSeams real;
    LabelGameScene scene{screen};
    if (!scene.Start())
        return real;
    scene.Point(Away);
    scene.Frames(4);
    real.afterTheLastCursor = scene.BatchNow();
    real.globals = GlobalsOf(scene.World());
    scene.QueueAText("Kalima");
    real.atStageOne = scene.AtTheLabels().batch;
    scene.Frames(2);
    real.atThePartyWithNoNames = scene.AtTheParty();
    scene.ZenPile(ItemCell);
    scene.Key(Input::Key::AltLeft, true);
    scene.Frames(1);
    real.theZenName = scene.AtTheLabels().quad;
    real.atThePartyAfterAZenName = scene.AtTheParty();
    scene.PutTheLogInItsWindow();
    scene.Frames(2);
    real.globalsWithTheLogInItsWindow = GlobalsOf(scene.World());
    scene.QueueAText("Kalima");
    real.atStageOneWithTheLogInItsWindow = scene.AtTheLabels().batch;
    scene.Stop();
    return real;
}

LabelFlushes ReadTheLabelFlushes()
{
    LabelFlushes flushes;
    LabelGameScene scene;
    if (!scene.Start())
        return flushes;
    scene.Point(Away);
    scene.ZenPile(ItemCell);
    scene.ZenPile({ItemCell.x, static_cast<std::uint8_t>(ItemCell.y + 2)}, 6, 45);
    scene.Key(Input::Key::AltLeft, true);
    scene.Frames(2);
    scene.QueueAText("Kalima");
    scene.QueueABar();
    flushes.withLabels = scene.FlushesOfAFrame();
    flushes.withABar = scene.FlushesWithABar();
    // The tap latched the names on: another turns them off.
    scene.Key(Input::Key::AltLeft, false);
    scene.Frames(1);
    scene.Key(Input::Key::AltLeft, true);
    scene.Frames(1);
    scene.Key(Input::Key::AltLeft, false);
    scene.Frames(2);
    flushes.without = scene.FlushesOfAFrame();
    scene.Stop();
    return flushes;
}

OverTheWorld ReadTheOrderOverTheWorld()
{
    OverTheWorld drawn;
    LabelGameScene scene;
    if (!scene.Start())
        return drawn;
    scene.Point(Away);
    scene.ZenPile(HeroCell);
    scene.ZenPile({HeroCell.x, static_cast<std::uint8_t>(HeroCell.y + 1)}, 6, 45);
    scene.Key(Input::Key::AltLeft, true);
    scene.Frames(2);
    const auto queueTheLabels = [&scene]
    {
        scene.QueueAText("Kalima");
        scene.QueueABar(25.0f);
    };
    queueTheLabels();
    const auto before = scene.ImagesOfAFrame();
    queueTheLabels();
    scene.NumberAtTheHero(-62.0f);
    drawn = scene.OverTheWorldOfAFrame(before);
    scene.Stop();
    return drawn;
}

std::vector<std::string> PlayedLabelScript()
{
    Script script;
    PlayTheTown(script);
    std::vector<std::string> lines = script.Take();
    ExpectTheTurns(lines);
    return lines;
}

std::vector<std::string> PlayedCastleScript()
{
    Script script;
    PlayTheCastle(script);
    return script.Take();
}

std::vector<std::string> PlayedQuietScript()
{
    Script script;
    PlayTheQuiet(script);
    return script.Take();
}
} // namespace Client::Tests
