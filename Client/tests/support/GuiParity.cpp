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
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <istream>
#include <iterator>
#include <optional>
#include <ostream>
#include <span>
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
// A float as the eight hex digits of its bits.
constexpr std::size_t HexDigits = 8;
constexpr int HexBase = 16;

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

// A coordinate's bits, with a -0 as the +0 it draws as: the GUI's mesh holds a ported blend's y negated, so the top row
// of a canvas that starts at the screen's top comes back as -0 where the batch has 0.
std::uint32_t PositionBits(float value)
{
    return value == 0.0f ? 0u : Math::Bits(value);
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

std::string HexOf(std::uint32_t bits)
{
    return std::format("{:08x}", bits);
}

std::string HexOf(float value)
{
    return HexOf(std::bit_cast<std::uint32_t>(value));
}

// The bits a token holds: exactly eight hex digits, or a failure (a partial token such as "1.5" or "3f80zzzz" is not
// read as the number it starts with).
std::uint32_t BitsOf(std::istream& in)
{
    std::string text;
    in >> text;
    std::uint32_t bits = 0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), bits, HexBase);
    if (text.size() != HexDigits || read.ec != std::errc{} || read.ptr != text.data() + text.size())
    {
        ADD_FAILURE() << "a float in the recording is not eight hex digits: \"" << text << '"';
        return 0;
    }
    return bits;
}

float FloatOf(std::istream& in)
{
    return std::bit_cast<float>(BitsOf(in));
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
    in >> blend;
    std::array<std::uint32_t, 4> color{};
    for (std::uint32_t& channel : color)
        channel = BitsOf(in);
    std::array<std::array<std::uint32_t, 4>, 4> corners{};
    for (auto& corner : corners)
    {
        for (std::uint32_t& bits : corner)
            bits = BitsOf(in);
    }
    std::string texture = RestOf(in);
    if (texture == "-")
        texture.clear();
    for (const std::size_t corner : FanCorners)
        recorded.vertices.push_back(DrawnVertex{
            .bits = corners[corner], .color = color, .texture = texture, .blend = Named(GuiBlendNames, blend)});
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

// Whether a record has the tokens its kind needs: a quad its blend, 4 + 16 numbers and a texture, leaves 7.
bool IsWhole(const std::string& line, std::string_view kind)
{
    constexpr std::size_t QuadTokens = 1 + 1 + 4 + 16 + 1;
    constexpr std::size_t LeavesTokens = 1 + 4 + 3;
    std::istringstream in(line);
    const auto count = static_cast<std::size_t>(std::distance(std::istream_iterator<std::string>(in), {}));
    const bool whole = kind == "quad" ? count >= QuadTokens : count == LeavesTokens;
    if (!whole)
        ADD_FAILURE() << "a short or long \"" << kind << "\" record: " << line;
    return whole;
}

// Whether six vertices are one quad's fan (corners 0, 1, 2, 0, 2, 3) of one color, texture and blend: what a "quad"
// record holds.
bool IsAFan(std::span<const DrawnVertex> six)
{
    const bool sameCorners = six[3].bits == six[0].bits && six[4].bits == six[2].bits;
    return sameCorners && std::ranges::all_of(six,
                                              [&six](const DrawnVertex& vertex) {
                                                  return vertex.color == six[0].color &&
                                                         vertex.texture == six[0].texture &&
                                                         vertex.blend == six[0].blend;
                                              });
}

void WriteAQuad(std::ostream& out, const RecordedCase& recorded, std::size_t first)
{
    const std::span<const DrawnVertex> six = std::span(recorded.vertices).subspan(first, FanSize);
    if (!IsAFan(six))
        ADD_FAILURE() << recorded.name << ": the vertices from " << first << " are not one quad's fan of one color";
    out << "quad " << NameOf(GuiBlendNames, six[0].blend);
    for (const std::uint32_t channel : six[0].color)
        out << ' ' << HexOf(channel);
    for (const std::size_t corner : CornerVertices)
    {
        for (const std::uint32_t bits : six[corner].bits)
            out << ' ' << HexOf(bits);
    }
    out << ' ' << (six[0].texture.empty() ? "-" : six[0].texture) << '\n';
}

void WriteACase(std::ostream& out, const RecordedCase& recorded)
{
    out << "layer " << recorded.screen.width << 'x' << recorded.screen.height << ' ' << recorded.name << '\n';
    if (recorded.vertices.size() % FanSize != 0)
        ADD_FAILURE() << recorded.name << ": " << recorded.vertices.size() << " vertices are not whole quads";
    for (std::size_t first = 0; first + FanSize <= recorded.vertices.size(); first += FanSize)
        WriteAQuad(out, recorded, first);
    const BatchHandOff& left = recorded.handOff;
    out << "leaves " << HexOf(left.color.red) << ' ' << HexOf(left.color.green) << ' ' << HexOf(left.color.blue) << ' '
        << HexOf(left.color.alpha) << ' ' << NameOf(BlendNames, left.blend) << ' ' << (left.alphaTest ? 1 : 0) << ' '
        << (left.texture ? 1 : 0) << '\n';
}

void WriteHeader(std::ostream& out, std::string_view header)
{
    std::istringstream lines{std::string(header)};
    for (std::string line; std::getline(lines, line);)
        out << "# " << line << '\n';
}

// The lines the recording of `cases` has, as WriteRecordedCases writes them.
std::vector<std::string> LinesOf(const std::vector<RecordedCase>& cases)
{
    std::ostringstream out;
    for (const RecordedCase& recorded : cases)
        WriteACase(out, recorded);
    std::istringstream in(out.str());
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
        lines.push_back(line);
    return lines;
}

std::vector<std::string> Differences(const std::vector<std::string>& played, const std::vector<std::string>& recorded)
{
    std::vector<std::string> differ;
    if (played.size() != recorded.size())
        differ.push_back(std::format("{} lines played, {} recorded", played.size(), recorded.size()));
    for (std::size_t line = 0; line < std::min(played.size(), recorded.size()); ++line)
    {
        if (played[line] != recorded[line])
            differ.push_back(std::format("line {}:\n  played   {}\n  recorded {}", line, played[line], recorded[line]));
    }
    return differ;
}
} // namespace

void PrintTo(const DrawnVertex& vertex, std::ostream* out)
{
    const auto [x, y, u, v] = vertex.bits;
    const auto [red, green, blue, alpha] = vertex.color;
    *out << std::format("({:.9g}, {:.9g}) uv ({:.9g}, {:.9g}) color ({:.9g}, {:.9g}, {:.9g}, {:.9g}) {} blend {}",
                        std::bit_cast<float>(x), std::bit_cast<float>(y), std::bit_cast<float>(u),
                        std::bit_cast<float>(v), std::bit_cast<float>(red), std::bit_cast<float>(green),
                        std::bit_cast<float>(blue), std::bit_cast<float>(alpha),
                        vertex.texture.empty() ? "untextured" : vertex.texture, static_cast<int>(vertex.blend));
}

void PrintTo(const BatchHandOff& handOff, std::ostream* out)
{
    *out << std::format("color ({}, {}, {}, {}) blend {} alpha test {} texture {}", handOff.color.red,
                        handOff.color.green, handOff.color.blue, handOff.color.alpha, static_cast<int>(handOff.blend),
                        handOff.alphaTest, handOff.texture);
}

std::array<std::uint32_t, 4> BitsOfColor(const glm::vec4& color)
{
    return {Math::Bits(color.r), Math::Bits(color.g), Math::Bits(color.b), Math::Bits(color.a)};
}

std::vector<DrawnVertex> VerticesOf(const Render::SpriteBatch& batch, const TextureNamer& name)
{
    std::vector<DrawnVertex> drawn;
    for (const Render::DrawCommand& command : batch.Commands())
    {
        for (const Render::SpriteVertex& vertex : batch.Vertices().subspan(command.firstVertex, command.vertexCount))
        {
            drawn.push_back({.bits = {PositionBits(vertex.x), PositionBits(vertex.y), PositionBits(vertex.u),
                                      PositionBits(vertex.v)},
                             .color = {Math::Bits(vertex.color.red), Math::Bits(vertex.color.green),
                                       Math::Bits(vertex.color.blue), Math::Bits(vertex.color.alpha)},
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
            const float y = Render::UsesSpriteSpace(command.blend) ? -position.y : position.y;
            drawn.push_back({.bits = {PositionBits(position.x), PositionBits(y), PositionBits(vertex.uv.x),
                                      PositionBits(vertex.uv.y)},
                             .color = BitsOfColor(vertex.color),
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

std::string HandOffText(const BatchHandOff& handOff)
{
    return std::format(
        "{:08x},{:08x},{:08x},{:08x} blend={} alphaTest={} texture={}", std::bit_cast<std::uint32_t>(handOff.color.red),
        std::bit_cast<std::uint32_t>(handOff.color.green), std::bit_cast<std::uint32_t>(handOff.color.blue),
        std::bit_cast<std::uint32_t>(handOff.color.alpha), static_cast<int>(handOff.blend), handOff.alphaTest ? 1 : 0,
        handOff.texture ? 1 : 0);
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
        if (line.empty() || line.starts_with('#'))
            continue;
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "layer")
        {
            std::string screen;
            in >> screen;
            cases.push_back(RecordedCase{.name = RestOf(in), .screen = ScreenOf(screen)});
        }
        else if (cases.empty() || (kind != "quad" && kind != "leaves"))
            ADD_FAILURE() << path.generic_string() << ": "
                          << (cases.empty() ? "a record before any layer: " : "an unknown record: ") << line;
        else if (!IsWhole(line, kind))
            continue;
        else if (kind == "quad")
            ReadAQuad(in, cases.back());
        else
            cases.back().handOff = HandOffFrom(in);
    }
    return cases;
}

void WriteRecordedCases(const std::filesystem::path& path, const std::vector<RecordedCase>& cases,
                        std::string_view header)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    EXPECT_TRUE(out.good()) << path.generic_string();
    WriteHeader(out, header);
    for (const RecordedCase& recorded : cases)
        WriteACase(out, recorded);
}

std::vector<std::string> ReadLines(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    EXPECT_TRUE(file.good()) << path.generic_string();
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (!line.starts_with('#'))
            lines.push_back(line);
    }
    return lines;
}

void WriteLines(const std::filesystem::path& path, const std::vector<std::string>& lines, std::string_view header)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    EXPECT_TRUE(out.good()) << path.generic_string();
    WriteHeader(out, header);
    for (const std::string& line : lines)
        out << line << '\n';
}

bool RecordingGuiData()
{
    return Core::ReadEnvironmentVariable(RecordVariable) == "1";
}

void FailBecauseRecorded(const std::filesystem::path& path)
{
    ADD_FAILURE() << RecordVariable << "=1: wrote " << path.generic_string() << "; run again without it to compare";
}

std::vector<std::string> CompareOrRecord(const std::filesystem::path& path, const std::vector<std::string>& played,
                                         std::string_view header)
{
    if (RecordingGuiData())
    {
        WriteLines(path, played, header);
        FailBecauseRecorded(path);
        return {};
    }
    return Differences(played, ReadLines(path));
}

std::vector<std::string> CompareOrRecord(const std::filesystem::path& path, const std::vector<RecordedCase>& played,
                                         std::string_view header)
{
    if (RecordingGuiData())
    {
        WriteRecordedCases(path, played, header);
        FailBecauseRecorded(path);
        return {};
    }
    return Differences(LinesOf(played), LinesOf(ReadRecordedCases(path)));
}

std::vector<std::string> DifferencesFromTheRecorded(const std::filesystem::path& path,
                                                    const std::vector<std::string>& played, const RecordedPart& part)
{
    std::vector<std::string> recorded = ReadLines(path);
    std::erase_if(recorded, [&part](const std::string& line) { return !part(line); });
    return Differences(played, recorded);
}

std::vector<std::string> DifferencesFromTheRecorded(const std::filesystem::path& path,
                                                    const std::vector<RecordedCase>& played, const RecordedPart& part)
{
    std::vector<RecordedCase> recorded = ReadRecordedCases(path);
    std::erase_if(recorded, [&part](const RecordedCase& one) { return !part(one.name); });
    return Differences(LinesOf(played), LinesOf(recorded));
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
