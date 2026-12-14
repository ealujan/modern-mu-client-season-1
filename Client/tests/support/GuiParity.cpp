#include "support/GuiParity.h"

#include "Core/Environment.h"
#include "Core/ILogSink.h"
#include "Core/PixelSize.h"
#include "Math/X87.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::array<std::pair<std::string_view, Render::GuiBlend>, 5> GuiBlendNames{
    {{"premultiplied", Render::GuiBlend::Premultiplied},
     {"alpha", Render::GuiBlend::Alpha},
     {"alpha-notest", Render::GuiBlend::AlphaNoTest},
     {"opaque", Render::GuiBlend::Opaque},
     {"additive", Render::GuiBlend::Additive}}};
constexpr std::array<std::pair<std::string_view, Render::BlendMode>, 3> BlendNames{
    {{"alpha", Render::BlendMode::Alpha},
     {"additive", Render::BlendMode::Additive},
     {"opaque", Render::BlendMode::Opaque}}};
// A quad's corners 0, 1, 2 and 3 as its six vertices (SpriteBatch's fan), and the vertices that give them back.
constexpr std::array<std::size_t, 6> FanCorners{0, 1, 2, 0, 2, 3};
constexpr std::array<std::size_t, 4> CornerVertices{0, 1, 2, 5};
constexpr std::size_t FanSize = FanCorners.size();
constexpr float MaxByte = 255.0f;
constexpr const char* RecordVariable = "MU_RECORD_GUI_DATA";

std::uint32_t StraightBytes(const Render::Color& color)
{
    const auto byte = [](float channel) { return static_cast<std::uint32_t>(std::lround(channel * MaxByte)); };
    return byte(color.red) | byte(color.green) << 8 | byte(color.blue) << 16 | byte(color.alpha) << 24;
}

// The GUI blend that draws a ported command: its blend, and for Alpha whether its alpha test is on.
Render::GuiBlend GuiBlendOf(const Render::DrawCommand& command)
{
    switch (command.blend)
    {
    case Render::BlendMode::Alpha:
        return command.alphaTest ? Render::GuiBlend::Alpha : Render::GuiBlend::AlphaNoTest;
    case Render::BlendMode::Additive:
        return Render::GuiBlend::Additive;
    case Render::BlendMode::Opaque:
        return Render::GuiBlend::Opaque;
    }
    return Render::GuiBlend::Premultiplied;
}

template <typename Value, std::size_t Count>
std::string_view NameOf(const std::array<std::pair<std::string_view, Value>, Count>& names, Value value)
{
    for (const auto& [text, named] : names)
    {
        if (named == value)
            return text;
    }
    return names.front().first;
}

template <typename Value, std::size_t Count>
Value Named(const std::array<std::pair<std::string_view, Value>, Count>& names, std::string_view name)
{
    for (const auto& [text, value] : names)
    {
        if (text == name)
            return value;
    }
    ADD_FAILURE() << "an unknown name in the recording: " << name;
    return names.front().second;
}

std::string TextOf(float value)
{
    if (!std::isfinite(value))
        return std::format("#{:08x}", std::bit_cast<std::uint32_t>(value));
    std::array<char, 32> text{};
    const auto written = std::to_chars(text.data(), text.data() + text.size(), value);
    return std::string(text.data(), written.ptr);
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

// The rest of the line after one space.
std::string RestOf(std::istream& in)
{
    std::string rest;
    std::getline(in >> std::ws, rest);
    return rest;
}

Core::PixelSize ScreenOf(std::string_view text)
{
    Core::PixelSize screen;
    const std::size_t cross = text.find('x');
    const std::string_view width = text.substr(0, cross);
    const std::string_view height = cross == std::string_view::npos ? std::string_view{} : text.substr(cross + 1);
    const bool read = std::from_chars(width.data(), width.data() + width.size(), screen.width).ec == std::errc{} &&
                      std::from_chars(height.data(), height.data() + height.size(), screen.height).ec == std::errc{};
    EXPECT_TRUE(read) << "a screen in the recording: " << text;
    return screen;
}

void ReadAQuad(std::istream& in, RecordedCase& recorded)
{
    std::string blend;
    std::string color;
    in >> blend >> color;
    std::array<std::array<std::uint32_t, 4>, 4> corners{};
    for (auto& corner : corners)
    {
        for (std::uint32_t& bits : corner)
            bits = std::bit_cast<std::uint32_t>(FloatOf(in));
    }
    std::string texture = RestOf(in);
    if (texture == "-")
        texture.clear();
    for (const std::size_t corner : FanCorners)
        recorded.vertices.push_back(DrawnVertex{.bits = corners[corner],
                                                .color = static_cast<std::uint32_t>(std::stoul(color, nullptr, 16)),
                                                .texture = texture,
                                                .blend = Named(GuiBlendNames, blend)});
}

BatchHandOff HandOffFrom(std::istream& in)
{
    BatchHandOff handOff;
    handOff.color.red = FloatOf(in);
    handOff.color.green = FloatOf(in);
    handOff.color.blue = FloatOf(in);
    handOff.color.alpha = FloatOf(in);
    std::string blend;
    int alphaTest = 0;
    int texture = 0;
    in >> blend >> alphaTest >> texture;
    handOff.blend = Named(BlendNames, blend);
    handOff.alphaTest = alphaTest != 0;
    handOff.texture = texture != 0;
    return handOff;
}

void WriteAQuad(std::ostream& out, const std::vector<DrawnVertex>& vertices, std::size_t first)
{
    const DrawnVertex& head = vertices[first];
    out << "quad " << NameOf(GuiBlendNames, head.blend) << ' ' << std::format("{:08x}", head.color);
    for (const std::size_t corner : CornerVertices)
    {
        for (const std::uint32_t bits : vertices[first + corner].bits)
            out << ' ' << TextOf(std::bit_cast<float>(bits));
    }
    out << ' ' << (head.texture.empty() ? "-" : head.texture) << '\n';
}

void WriteACase(std::ostream& out, const RecordedCase& recorded)
{
    out << "layer " << recorded.screen.width << 'x' << recorded.screen.height << ' ' << recorded.name << '\n';
    if (recorded.vertices.size() % FanSize != 0)
        ADD_FAILURE() << recorded.name << ": " << recorded.vertices.size() << " vertices are not whole quads";
    for (std::size_t first = 0; first + FanSize <= recorded.vertices.size(); first += FanSize)
        WriteAQuad(out, recorded.vertices, first);
    const BatchHandOff& left = recorded.handOff;
    out << "leaves " << TextOf(left.color.red) << ' ' << TextOf(left.color.green) << ' ' << TextOf(left.color.blue)
        << ' ' << TextOf(left.color.alpha) << ' ' << NameOf(BlendNames, left.blend) << ' ' << (left.alphaTest ? 1 : 0)
        << ' ' << (left.texture ? 1 : 0) << '\n';
}
} // namespace

void PrintTo(const DrawnVertex& vertex, std::ostream* out)
{
    const auto [x, y, u, v] = vertex.bits;
    *out << std::format("({:.9g}, {:.9g}) uv ({:.9g}, {:.9g}) color {:08x} {} blend {}", std::bit_cast<float>(x),
                        std::bit_cast<float>(y), std::bit_cast<float>(u), std::bit_cast<float>(v), vertex.color,
                        vertex.texture.empty() ? "untextured" : vertex.texture, static_cast<int>(vertex.blend));
}

void PrintTo(const BatchHandOff& handOff, std::ostream* out)
{
    *out << std::format("color ({}, {}, {}, {}) blend {} alpha test {} texture {}", handOff.color.red,
                        handOff.color.green, handOff.color.blue, handOff.color.alpha, static_cast<int>(handOff.blend),
                        handOff.alphaTest, handOff.texture);
}

std::vector<DrawnVertex> VerticesOf(const Render::SpriteBatch& batch, const TextureNamer& name)
{
    const auto height = static_cast<float>(batch.PixelScreen().height);
    std::vector<DrawnVertex> drawn;
    for (const Render::DrawCommand& command : batch.Commands())
    {
        for (const Render::SpriteVertex& vertex : batch.Vertices().subspan(command.firstVertex, command.vertexCount))
        {
            drawn.push_back({.bits = {Math::Bits(vertex.x), Math::Bits(height - vertex.y), Math::Bits(vertex.u),
                                      Math::Bits(vertex.v)},
                             .color = StraightBytes(vertex.color),
                             .texture = name(command.texture),
                             .blend = GuiBlendOf(command)});
        }
    }
    return drawn;
}

std::vector<DrawnVertex> VerticesOf(const Render::GuiDrawList& list, const TextureNamer& name)
{
    std::vector<DrawnVertex> drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        const std::string texture = name(command.texture);
        for (const std::uint32_t index : list.Indices(command.mesh))
        {
            const Render::GuiVertex& vertex = vertices[index];
            const glm::vec2 position = vertex.position + command.translation;
            drawn.push_back({.bits = {Math::Bits(position.x), Math::Bits(position.y), Math::Bits(vertex.uv.x),
                                      Math::Bits(vertex.uv.y)},
                             .color = vertex.premultipliedRgba,
                             .texture = texture,
                             .blend = command.blend});
        }
    }
    return drawn;
}

void ExpectTheSameVertices(const std::vector<DrawnVertex>& drawn, const std::vector<DrawnVertex>& ported)
{
    const auto [first, other] = std::ranges::mismatch(drawn, ported);
    if (first == drawn.end() && other == ported.end())
        return;
    const auto at = static_cast<std::size_t>(first - drawn.begin());
    ADD_FAILURE() << std::format("{} vertices drawn, {} ported; the first that differs is {}:\n  drawn  ", drawn.size(),
                                 ported.size(), at)
                  << (first != drawn.end() ? ::testing::PrintToString(*first) : std::string("none")) << "\n  ported "
                  << (other != ported.end() ? ::testing::PrintToString(*other) : std::string("none"));
}

void ExpectNoWarning(const RecordingSink& sink)
{
    const auto warning = std::ranges::find(sink.levels, Core::LogLevel::Warning);
    if (warning == sink.levels.end())
        return;
    ADD_FAILURE() << std::ranges::count(sink.levels, Core::LogLevel::Warning)
                  << " warnings, the first: " << sink.lines[static_cast<std::size_t>(warning - sink.levels.begin())];
}

BatchHandOff HandOffOf(const Render::SpriteBatch& batch)
{
    Render::SpriteBatch probe = batch;
    probe.Quad(Render::ScaledQuad(Render::TextureSlot{1}, 0.0f, 0.0f, 1.0f, 1.0f));
    const Render::DrawCommand& command = probe.Commands().back();
    return BatchHandOff{.color = probe.Vertices().back().color,
                        .blend = command.blend,
                        .alphaTest = command.alphaTest,
                        .texture = command.texture.has_value()};
}

std::vector<RecordedCase> ReadRecordedCases(const std::filesystem::path& path)
{
    std::vector<RecordedCase> cases;
    std::ifstream file(path, std::ios::binary);
    EXPECT_TRUE(file.good()) << path.generic_string();
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "layer")
        {
            std::string screen;
            in >> screen;
            cases.push_back(RecordedCase{.name = RestOf(in), .screen = ScreenOf(screen)});
        }
        else if (cases.empty())
            continue;
        else if (kind == "quad")
            ReadAQuad(in, cases.back());
        else if (kind == "leaves")
            cases.back().handOff = HandOffFrom(in);
    }
    return cases;
}

void WriteRecordedCases(const std::filesystem::path& path, const std::vector<RecordedCase>& cases,
                        std::string_view header)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    EXPECT_TRUE(out.good()) << path.generic_string();
    std::istringstream lines{std::string(header)};
    for (std::string line; std::getline(lines, line);)
        out << "# " << line << '\n';
    for (const RecordedCase& recorded : cases)
        WriteACase(out, recorded);
}

bool RecordingGuiData()
{
    return Core::ReadEnvironmentVariable(RecordVariable) == "1";
}

void FailBecauseRecorded(const std::filesystem::path& path)
{
    ADD_FAILURE() << RecordVariable << "=1: wrote " << path.generic_string() << "; run again without it to compare";
}
} // namespace Client::Tests
