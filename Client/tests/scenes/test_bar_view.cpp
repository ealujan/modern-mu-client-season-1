#include "Render/DigitQuads.h"
#include "Hud/BarView.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Session/SessionContexts.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/HudPrimitives.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/BarScenes.h"
#include "Ui/GameText.h"
#include "support/DocumentBar.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The bottom bar's view (bar Tasks 4 and 7): what the HUD's stages 20, 23, 24 and 29 fill and show to the bar's
// documents, and the rest of the HUD's frame, which must equal the drawing recorded before the split
// (data/bar/split-before.txt) outside the bar's layers (data/bar/split-layers.txt).
namespace
{
using Client::Hud::BarLayer;
using Client::Hud::BarPorts;
using Client::Hud::BarSkill;
using Client::Hud::BarView;
using Client::Render::BlendMode;
using Client::Render::DrawCommand;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Tests::BarScene;
using Client::Tests::EmptyOrbs;
using Client::Tests::RecordingPorts;
using Client::Tests::ShownLayer;
using Client::Tests::TheBusyBar;
using Client::Tests::TheBusyBarWithItsSkill;
using Client::Tests::TheBusyState;
using Client::Tests::TheOtherButtonsPressed;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen1024{1024, 768};

// What the scene tests' text drawer records of a text: its place, its bytes and its style.
struct DrawnText
{
    int x = 0;
    int y = 0;
    std::string text;
    Client::Render::Text::FontKind font = Client::Render::Text::FontKind::Normal;
    std::uint32_t color = 0;
    std::uint32_t background = 0;

    friend bool operator==(const DrawnText&, const DrawnText&) = default;
};

// One HUD frame as data: the batch's vertices and ranges, the texts, the rand() state after it and the sound.
struct HudDrawing
{
    std::vector<SpriteVertex> vertices;
    std::vector<DrawCommand> commands;
    std::vector<DrawnText> texts;
    std::uint32_t random = 0;
    std::optional<std::int32_t> sound;
};

// A state of the split's recording: its name, its screen and what it sets on top of the base state.
struct SplitCase
{
    std::string_view name;
    Client::Core::PixelSize screen;
    void (*setUp)(BarScene& scene) = nullptr;
    Client::Ui::Point mouse{};
};

// The busy state at both sizes; each help, inside its rectangle's edges, at 640 or 1024; the other buttons pressed;
// the empty orbs.
constexpr std::array<SplitCase, 13> SplitCases{{
    {"busy-640", Screen640, TheBusyState},
    {"busy-1024", Screen1024, TheBusyState},
    {"experience-640", Screen640, TheBusyBarWithItsSkill, {219, 439}},
    {"ag-1024", Screen1024, TheBusyBarWithItsSkill, {565, 472}},
    {"life-640", Screen640, TheBusyBarWithItsSkill, {97, 432}},
    {"mana-1024", Screen1024, TheBusyBarWithItsSkill, {541, 479}},
    {"party-640", Screen640, TheBusyBarWithItsSkill, {348, 452}},
    {"character-1024", Screen1024, TheBusyBarWithItsSkill, {402, 475}},
    {"inventory-640", Screen640, TheBusyBarWithItsSkill, {410, 460}},
    {"commands-1024", Screen1024, TheBusyBarWithItsSkill, {58, 453}},
    {"guild-640", Screen640, TheBusyBarWithItsSkill, {582, 459}},
    {"pressed-640", Screen640, TheOtherButtonsPressed},
    {"empty-640", Screen640, EmptyOrbs},
}};

std::filesystem::path SplitData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / "split-before.txt";
}

std::filesystem::path SplitLayersData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / "split-layers.txt";
}

// Where a layer of the bar lay in a recorded frame: its batch vertices and its texts.
struct LayerRange
{
    std::size_t firstVertex = 0;
    std::size_t vertices = 0;
    std::size_t firstText = 0;
    std::size_t texts = 0;
};

// The recorded states' layers by state, one per line: "layer", the state, the layer's name, the first vertex, the
// vertices, the first text and the texts.
std::map<std::string, std::vector<LayerRange>, std::less<>> ReadTheLayers(const std::filesystem::path& path)
{
    std::map<std::string, std::vector<LayerRange>, std::less<>> layers;
    std::ifstream file(path);
    EXPECT_TRUE(file.good()) << path.generic_string();
    for (std::string line; std::getline(file, line);)
    {
        std::istringstream in(line);
        std::string kind;
        std::string state;
        std::string layer;
        LayerRange range;
        in >> kind >> state >> layer >> range.firstVertex >> range.vertices >> range.firstText >> range.texts;
        if (kind == "layer")
            layers[state].push_back(range);
    }
    return layers;
}

std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

float FloatOf(std::istream& in)
{
    std::string text;
    in >> text;
    if (text.starts_with('#'))
        return std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(text.substr(1), nullptr, 16)));
    float value = 0.0f;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), value);
    EXPECT_EQ(read.ec, std::errc{}) << text;
    return value;
}

DrawCommand CommandOf(std::istream& in)
{
    int texture = 0;
    int blend = 0;
    int alphaTest = 0;
    DrawCommand command;
    in >> texture >> blend >> alphaTest >> command.firstVertex >> command.vertexCount;
    if (texture >= 0)
        command.texture = Client::Render::TextureSlot{static_cast<std::uint16_t>(texture)};
    command.blend = static_cast<BlendMode>(blend);
    command.alphaTest = alphaTest != 0;
    return command;
}

SpriteVertex VertexOf(std::istream& in)
{
    SpriteVertex vertex;
    vertex.x = FloatOf(in);
    vertex.y = FloatOf(in);
    vertex.u = FloatOf(in);
    vertex.v = FloatOf(in);
    vertex.color.red = FloatOf(in);
    vertex.color.green = FloatOf(in);
    vertex.color.blue = FloatOf(in);
    vertex.color.alpha = FloatOf(in);
    return vertex;
}

DrawnText TextOf(std::istream& in)
{
    DrawnText text;
    int font = 0;
    in >> text.x >> text.y >> font >> text.color >> text.background;
    text.font = static_cast<Client::Render::Text::FontKind>(font);
    for (int letter = 0; in >> letter;)
        text.text.push_back(static_cast<char>(letter));
    return text;
}

// The recorded states by name, one record per line: "state", "random", "sound", "command" (texture or -1, blend,
// alpha test, first vertex, count), "vertex" (x, y, u, v and the color), "text" (x, y, font, colors and the bytes)
// and "end".
std::map<std::string, HudDrawing, std::less<>> ReadTheDrawings(const std::filesystem::path& path)
{
    std::map<std::string, HudDrawing, std::less<>> drawings;
    std::ifstream file(path);
    EXPECT_TRUE(file.good()) << path.generic_string();
    HudDrawing* current = nullptr;
    for (std::string line; std::getline(file, line);)
    {
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "state")
        {
            std::string name;
            in >> name;
            current = &drawings[name];
        }
        else if (current == nullptr)
            continue;
        else if (kind == "random")
            in >> current->random;
        else if (kind == "sound")
        {
            std::int32_t sound = 0;
            in >> sound;
            current->sound = sound;
        }
        else if (kind == "command")
            current->commands.push_back(CommandOf(in));
        else if (kind == "vertex")
            current->vertices.push_back(VertexOf(in));
        else if (kind == "text")
            current->texts.push_back(TextOf(in));
    }
    return drawings;
}

class BarViewTest : public Client::Tests::BarSceneTest
{
protected:
    static HudDrawing DrawingOf(const BarScene& scene)
    {
        HudDrawing drawing;
        drawing.vertices.assign(scene.sprites.Vertices().begin(), scene.sprites.Vertices().end());
        drawing.commands.assign(scene.sprites.Commands().begin(), scene.sprites.Commands().end());
        drawing.random = scene.random.State();
        for (const Client::Tests::RecordedText& text : scene.text.texts)
            drawing.texts.push_back(DrawnText{.x = text.x,
                                              .y = text.y,
                                              .text = text.text,
                                              .font = text.style.font,
                                              .color = Client::Render::BitsOf(text.style.colors.text),
                                              .background = Client::Render::BitsOf(text.style.colors.background)});
        if (scene.sound)
            drawing.sound = scene.sound->Value();
        return drawing;
    }
};

void ExpectTheSameVertex(const SpriteVertex& drawn, const SpriteVertex& recorded)
{
    EXPECT_EQ(Bits(drawn.x), Bits(recorded.x));
    EXPECT_EQ(Bits(drawn.y), Bits(recorded.y));
    EXPECT_EQ(Bits(drawn.u), Bits(recorded.u));
    EXPECT_EQ(Bits(drawn.v), Bits(recorded.v));
    EXPECT_EQ(Bits(drawn.color.red), Bits(recorded.color.red));
    EXPECT_EQ(Bits(drawn.color.green), Bits(recorded.color.green));
    EXPECT_EQ(Bits(drawn.color.blue), Bits(recorded.color.blue));
    EXPECT_EQ(Bits(drawn.color.alpha), Bits(recorded.color.alpha));
}

// A vertex and the texture, blend and alpha test of the range it went out in.
struct StatedVertex
{
    SpriteVertex vertex;
    DrawCommand state;
};

bool InTheBar(std::size_t index, std::span<const LayerRange> bar, std::size_t LayerRange::*first,
              std::size_t LayerRange::*count)
{
    return std::ranges::any_of(bar, [&](const LayerRange& layer)
                               { return index >= layer.*first && index < layer.*first + layer.*count; });
}

// The drawing's vertices, each with its range's state, without the bar's layers: how the batch splits them into ranges
// depends on what lies between them.
// The inventory window of the recorded "pressed-640" (data/bar/split-before.txt), which the documents draw now
// (test_season1_inventory): its 81 quads and the 5 markers of its texts (86 quads), from the first background at the
// corner 260. They are in a row in the batch.
constexpr std::size_t InventoryWindowVertices = 86 * 6;
constexpr std::uint16_t InventoryBackSlot = 0x104;
constexpr float InventoryBesideCorner = 260.0f;

// And its numbers (stage 28), four digits of the potions, where the first one's top left was: the digit's quad.
constexpr std::size_t InventoryNumbersVertices = 4 * 6;
constexpr float InventoryDigitX = 283.5f;
constexpr float InventoryDigitY = 280.0f;

// The first vertex of the inventory's numbers in the recorded frame, or the frame's size if it has none.
std::size_t InventoryNumbersAt(const HudDrawing& drawing)
{
    for (std::size_t at = 0; at < drawing.vertices.size(); at += 6)
    {
        if (drawing.vertices[at].x == InventoryDigitX && drawing.vertices[at].y == InventoryDigitY)
            return at;
    }
    return drawing.vertices.size();
}

// The first vertex of the inventory window in the recorded frame, or the frame's size if it has none.
std::size_t InventoryWindowAt(const HudDrawing& drawing)
{
    for (const DrawCommand& command : drawing.commands)
    {
        if (!command.texture.has_value() || command.texture->value != InventoryBackSlot)
            continue;
        for (std::size_t at = command.firstVertex; at < command.firstVertex + command.vertexCount; at += 6)
        {
            if (drawing.vertices.at(at).x == InventoryBesideCorner ||
                drawing.vertices.at(at + 2).x == InventoryBesideCorner)
                return at;
        }
    }
    return drawing.vertices.size();
}

// The party's window (empty, in these states) and the commands' window, which their documents draw now
// (test_season1_party): the party's 11 quads (the two backgrounds, the 8 markers of its texts and the close button) and
// the commands' 70, each from its first background (the window is told by what follows it). They are in a row in the
// batch.
constexpr std::size_t PartyWindowVertices = 11 * 6;
constexpr std::size_t CommandsWindowVertices = 70 * 6;
constexpr std::uint16_t CommandButtonSlot = 0xf0;
constexpr std::uint16_t CloseButtonSlot = 0x118;
// The party's texts (title and seven lines) and the commands' (title and eleven names).
constexpr std::size_t PartyWindowTexts = 8;
constexpr std::size_t CommandsWindowTexts = 12;
// The guild window with a guild (their documents draw it now, social Task 6): its 13 quads (the two backgrounds, the
// title's and the score's markers, the close button, the two lines under the tabs and the three tabs with their
// markers) and its 5 texts (the title, the score and the three tabs).
constexpr std::size_t GuildWindowVertices = 13 * 6;
constexpr std::size_t GuildWindowTexts = 5;
constexpr std::size_t GuildTitleText = 180;

// The texture of the command the recorded vertex `at` went out in.
std::optional<std::uint16_t> SlotAt(const HudDrawing& drawing, std::size_t at)
{
    for (const DrawCommand& command : drawing.commands)
    {
        if (at >= command.firstVertex && at < command.firstVertex + command.vertexCount)
            return command.texture.has_value() ? std::optional<std::uint16_t>{command.texture->value} : std::nullopt;
    }
    return std::nullopt;
}

// The character window (its document draws it: test_season1_character): its 25 quads, the markers of its 17 texts
// among them, from its first background at the corner 450.
constexpr std::size_t CharacterWindowVertices = 25 * 6;
constexpr std::size_t CharacterWindowTexts = 17;
constexpr float CharacterCorner = 450.0f;
constexpr std::uint16_t StatBoxSlot = 0xf5;

// Whether the window at the vertex `at` has the stats' boxes (the party's and the commands' stand at 450 too).
bool HasTheStatBoxes(const HudDrawing& drawing, std::size_t at)
{
    for (std::size_t quad = at; quad < at + CharacterWindowVertices && quad < drawing.vertices.size(); quad += 6)
    {
        if (SlotAt(drawing, quad) == StatBoxSlot)
            return true;
    }
    return false;
}

std::size_t CharacterWindowAt(const HudDrawing& drawing)
{
    for (const DrawCommand& command : drawing.commands)
    {
        if (!command.texture.has_value() || command.texture->value != InventoryBackSlot)
            continue;
        for (std::size_t at = command.firstVertex; at < command.firstVertex + command.vertexCount; at += 6)
        {
            const bool atTheCorner =
                drawing.vertices.at(at).x == CharacterCorner || drawing.vertices.at(at + 2).x == CharacterCorner;
            if (atTheCorner && HasTheStatBoxes(drawing, at))
                return at;
        }
    }
    return drawing.vertices.size();
}

// The raven's label (its document draws it: test_season1_pet): its gauge's four quads, its name's marker and its
// order's icon, 16 x 20 on the 640 x 480 design, and its name.
constexpr std::uint16_t OrderIconSlot = 0x12c;
constexpr std::size_t RavenGaugeVertices = 5 * 6;
constexpr std::size_t RavenLabelVertices = RavenGaugeVertices + 6;
constexpr std::size_t RavenLabelTexts = 1;
constexpr const char* RavenName = "Corvo Negro";
// The pet button, one quad (its document draws it too).
constexpr std::uint16_t PetButtonSlot = 0x65d;
// The character window's quest button, one quad (its document draws it too).
constexpr std::uint16_t QuestButtonClosedSlot = 0x102;
constexpr std::uint16_t QuestButtonOpenSlot = 0x103;

std::size_t QuestButtonAt(const HudDrawing& drawing)
{
    for (std::size_t at = 0; at + 6 <= drawing.vertices.size(); at += 6)
    {
        const std::optional<std::uint16_t> slot = SlotAt(drawing, at);
        if (slot == QuestButtonClosedSlot || slot == QuestButtonOpenSlot)
            return at;
    }
    return drawing.vertices.size();
}

std::size_t PetButtonAt(const HudDrawing& drawing)
{
    for (std::size_t at = 0; at + 6 <= drawing.vertices.size(); at += 6)
    {
        if (SlotAt(drawing, at) == PetButtonSlot)
            return at;
    }
    return drawing.vertices.size();
}

std::size_t RavenLabelAt(const HudDrawing& drawing)
{
    for (std::size_t at = RavenGaugeVertices; at + 6 <= drawing.vertices.size(); at += 6)
    {
        const float width = drawing.vertices.at(at + 2).x - drawing.vertices.at(at).x;
        const float height = drawing.vertices.at(at).y - drawing.vertices.at(at + 2).y;
        if (SlotAt(drawing, at) == OrderIconSlot && std::abs(width * 20.0f - height * 16.0f) < 0.01f)
            return at - RavenGaugeVertices;
    }
    return drawing.vertices.size();
}

// Whether the window at the vertex `at` is the empty party's: the title's and the seven lines' markers between the
// backgrounds and the close button (the window at 450 that has two markers is another one).
bool IsThePartyWindow(const HudDrawing& drawing, std::size_t at)
{
    constexpr std::size_t Texts = 8;
    constexpr std::size_t Quad = 6;
    const std::optional<std::uint16_t> marker = Client::Tests::TextMarkerSlot.value;
    return SlotAt(drawing, at + 2 * Quad) == marker && SlotAt(drawing, at + (1 + Texts) * Quad) == marker &&
           SlotAt(drawing, at + (2 + Texts) * Quad) == CloseButtonSlot;
}

// Whether the window at the vertex `at` is the guild's, with a guild: two markers and the close button after its
// backgrounds, and the lines under the tabs, which have no texture, after them.
bool IsTheGuildWindow(const HudDrawing& drawing, std::size_t at)
{
    constexpr std::size_t Quad = 6;
    const std::optional<std::uint16_t> marker = Client::Tests::TextMarkerSlot.value;
    return SlotAt(drawing, at + 2 * Quad) == marker && SlotAt(drawing, at + 3 * Quad) == marker &&
           SlotAt(drawing, at + 4 * Quad) == CloseButtonSlot && !SlotAt(drawing, at + 5 * Quad).has_value();
}

// A run of vertices of a recorded frame that a document draws now.
struct VertexRange
{
    std::size_t first = 0;
    std::size_t count = 0;
};

// The recorded frame's windows that the documents draw now: the character's, the pet and quest buttons, the raven's
// label, the inventory's window and numbers, the party's, the commands' and the guild's.
std::vector<VertexRange> DocumentWindowsOf(const HudDrawing& drawing)
{
    std::vector<VertexRange> ranges{{InventoryWindowAt(drawing), InventoryWindowVertices},
                                    {InventoryNumbersAt(drawing), InventoryNumbersVertices}};
    if (const std::size_t character = CharacterWindowAt(drawing); character < drawing.vertices.size())
        ranges.push_back({character, CharacterWindowVertices});
    if (const std::size_t pet = PetButtonAt(drawing); pet < drawing.vertices.size())
        ranges.push_back({pet, 6});
    if (const std::size_t quest = QuestButtonAt(drawing); quest < drawing.vertices.size())
        ranges.push_back({quest, 6});
    if (const std::size_t raven = RavenLabelAt(drawing); raven < drawing.vertices.size())
        ranges.push_back({raven, RavenLabelVertices});
    for (const DrawCommand& command : drawing.commands)
    {
        if (!command.texture.has_value() || command.texture->value != InventoryBackSlot)
            continue;
        for (std::size_t at = command.firstVertex; at < command.firstVertex + command.vertexCount; at += 6)
        {
            if (SlotAt(drawing, at + 3 * 6) == CommandButtonSlot)
                ranges.push_back({at, CommandsWindowVertices});
            else if (IsThePartyWindow(drawing, at))
                ranges.push_back({at, PartyWindowVertices});
            else if (IsTheGuildWindow(drawing, at))
                ranges.push_back({at, GuildWindowVertices});
        }
    }
    return ranges;
}

std::vector<StatedVertex> StatedVerticesOf(const HudDrawing& drawing, std::span<const LayerRange> bar,
                                           std::span<const VertexRange> documents)
{
    std::vector<StatedVertex> stated;
    for (const DrawCommand& command : drawing.commands)
    {
        for (std::size_t at = command.firstVertex; at < command.firstVertex + command.vertexCount; ++at)
        {
            const bool inTheWindow =
                std::ranges::any_of(documents, [at](const VertexRange& range)
                                    { return at >= range.first && at < range.first + range.count; });
            if (!inTheWindow && !InTheBar(at, bar, &LayerRange::firstVertex, &LayerRange::vertices))
                stated.push_back(StatedVertex{.vertex = drawing.vertices.at(at), .state = command});
        }
    }
    return stated;
}

// The five texts of the inventory window that start with its `title`, which its documents draw now.
constexpr std::size_t InventoryWindowTexts = 5;

// The texts of the recording without the bar's and the windows' that the documents draw now: each run of `count` texts
// that starts with the text in `titles`.
std::vector<DrawnText> TextsOf(const HudDrawing& drawing, std::span<const LayerRange> bar,
                               std::span<const std::pair<std::string, std::size_t>> windows)
{
    std::vector<VertexRange> inTheWindows;
    for (const auto& [title, count] : windows)
    {
        const auto window = std::ranges::find(drawing.texts, title, &DrawnText::text);
        if (window != drawing.texts.end())
            inTheWindows.push_back({static_cast<std::size_t>(window - drawing.texts.begin()), count});
    }
    std::vector<DrawnText> texts;
    for (std::size_t at = 0; at < drawing.texts.size(); ++at)
    {
        const bool inTheWindow = std::ranges::any_of(inTheWindows, [at](const VertexRange& range)
                                                     { return at >= range.first && at < range.first + range.count; });
        if (!inTheWindow && !InTheBar(at, bar, &LayerRange::firstText, &LayerRange::texts))
            texts.push_back(drawing.texts[at]);
    }
    return texts;
}

// `drawn` against `recorded` without the bar's layers: the same vertices in the same states, texts, rand() and sound.
void ExpectTheSameDrawing(const HudDrawing& drawn, const HudDrawing& recorded, std::span<const LayerRange> bar,
                          std::span<const std::pair<std::string, std::size_t>> windows)
{
    const std::vector<StatedVertex> drawnVertices = StatedVerticesOf(drawn, {}, {});
    const std::vector<StatedVertex> recordedVertices = StatedVerticesOf(recorded, bar, DocumentWindowsOf(recorded));
    ASSERT_EQ(drawnVertices.size(), recordedVertices.size());
    for (std::size_t i = 0; i < drawnVertices.size(); ++i)
    {
        SCOPED_TRACE(i);
        ExpectTheSameVertex(drawnVertices[i].vertex, recordedVertices[i].vertex);
        EXPECT_EQ(drawnVertices[i].state.texture, recordedVertices[i].state.texture);
        EXPECT_EQ(drawnVertices[i].state.blend, recordedVertices[i].state.blend);
        EXPECT_EQ(drawnVertices[i].state.alphaTest, recordedVertices[i].state.alphaTest);
    }
    EXPECT_EQ(drawn.texts, TextsOf(recorded, bar, windows));
    EXPECT_EQ(drawn.random, recorded.random);
    EXPECT_EQ(drawn.sound, recorded.sound);
}

// Each state draws, outside the bar's layers, what GameHud.cpp drew before the split: the same vertices with the same
// texture, blend and alpha test, the same texts, rand() and sound. The layers are the documents' now
// (test_season1_bar).
TEST_F(BarViewTest, OutsideTheBarTheFrameDrawsAsBeforeTheSplit)
{
    const auto recorded = ReadTheDrawings(SplitData());
    const auto layers = ReadTheLayers(SplitLayersData());
    for (const SplitCase& split : SplitCases)
    {
        SCOPED_TRACE(split.name);
        const auto found = recorded.find(split.name);
        ASSERT_NE(found, recorded.end());
        const auto bar = layers.find(split.name);
        ASSERT_NE(bar, layers.end());
        ASSERT_EQ(bar->second.size(), 4u);
        auto scene = NewScene(split.screen);
        split.setUp(*scene);
        scene->mouse = split.mouse;
        const auto drawn = Hud(*scene);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        const auto titleOf = [this](std::size_t text)
        { return std::string(Client::Ui::TextAt(&*m_data.text, text).value_or("?")); };
        const std::vector<std::pair<std::string, std::size_t>> windows{
            {titleOf(223), InventoryWindowTexts},  {titleOf(190), PartyWindowTexts},
            {titleOf(938), CommandsWindowTexts},   {titleOf(GuildTitleText), GuildWindowTexts},
            {std::string(), CharacterWindowTexts}, {RavenName, RavenLabelTexts}};
        ExpectTheSameDrawing(DrawingOf(*scene), found->second, bar->second, windows);
    }
}

void ExpectTheSkill(const BarSkill& skill, std::string_view art, int cell, int slot)
{
    EXPECT_EQ(skill.art, art);
    EXPECT_EQ(skill.cell, cell);
    EXPECT_EQ(skill.slot, slot);
}

void ExpectThePlace(const BarSkill& skill, int column, int row)
{
    EXPECT_EQ(skill.column, column);
    EXPECT_EQ(skill.row, row);
}

// The busy state's bar: its orbs, the experience, the AG, the buttons, the numbers and the counts.
void ExpectTheBusyBar(const BarView& view)
{
    EXPECT_TRUE(view.dragons);
    EXPECT_EQ(view.life.value, 30);
    EXPECT_EQ(view.life.maximum, 100);
    EXPECT_FLOAT_EQ(view.life.missing, 0.7f);
    EXPECT_TRUE(view.poisoned);
    EXPECT_EQ(view.mana.value, 50);
    EXPECT_EQ(view.mana.maximum, 100);
    EXPECT_FLOAT_EQ(view.mana.missing, 0.5f);
    EXPECT_TRUE(view.experienceShown);
    EXPECT_EQ(view.experiencePhase, 3);
    EXPECT_FLOAT_EQ(view.experienceFraction, 0.5f);
    EXPECT_EQ(view.experiencePercent, 35);
    EXPECT_EQ(view.agHeight, 20);
    EXPECT_EQ(view.ag, 20);
    EXPECT_EQ(view.agMaximum, 36);
    EXPECT_TRUE(view.partyOpen);
    EXPECT_FALSE(view.characterOpen);
    EXPECT_FALSE(view.inventoryOpen);
    EXPECT_FALSE(view.commandsOpen);
    EXPECT_TRUE(view.guildOpen);
    EXPECT_EQ(view.cellX, 143);
    EXPECT_EQ(view.cellY, 120);
    EXPECT_EQ(view.lifeNumber, 30);
    EXPECT_EQ(view.manaNumber, 50);
    EXPECT_EQ(view.quickSlotCounts, (std::array<int, 3>{3, 0, 250}));
    for (const auto* help : {&view.experienceHelp, &view.agHelp, &view.life.help, &view.mana.help, &view.partyHelp,
                             &view.characterHelp, &view.inventoryHelp, &view.commandsHelp, &view.guildHelp})
        EXPECT_FALSE(help->shown);
}

// The busy state's skills: the bar's with its key, the list's 25 in their two rows and the raven's four orders.
void ExpectTheBusySkills(const BarView& view)
{
    EXPECT_TRUE(view.skillShown);
    ExpectTheSkill(view.skill, "skill", 2, 2);
    EXPECT_TRUE(view.skill.chosen);
    EXPECT_EQ(view.skill.number, 4);
    EXPECT_TRUE(view.skillListOpen);
    EXPECT_EQ(view.skillListWidth, 20);
    EXPECT_EQ(view.chatLeft, 186);
    EXPECT_EQ(view.chatRight, 454);
    EXPECT_EQ(view.worldLeft, 0);
    EXPECT_EQ(view.worldRight, 450) << "the party's window and the guild's";
    ASSERT_EQ(view.skillList.size(), 25u);
    ExpectTheSkill(view.skillList[0], "skill", 0, 0);
    ExpectThePlace(view.skillList[0], 0, 0);
    EXPECT_TRUE(view.skillList[0].unusable);
    EXPECT_TRUE(view.skillList[2].chosen);
    EXPECT_FALSE(view.skillList[3].chosen);
    EXPECT_FALSE(view.skillList[16].unusable);
    ExpectThePlace(view.skillList[19], 19, 0);
    ExpectTheSkill(view.skillList[20], "skill2", 5, 20);
    ExpectThePlace(view.skillList[20], 0, 1);
    EXPECT_FLOAT_EQ(view.skillList[20].delay, 9.0f);
    ExpectTheSkill(view.skillList[21], "skill2", 8, 21);
    EXPECT_EQ(view.skillList[21].number, 7);
    ExpectTheSkill(view.skillList[22], "command", 4, 22);
    EXPECT_FLOAT_EQ(view.skillList[22].delay, 16.8f);
    EXPECT_FALSE(view.skillList[22].numbered);
    ExpectTheSkill(view.skillList[23], "skill", 0x2b, 23);
    EXPECT_TRUE(view.skillList[23].unusable);
    ExpectThePlace(view.skillList[24], 4, 1);
    ASSERT_EQ(view.ravenOrders.size(), 4u);
    for (int order = 0; order < 4; ++order)
    {
        SCOPED_TRACE(order);
        const BarSkill& raven = view.ravenOrders[static_cast<std::size_t>(order)];
        ExpectTheSkill(raven, "command", order, 0x78 + order);
        ExpectThePlace(raven, order, 0);
        EXPECT_EQ(raven.number, order + 1);
        EXPECT_FALSE(raven.chosen);
    }
}

// The busy state: life 30 of 100 and poisoned, mana 50 of 100, experience phase 3, AG 20 of 36, the party and the
// guild open, the quick slots at 3, 0 and 250, and the list of 25 skills open with the raven. The layers come at
// their four points, each with what the frame had filled by then, and the last holds the whole bar.
TEST_F(BarViewTest, TheViewHoldsWhatTheBarDraws)
{
    auto scene = NewScene(Screen640);
    TheBusyState(*scene);
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown, scene->mouse);

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 4u);
    EXPECT_EQ(shown[0].layer, BarLayer::Fondo);
    EXPECT_EQ(shown[1].layer, BarLayer::Medidores);
    EXPECT_EQ(shown[2].layer, BarLayer::Barra);
    EXPECT_EQ(shown[3].layer, BarLayer::Frente);
    EXPECT_TRUE(shown[0].view.dragons);
    EXPECT_EQ(shown[0].view.agMaximum, 1);
    EXPECT_EQ(shown[1].view.agMaximum, 36);
    EXPECT_EQ(shown[1].view.life.maximum, 0);
    EXPECT_EQ(shown[2].view.life.maximum, 100);
    EXPECT_FALSE(shown[2].view.skillShown);
    ExpectTheBusyBar(shown[3].view);
    ExpectTheBusySkills(shown[3].view);
}

// What the list has at its sides: the chat, in its window where the step left it or, out of it, where it would open,
// and the open windows, which leave the world 640, 450 or 260 wide.
struct ListNeighbours
{
    std::string_view name;
    Client::Core::PixelSize screen;
    int placement = 0;
    int chatX = 0;
    bool inventory = false;
    bool shop = false;
    std::array<int, 4> edges{};
};

TEST_F(BarViewTest, TheListKnowsWhereTheChatAndTheWindowsAre)
{
    constexpr Client::Core::PixelSize FullHd{1920, 1080};
    constexpr std::array<ListNeighbours, 7> Cases{{
        {"the chat at the left edge, with two windows", Screen640, 1, 0, true, true, {0, 268, 0, 260}},
        {"the chat at its place, with the inventory", Screen640, 1, 0xba, true, false, {186, 454, 0, 450}},
        {"the chat out of its window, with two", Screen640, 0, -10, true, true, {186, 454, 0, 260}},
        {"wide, with nothing open", FullHd, 1, 0xba, false, false, {49, 351, -160, 800}},
        {"wide, with the inventory", FullHd, 1, 0xba, true, false, {49, 351, -160, 586}},
        {"wide, with the shop", FullHd, 1, 0, true, true, {-160, 142, -160, 372}},
        {"wide, the chat out of its window", FullHd, 0, -10, false, false, {49, 351, -160, 800}},
    }};
    for (const ListNeighbours& one : Cases)
    {
        SCOPED_TRACE(one.name);
        auto scene = NewScene(one.screen);
        TheBusySkills(*scene);
        scene->world.GameUi().skillListOpen = 1;
        scene->world.GameUi().chatModes.placement = one.placement;
        scene->world.Hud().chatFrame.x = one.chatX;
        scene->world.Panels().inventory = one.inventory ? 1 : 0;
        scene->world.Panels().npcShop = one.shop ? 1 : 0;
        std::vector<ShownLayer> shown;
        const BarPorts ports = RecordingPorts(shown, scene->mouse);

        const auto drawn = Hud(*scene, &ports);

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        const BarView& view = shown.back().view;
        EXPECT_EQ((std::array<int, 4>{view.chatLeft, view.chatRight, view.worldLeft, view.worldRight}), one.edges);
    }
}

// Of a hero at a level, with an experience and the next level's as the server gives them.
struct LevelDone
{
    std::string_view name;
    std::uint16_t level = 1;
    std::uint32_t experience = 0;
    std::uint32_t next = 0;
    int percent = 0;
    int phase = 0;
};

TEST_F(BarViewTest, TheExperienceIsAPercentThatStopsAtTheHundred)
{
    constexpr std::array<LevelDone, 9> Cases{{
        {"nothing done", 150, 35'077'580, 35'775'000, 0, 0},
        {"less than the level's", 150, 8, 35'775'000, 0, 0},
        {"half of a level of billions", 399, 3'790'148'080, 3'822'148'080, 53, 5},
        {"one short of the next level", 400, 3'892'249'999, 3'892'250'000, 99, 10},
        {"the next level's", 400, 3'892'250'000, 3'892'250'000, 100, 10},
        {"more than the next level's", 400, 4'290'000'000, 3'892'250'000, 100, 66},
        {"the most there is", 400, 4'294'967'295, 3'892'250'000, 100, 67},
        {"that of 250 levels more", 150, 3'822'148'080, 35'775'000, 100, 54301},
        {"a last level whose next asks for no more", 400, 3'900'000'000, 3'822'148'080, 100, 10},
    }};
    for (const LevelDone& one : Cases)
    {
        SCOPED_TRACE(one.name);
        auto scene = NewScene(Screen640);
        scene->world.OwnCharacter().level = one.level;
        scene->world.OwnCharacter().experience = one.experience;
        scene->world.OwnCharacter().nextExperience = one.next;
        std::vector<ShownLayer> shown;
        const BarPorts ports = RecordingPorts(shown, scene->mouse);

        const auto drawn = Hud(*scene, &ports);

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        const BarView& view = shown.back().view;
        EXPECT_EQ(view.experiencePercent, one.percent);
        EXPECT_EQ(view.experiencePhase, one.phase);
        EXPECT_GE(view.experienceFraction, 0.0f);
        EXPECT_LE(view.experienceFraction, 1.0f);
        EXPECT_EQ(view.experienceNow, "") << "without the mouse on it";
        EXPECT_EQ(view.experienceNext, "");
    }
}

TEST_F(BarViewTest, TheExperiencesHelpHasItsNumbersWithCommas)
{
    auto scene = NewScene(Screen640);
    scene->world.OwnCharacter().level = 399;
    scene->world.OwnCharacter().experience = 3'790'148'080;
    scene->world.OwnCharacter().nextExperience = 3'822'148'080;
    scene->mouse = {320, 442};
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown, scene->mouse);

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const BarView& view = shown.back().view;
    ASSERT_TRUE(view.experienceHelp.shown);
    EXPECT_NE(view.experienceHelp.text.find("3790148080/3822148080"), std::string::npos) << view.experienceHelp.text;
    EXPECT_EQ(view.experienceNow, "3,790,148,080");
    EXPECT_EQ(view.experienceNext, "3,822,148,080");
}

// 0x5a9934: the mana's help (Text.bmd 359) with an accent, in Windows-1252 in the file, comes to the view in UTF-8
// with its values placed, and the documents draw the game's bytes back (mu-help); the game's text drawer draws none.
TEST_F(BarViewTest, HelpsComeComposedInUtf8)
{
    const Client::Tables::TextTable texts =
        Client::Tests::MakeTextTable({{Client::Tables::Texts::ManaAndMaximumText, "Maná: %d/%d"}});
    auto scene = NewScene(Screen640);
    scene->texts = &texts;
    scene->world.OwnCharacter().mana = 50;
    scene->mouse = {489, 432};
    Client::Tests::DocumentBar documents(m_dataRoot, scene->sprites, scene->mouse);

    const auto drawn = Hud(*scene, documents.Ports());

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(documents.layers.size(), 4u);
    EXPECT_EQ(documents.Texts(), (std::vector<std::string>{"Man\xe1: 50/100"}));
    EXPECT_TRUE(scene->text.texts.empty());
}

// The friends' button (0x5a9c98): its name comes to the view for the skins that show it, and season1 draws no help
// (P-C63).
TEST_F(BarViewTest, TheFriendsButtonsNameComesToTheViewAndSeason1DrawsNone)
{
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{1043, "Amígos(F)"}});
    const auto hoverTheFriends = [this, &texts]
    {
        auto scene = NewScene(Screen640);
        scene->texts = &texts;
        scene->mouse = {592, 440};
        return scene;
    };
    auto recorded = hoverTheFriends();
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown, recorded->mouse);
    const auto told = Hud(*recorded, &ports);
    ASSERT_TRUE(told.HasValue()) << told.Error();
    EXPECT_TRUE(shown.back().view.friendsHelp.shown);
    EXPECT_EQ(shown.back().view.friendsHelp.text, "Am\u00edgos(F)");

    auto seen = hoverTheFriends();
    Client::Tests::DocumentBar documents(m_dataRoot, seen->sprites, seen->mouse);
    const auto drawn = Hud(*seen, documents.Ports());
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_TRUE(documents.Texts().empty());
}

long ByteOf(float channel)
{
    return std::lround(channel * 255.0f);
}

// The documents' quad draws `vertices` (six): the same art, corners (the documents' y is flipped back from theirs, so
// to a thousandth of a pixel), UVs and color bytes.
bool SameQuad(const Client::Tests::DocumentQuad& quad, std::optional<std::uint16_t> slot,
              std::span<const SpriteVertex> vertices)
{
    constexpr float Pixel = 1e-3f;
    const auto same = [](const SpriteVertex& a, const SpriteVertex& b)
    {
        return std::abs(a.x - b.x) < Pixel && std::abs(a.y - b.y) < Pixel && a.u == b.u && a.v == b.v &&
               ByteOf(a.color.red) == ByteOf(b.color.red) && ByteOf(a.color.green) == ByteOf(b.color.green) &&
               ByteOf(a.color.blue) == ByteOf(b.color.blue) && ByteOf(a.color.alpha) == ByteOf(b.color.alpha);
    };
    return quad.slot == slot && std::ranges::equal(quad.vertices, vertices, same);
}

// 0x5a61e7: the own record's skill 0x76 takes the command path with the number 0x76 - 0x77 = -1, which is a number
// and not "none": the documents draw the digits of -1 as Ui::DrawNumber does at (x + 4, y + 26), 9 by 10, in the
// skill's color.
TEST_F(BarViewTest, ACommandNumberOfMinusOneIsDrawn)
{
    auto scene = NewScene(Screen640);
    TheBusyBar(*scene);
    scene->world.OwnCharacter().SetSkillAt(0, 0x76);
    scene->world.OwnCharacter().byte6a = 1;
    scene->world.Hero().skillIndex = 0;
    std::vector<ShownLayer> shown;
    const BarPorts recording = RecordingPorts(shown, scene->mouse);
    Client::Tests::DocumentBar documents(m_dataRoot, scene->sprites, scene->mouse);
    const BarPorts ports{.inZone = recording.inZone,
                         .show = [&](BarLayer layer, const BarView& view)
                         {
                             recording.show(layer, view);
                             documents.Ports()->show(layer, view);
                         }};

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 4u);
    const BarSkill& skill = shown.back().view.skill;
    EXPECT_TRUE(skill.chosen);
    EXPECT_TRUE(skill.numbered);
    EXPECT_EQ(skill.number, -1);
    SpriteBatch expected;
    expected.Begin(Screen640);
    expected.SetColor(Client::Render::Color{1.0f, 0.9f, 0.8f, 1.0f});
    Client::Render::DrawDigits(expected, Client::Ui::DigitsSlot, 308.0f, 470.0f, -1, 9.0f, 10.0f);
    ASSERT_FALSE(expected.Vertices().empty());
    ASSERT_EQ(documents.layers.size(), 4u);
    const std::vector<Client::Tests::DocumentQuad>& front = documents.layers.back().quads;
    const auto digits = expected.Vertices();
    const auto found =
        std::ranges::search(front, std::views::iota(std::size_t{0}, digits.size() / 6),
                            [&](const Client::Tests::DocumentQuad& quad, std::size_t at)
                            { return SameQuad(quad, Client::Ui::DigitsSlot.value, digits.subspan(at * 6, 6)); });
    EXPECT_FALSE(found.empty());
}
} // namespace
