#include "support/DamageScenes.h"

#include "Combat/DamageNumberDrawing.h"
#include "Combat/DamageView.h"
#include "Render/Billboard.h"

#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "Maps/MapId.h"
#include "Network/Packet.h"
#include "Render/ModelVertex.h"
#include "Render/TextureEnvMode.h"
#include "Render/ModelBatch.h"
#include "scenes/test_game_t16_support.h"
#include "Render/TextureSlot.h"
#include "support/Bytes.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"
#include "support/ViewportPackets.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <ios>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint8_t HeroX = T16::HomeX;
constexpr std::uint8_t HeroY = T16::HomeY;
constexpr std::uint8_t SiegeX = 170;
constexpr std::uint8_t SiegeY = 200;
constexpr std::uint8_t SiegeMapNumber = 30;
constexpr std::uint8_t KalimaMapNumber = 24;
constexpr std::uint8_t KalimaX = 25;
constexpr std::uint8_t KalimaY = 25;
constexpr std::uint8_t MonsterType = 3;
constexpr std::uint8_t HighlightFlag = 0x80;
constexpr std::uint8_t DoubleHitFlag = 0x40;
constexpr int PoolSize = 100;
// Every hit of a number takes the same amount, so that two states painted alike draw alike.
constexpr std::uint16_t Amount = 120;

std::vector<std::byte> HitPacket(std::uint16_t key, std::uint16_t amount, std::uint8_t type)
{
    return {std::byte{0xc1},
            std::byte{8},
            std::byte{0xd7},
            static_cast<std::byte>(key >> 8),
            static_cast<std::byte>(key & 0xff),
            static_cast<std::byte>(amount >> 8),
            static_cast<std::byte>(amount & 0xff),
            static_cast<std::byte>(type)};
}

// Where the Blend of the draw of the numbers begins: the five operations of Kernel::TailDrawing::Blend and the range
// that turns the depth test off. The draw is the frame's last one of that shape.
std::optional<std::size_t> DamageStart(const std::vector<Render::ModelDrawCommand>& commands)
{
    using enum Render::ModelStateOperation;
    constexpr std::array Shape{Blend, Cull, DepthWrite, AlphaTest, Texture2d, Draw};
    std::optional<std::size_t> start;
    for (std::size_t at = 0; at + Shape.size() <= commands.size(); ++at)
    {
        bool matches = true;
        for (std::size_t i = 0; i < Shape.size(); ++i)
            matches = matches && commands[at + i].operation == Shape[i];
        const Render::ModelDrawCommand& range = commands[at + Shape.size() - 1];
        if (matches && !range.state.depthTest && range.state.blend == Render::ModelBlend::Alpha)
            start = at;
    }
    return start;
}

// The pass, the fog and the batch around the draw, from the models flush that holds its operations.
void ReadTheDraw(const FrameEvent& event, std::size_t start, DamageRecord& record)
{
    const auto& commands = event.modelCommands;
    const Render::ModelDrawCommand& first = commands[start];
    record.input.pass = *event.pass;
    record.input.fog = first.fog;
    record.in = {
        .state = {.texture = first.state.texture, .depthTest = first.state.depthTest, .space = first.state.space},
        .textureEnv = first.textureEnv};
    record.out = {.state = commands.back().state, .textureEnv = commands.back().textureEnv};
}
} // namespace

namespace
{
DamageFrame FrameOf(const RecordedFrame& shown)
{
    DamageFrame frame;
    if (!shown.sceneEnd)
    {
        ADD_FAILURE() << "the frame's scene did not end";
        return frame;
    }
    for (std::size_t at = 0; at < *shown.sceneEnd; ++at)
    {
        const FrameEvent& event = shown.events[at];
        if (event.kind == FrameEvent::Kind::Models && frame.flushesInScene > 0 && !event.modelVertices.empty())
            ++frame.modelsAfterThem;
        if (event.kind != FrameEvent::Kind::GuiFlush)
            continue;
        ++frame.flushesInScene;
        for (const RecordedGuiCommand& drawn : event.guiCommands)
        {
            frame.scissors.push_back(drawn.command.scissor);
            for (const std::uint32_t index : drawn.indices)
            {
                frame.vertices.push_back(drawn.vertices[index]);
                frame.vertices.back().position += drawn.command.translation;
            }
        }
    }
    return frame;
}

class DamageScene final : public GuiScene
{
public:
    explicit DamageScene(Core::PixelSize screen) : GuiScene(screen) {}
    using GuiScene::SetUp;
    using GuiScene::TearDown;

    void TestBody() override {}

    [[nodiscard]] std::vector<DamageRecord> DrawnStates();

private:
    struct Cell
    {
        std::uint8_t x = 0;
        std::uint8_t y = 0;
    };

    // Cells whose number is born across the screen's left side.
    static constexpr Cell LeftEdgeAt1024{133, 120};
    static constexpr Cell LeftEdgeAt1920{132, 119};
    // Its number is born across the top row of the world's viewport at 1280 x 1024.
    static constexpr Cell TopEdge{131, 129};

    [[nodiscard]] DamageRecord Drawn(std::string_view name);
    void Start();
    void StepUntilNoNumber();
    // The last frame's draw of the numbers, keeping the view of its world pass.
    [[nodiscard]] const FrameEvent* TheDrawOfTheNumbers(std::size_t& start);
    void EnterTheMap(std::uint8_t map, std::uint8_t x, std::uint8_t y);
    void Steps(int count);
    // A monster standing on `cell`, by its key.
    [[nodiscard]] std::uint16_t MonsterAt(Cell cell);
    void Hit(std::uint16_t key, std::uint16_t amount, std::uint8_t type);
    void Kill(std::uint16_t key, std::uint16_t damage);
    void Make(std::string_view name);
    void MakeGround(std::string_view name);
    void MakeElsewhere(std::string_view name);

    glm::mat4 m_worldView{1.0f};
    std::uint16_t m_nextKey = 0x100;
    int m_stepsBeforeTheDraw = 1;
};
} // namespace

std::vector<std::string_view> DamageStates(Core::PixelSize screen)
{
    if (screen == CappedViewportScreen)
        return {"cortado-por-arriba"};
    // One state of each type on the hero and on another; then the rest.
    return {"golpe-0-heroe", "golpe-0-otro", "golpe-1-heroe", "golpe-1-otro", "golpe-2-heroe", "golpe-2-otro",
            "golpe-3-heroe", "golpe-3-otro", "golpe-4-heroe", "golpe-4-otro", "golpe-5-heroe", "golpe-5-otro",
            "golpe-6-heroe", "golpe-6-otro", "fallo-blanco", "fallo-gris", "doble", "critico", "matar", "cinco-cifras",
            "recien-nacido", "desvanece-28", "desvanece-31", "desvanece-32", "por-morir", "tamano-grande", "tamano-15",
            "cortado-por-el-borde", "detras-de-la-camara", "cien", "sin-numeros",
            // The siege's map, then Kalima's.
            "niebla-fuera", "niebla-poca", "niebla-toda", "kalima"};
}

void DamageScene::Start()
{
    StepUntilNoNumber();
    m_cloth->random = Crt::CrtRandom(DamageSeed);
    m_stepsBeforeTheDraw = 1;
}

void DamageScene::Steps(int count)
{
    for (int step = 0; step < count; ++step)
        Step();
}

void DamageScene::StepUntilNoNumber()
{
    constexpr int Longest = 100;
    const auto alive = [this]
    { return std::ranges::any_of(m_world->DrawTail().damage, &Kernel::DamageNumberState::alive); };
    for (int step = 0; step < Longest && alive(); ++step)
        Step();
    ASSERT_FALSE(alive());
}

std::uint16_t DamageScene::MonsterAt(Cell cell)
{
    const std::uint16_t key = m_nextKey++;
    const std::array<MonsterRecordBytes, 1> records{
        {{.key = key, .typeLow = MonsterType, .x = cell.x, .y = cell.y, .targetX = cell.x, .targetY = cell.y}}};
    const Network::Packet packet = MonstersPacket(records);
    Receive({packet.Bytes().begin(), packet.Bytes().end()});
    EXPECT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    return key;
}

void DamageScene::Hit(std::uint16_t key, std::uint16_t amount, std::uint8_t type)
{
    Receive(HitPacket(key, amount, type));
    EXPECT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
}

void DamageScene::Kill(std::uint16_t key, std::uint16_t damage)
{
    Receive(Bytes({0xc1, 9, 0x16, static_cast<std::uint8_t>(key >> 8), static_cast<std::uint8_t>(key & 0xff), 0, 50,
                   static_cast<std::uint8_t>(damage >> 8), static_cast<std::uint8_t>(damage & 0xff)}));
    EXPECT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
}

void DamageScene::MakeGround(std::string_view name)
{
    const Cell near{HeroX + 2, HeroY};
    if (name.starts_with("golpe-"))
    {
        const auto type = static_cast<std::uint8_t>(name[6] - '0');
        const std::uint16_t key = name.ends_with("-heroe") ? Hero().key : MonsterAt(near);
        Hit(key, Amount, type);
    }
    else if (name == "fallo-blanco")
        Hit(Hero().key, 0, 0);
    else if (name == "fallo-gris")
        Hit(MonsterAt(near), 0, 0);
    else if (name == "doble")
        Hit(MonsterAt(near), 77, DoubleHitFlag);
    else if (name == "critico")
        Hit(MonsterAt(near), 77, HighlightFlag);
    else if (name == "matar")
        Kill(MonsterAt(near), Amount);
    else if (name == "cinco-cifras")
        Hit(MonsterAt(near), 65535, 0);
    else if (name == "recien-nacido")
    {
        // A frame between the packet and the next step: alpha 4.
        m_stepsBeforeTheDraw = 0;
        Hit(MonsterAt(near), 123, 0);
    }
    else if (name.starts_with("desvanece-"))
    {
        // The alpha after 28, 31 and 32 steps: 0.64, 0.28 (drawn) and 0.16 (under the alpha test).
        m_stepsBeforeTheDraw = name.ends_with("-28") ? 28 : name.ends_with("-31") ? 31 : 32;
        Hit(MonsterAt(near), 123, 0);
    }
    else if (name == "por-morir")
    {
        // Alpha 0.04: the next step ends it.
        m_stepsBeforeTheDraw = 33;
        Hit(MonsterAt(near), 123, 0);
    }
    else
        MakeElsewhere(name);
}

void DamageScene::MakeElsewhere(std::string_view name)
{
    const Cell near{HeroX + 2, HeroY};
    if (name == "tamano-grande" || name == "tamano-15")
    {
        // A type 1 is born at size 50, loses 5 a step and stops at 15.
        m_stepsBeforeTheDraw = name == "tamano-15" ? 8 : 6;
        Hit(MonsterAt(near), 123, 1);
    }
    else if (name == "cortado-por-el-borde")
        Hit(MonsterAt(Screen().width == DamageScreens[0].width ? LeftEdgeAt1024 : LeftEdgeAt1920), 65535, 0);
    else if (name == "cortado-por-arriba")
        Hit(MonsterAt(TopEdge), 65535, 0);
    else if (name == "detras-de-la-camara")
        Hit(MonsterAt({HeroX + 20, HeroY - 20}), 123, 0);
    else if (name == "cien")
    {
        const std::array<std::uint16_t, 4> keys{MonsterAt(near), MonsterAt({HeroX - 2, HeroY}),
                                                MonsterAt({HeroX, HeroY + 3}), MonsterAt({HeroX, HeroY - 3})};
        for (int hit = 0; hit <= PoolSize; ++hit)
            Hit(keys[static_cast<std::size_t>(hit) % keys.size()], static_cast<std::uint16_t>(1000 + hit), 0);
    }
    else if (name != "sin-numeros")
        ADD_FAILURE() << "unknown state " << name;
}

void DamageScene::Make(std::string_view name)
{
    if (name.starts_with("niebla-"))
    {
        EnterTheMap(SiegeMapNumber, SiegeX, SiegeY);
        // Seen at about 1260, 2580 and 3060 units of depth: before the fog (2000 to 2700), in it and past its end.
        const Cell cell = name == "niebla-fuera"  ? Cell{171, 199}
                          : name == "niebla-poca" ? Cell{161, 199}
                                                  : Cell{161, 208};
        Hit(MonsterAt(cell), 123, 0);
    }
    else if (name == "kalima")
    {
        EnterTheMap(KalimaMapNumber, KalimaX, KalimaY);
        Hit(MonsterAt({KalimaX + 2, KalimaY}), 123, 0);
    }
    else
        MakeGround(name);
}

const FrameEvent* DamageScene::TheDrawOfTheNumbers(std::size_t& start)
{
    const FrameEvent* draw = nullptr;
    for (const FrameEvent& event : m_target.frames.back().events)
    {
        if (event.kind != FrameEvent::Kind::Models)
            continue;
        if (event.pass->view != glm::mat4(1.0f))
            m_worldView = event.pass->view;
        if (const auto at = DamageStart(event.modelCommands))
        {
            draw = &event;
            start = *at;
        }
    }
    return draw;
}

void DamageScene::EnterTheMap(std::uint8_t map, std::uint8_t x, std::uint8_t y)
{
    constexpr int Settling = 31;
    if (Maps::Number(m_world->CurrentMap()) == map)
        return;
    Teleport(map, x, y);
    Steps(Settling);
    HideTheSiegePanel();
    Draw();
}

DamageRecord DamageScene::Drawn(std::string_view name)
{
    Start();
    Make(name);
    Steps(m_stepsBeforeTheDraw);
    DamageRecord record;
    record.name = name;
    record.screen = Screen();
    const auto& pool = m_world->DrawTail().damage;
    for (std::size_t slot = 0; slot < pool.size(); ++slot)
    {
        if (pool[slot].alive)
            record.input.numbers.push_back({slot, pool[slot]});
    }
    m_target.frames.clear();
    Draw();
    EXPECT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
    if (m_target.frames.empty())
    {
        ADD_FAILURE() << name << ": no frame";
        return record;
    }
    std::size_t start = 0;
    const FrameEvent* draw = TheDrawOfTheNumbers(start);
    if (draw == nullptr)
    {
        ADD_FAILURE() << name << ": the frame has no draw of the numbers";
        return record;
    }
    ReadTheDraw(*draw, start, record);
    record.frame = FrameOf(m_target.frames.back());
    record.input.worldView = m_worldView;
    // Kalima draws them once, in its second pass, with mode 2.
    record.input.mode = Maps::Number(m_world->CurrentMap()) == KalimaMapNumber ? 2 : 0;
    return record;
}

std::vector<DamageRecord> DamageScene::DrawnStates()
{
    std::vector<DamageRecord> records;
    for (const std::string_view state : DamageStates(Screen()))
        records.push_back(Drawn(state));
    return records;
}

std::vector<DamageRecord> DrawnDamageStates(Core::PixelSize screen)
{
    DamageScene scene(screen);
    scene.SetUp();
    if (::testing::Test::HasFatalFailure())
        return {};
    std::vector<DamageRecord> records = scene.DrawnStates();
    scene.TearDown();
    return records;
}

namespace
{
std::string Hex(float value)
{
    return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
}

std::string HexOf(const glm::mat4& matrix)
{
    std::string text;
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
            text += " " + Hex(matrix[column][row]);
    }
    return text;
}

std::string CaseName(const DamageRecord& record)
{
    return std::format("{} {}x{}", record.name, record.screen.width, record.screen.height);
}

void AddInputLines(const DamageInput& input, std::vector<std::string>& lines)
{
    const glm::ivec4& viewport = input.pass.viewport;
    lines.push_back(std::format("pass {} {} {} {}{}", viewport.x, viewport.y, viewport.z, viewport.w,
                                HexOf(input.pass.projection)));
    lines.push_back("view" + HexOf(input.worldView));
    lines.push_back(std::format("mode {}", input.mode));
    if (input.fog)
        lines.push_back(std::format("fog {} {} {} {} {}", Hex(input.fog->color.x), Hex(input.fog->color.y),
                                    Hex(input.fog->color.z), Hex(input.fog->start), Hex(input.fog->end)));
    for (const PooledNumber& pooled : input.numbers)
    {
        const Kernel::DamageNumberState& number = pooled.number;
        lines.push_back(std::format("number {} {} {} {} {} {} {} {} {} {} {} {}", pooled.slot, number.number,
                                    Hex(number.scale), Hex(number.position.x), Hex(number.position.y),
                                    Hex(number.position.z), Hex(number.light.x), Hex(number.light.y),
                                    Hex(number.light.z), number.timer, number.rise ? 1 : 0, Hex(number.speed)));
    }
}

std::string StateText(const DamageBatch& batch)
{
    const Render::ModelDrawState& state = batch.state;
    const auto axis = [](const std::optional<bool>& value) { return value ? (*value ? "1" : "0") : "-"; };
    return std::format("texture {} blend {} depthTest {} space {} cull {} depthWrite {} alphaTest {} texture2d {} "
                       "textureEnv {}",
                       state.texture ? std::to_string(state.texture->value) : "-", static_cast<int>(state.blend),
                       state.depthTest ? 1 : 0, static_cast<int>(state.space), axis(state.cullEnabled),
                       axis(state.depthWrite), axis(state.alphaTest), axis(state.texture2d),
                       static_cast<int>(batch.textureEnv));
}
} // namespace

std::vector<std::string> DamageQuadLines(const std::vector<DamageRecord>& records)
{
    std::vector<std::string> lines;
    for (const DamageRecord& record : records)
    {
        lines.push_back("case " + CaseName(record));
        AddInputLines(record.input, lines);
        for (const DamageQuad& quad : record.quads)
        {
            std::string line = "quad";
            for (const Render::ModelVertex& vertex : quad)
            {
                for (const float value :
                     {vertex.position.x, vertex.position.y, vertex.position.z, vertex.uv.x, vertex.uv.y,
                      vertex.color.red, vertex.color.green, vertex.color.blue, vertex.color.alpha})
                    line += " " + Hex(value);
            }
            lines.push_back(std::move(line));
        }
    }
    return lines;
}

std::vector<std::string> DamageHandOffLines(const std::vector<DamageRecord>& records)
{
    std::vector<std::string> lines;
    for (const DamageRecord& record : records)
        lines.push_back(
            std::format("{}: in {} | out {}", CaseName(record), StateText(record.in), StateText(record.out)));
    return lines;
}

std::filesystem::path DamageData(std::string_view file)
{
    return RecordedDataDir() / "damage" / file;
}

namespace
{
float ReadFloat(std::istringstream& line)
{
    std::uint32_t bits = 0;
    line >> std::hex >> bits >> std::dec;
    return std::bit_cast<float>(bits);
}

glm::mat4 ReadMatrix(std::istringstream& line)
{
    glm::mat4 matrix(0.0f);
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
            matrix[column][row] = ReadFloat(line);
    }
    return matrix;
}

PooledNumber ReadNumber(std::istringstream& line)
{
    PooledNumber pooled;
    Kernel::DamageNumberState& number = pooled.number;
    number.alive = true;
    line >> pooled.slot >> number.number;
    number.scale = ReadFloat(line);
    number.position = {ReadFloat(line), 0.0f, 0.0f};
    number.position.y = ReadFloat(line);
    number.position.z = ReadFloat(line);
    number.light.x = ReadFloat(line);
    number.light.y = ReadFloat(line);
    number.light.z = ReadFloat(line);
    int rise = 0;
    line >> number.timer >> rise;
    number.rise = rise != 0;
    number.speed = ReadFloat(line);
    return pooled;
}

DamageQuad ReadQuad(std::istringstream& line)
{
    DamageQuad quad{};
    for (Render::ModelVertex& vertex : quad)
    {
        for (float* value : {&vertex.position.x, &vertex.position.y, &vertex.position.z, &vertex.uv.x, &vertex.uv.y,
                             &vertex.color.red, &vertex.color.green, &vertex.color.blue, &vertex.color.alpha})
            *value = ReadFloat(line);
    }
    return quad;
}

DamageBatch ReadState(std::istringstream& line)
{
    std::map<std::string, std::string> fields;
    std::string key;
    std::string value;
    while (line >> key && key != "|" && line >> value)
        fields[key] = value;
    const auto number = [&fields](const char* name) { return std::atoi(fields[name].c_str()); };
    const auto axis = [&fields](const char* name) -> std::optional<bool>
    { return fields[name] == "-" ? std::nullopt : std::optional(fields[name] == "1"); };
    DamageBatch batch;
    if (fields["texture"] != "-")
        batch.state.texture = Render::TextureSlot{static_cast<std::uint16_t>(number("texture"))};
    batch.state.blend = static_cast<Render::ModelBlend>(number("blend"));
    batch.state.depthTest = number("depthTest") != 0;
    batch.state.space = static_cast<Render::ModelCoordinateSpace>(number("space"));
    batch.state.cullEnabled = axis("cull");
    batch.state.depthWrite = axis("depthWrite");
    batch.state.alphaTest = axis("alphaTest");
    batch.state.texture2d = axis("texture2d");
    batch.textureEnv = static_cast<Render::TextureEnvMode>(number("textureEnv"));
    return batch;
}

void ReadInputLine(const std::string& word, std::istringstream& line, DamageRecord& record)
{
    DamageInput& input = record.input;
    if (word == "pass")
    {
        glm::ivec4& viewport = input.pass.viewport;
        line >> viewport.x >> viewport.y >> viewport.z >> viewport.w;
        input.pass.projection = ReadMatrix(line);
    }
    else if (word == "view")
        input.worldView = ReadMatrix(line);
    else if (word == "mode")
    {
        int mode = 0;
        line >> mode;
        input.mode = static_cast<std::uint8_t>(mode);
    }
    else if (word == "fog")
    {
        Render::ModelFog fog;
        fog.color.x = ReadFloat(line);
        fog.color.y = ReadFloat(line);
        fog.color.z = ReadFloat(line);
        fog.start = ReadFloat(line);
        fog.end = ReadFloat(line);
        input.fog = fog;
    }
    else if (word == "number")
        input.numbers.push_back(ReadNumber(line));
    else if (word == "quad")
        record.quads.push_back(ReadQuad(line));
    else
        ADD_FAILURE() << "data/damage/quads.txt: " << word;
}
} // namespace

std::vector<DamageRecord> ReadDamageRecords()
{
    std::vector<DamageRecord> records;
    for (const std::string& text : ReadLines(DamageData("quads.txt")))
    {
        std::istringstream line(text);
        std::string word;
        line >> word;
        if (word != "case")
        {
            if (records.empty())
                ADD_FAILURE() << "data/damage/quads.txt: a line before the first case";
            else
                ReadInputLine(word, line, records.back());
            continue;
        }
        DamageRecord record;
        char by = 'x';
        line >> record.name >> record.screen.width >> by >> record.screen.height;
        record.input.pass.screen = record.screen;
        records.push_back(std::move(record));
    }
    const std::vector<std::string> handOffs = ReadLines(DamageData("handoff.txt"));
    EXPECT_EQ(handOffs.size(), records.size());
    for (std::size_t at = 0; at < std::min(handOffs.size(), records.size()); ++at)
    {
        std::istringstream line(handOffs[at].substr(handOffs[at].find(": in ") + 5));
        records[at].in = ReadState(line);
        std::string out;
        line >> out;
        records[at].out = ReadState(line);
    }
    return records;
}

std::vector<Kernel::DamageNumberState> PoolOf(const DamageInput& input)
{
    std::vector<Kernel::DamageNumberState> pool(PoolSize);
    for (const PooledNumber& pooled : input.numbers)
        pool.at(pooled.slot) = pooled.number;
    return pool;
}

Render::ModelBatch BatchAtTheEntry(const DamageRecord& record)
{
    Render::ModelBatch batch;
    batch.Begin(record.input.pass);
    Render::ModelDrawState state = record.in.state;
    state.blend = Render::ModelBlend::Subtractive;
    batch.SetState(state);
    batch.SetFog(record.input.fog);
    batch.SetTextureEnv(record.in.textureEnv);
    return batch;
}

Combat::DamageView ViewOfTheRecord(const DamageRecord& record, Render::ModelBatch& batch)
{
    const std::vector<Kernel::DamageNumberState> pool = PoolOf(record.input);
    return Combat::FillTheDamage(batch, pool, record.input.mode, Render::ViewRows(record.input.worldView),
                                 record.input.pass, record.screen);
}

Combat::DamageView ViewOfTheRecord(const DamageRecord& record)
{
    Render::ModelBatch batch = BatchAtTheEntry(record);
    return ViewOfTheRecord(record, batch);
}

std::vector<DamageQuad> QuadsTheCardDraws(const DamageRecord& record)
{
    std::vector<DamageQuad> drawn;
    for (const DamageQuad& quad : record.quads)
    {
        const glm::vec4 clip = record.input.pass.projection * glm::vec4(quad[0].position, 1.0f);
        if (clip.w > 0.0f && std::abs(clip.z) <= clip.w)
            drawn.push_back(quad);
    }
    return drawn;
}
} // namespace Client::Tests
