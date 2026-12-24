#include "support/PortedBar.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/FakeTextureStore.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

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
#include <optional>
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
constexpr std::array<std::string_view, 4> LayerNames{"Fondo", "Medidores", "Barra", "Frente"};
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
// A quad's corners 0, 1, 2 and 3 as its six vertices (SpriteBatch's fan).
constexpr std::array<std::size_t, 6> FanCorners{0, 1, 2, 0, 2, 3};
constexpr int HexBase = 16;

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

// The eight hex digits of a float's bits.
std::uint32_t BitsOf(std::istream& in)
{
    std::string text;
    in >> text;
    std::uint32_t bits = 0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), bits, HexBase);
    EXPECT_EQ(read.ec, std::errc{}) << text;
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

void ReadAQuad(std::istream& in, PortedLayer& layer)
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
        layer.vertices.push_back(DrawnVertex{
            .bits = corners[corner], .color = color, .texture = texture, .blend = Named(GuiBlendNames, blend)});
}

LeftState LeftStateOf(std::istream& in)
{
    LeftState state;
    state.color.red = FloatOf(in);
    state.color.green = FloatOf(in);
    state.color.blue = FloatOf(in);
    state.color.alpha = FloatOf(in);
    std::string blend;
    int alphaTest = 0;
    int textureOn = 0;
    in >> blend >> alphaTest >> textureOn;
    state.blend = Named(BlendNames, blend);
    state.alphaTest = alphaTest != 0;
    state.textureOn = textureOn != 0;
    return state;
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

void PrintTo(const LeftState& state, std::ostream* out)
{
    *out << std::format("color ({}, {}, {}, {}) blend {} alpha test {} texture {}", state.color.red, state.color.green,
                        state.color.blue, state.color.alpha, static_cast<int>(state.blend), state.alphaTest,
                        state.textureOn);
}

LeftState StateOf(const Render::SpriteBatch& batch)
{
    Render::SpriteBatch probe = batch;
    probe.Quad(Render::ScaledQuad(Render::TextureSlot{1}, 0.0f, 0.0f, 1.0f, 1.0f));
    const Render::DrawCommand& command = probe.Commands().back();
    return LeftState{.color = probe.Vertices().back().color,
                     .blend = command.blend,
                     .alphaTest = command.alphaTest,
                     .textureOn = command.texture.has_value()};
}

std::string PortedLayerKey(Core::PixelSize screen, std::string_view state, Hud::BarLayer layer)
{
    return std::format("{}x{} {} {}", screen.width, screen.height, state, LayerNames[static_cast<std::size_t>(layer)]);
}

PortedLayers ReadPortedLayers(const std::filesystem::path& path)
{
    PortedLayers layers;
    std::ifstream file(path, std::ios::binary);
    EXPECT_TRUE(file.good()) << path.generic_string();
    PortedLayer* current = nullptr;
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "layer")
            current = &layers[RestOf(in)];
        else if (current == nullptr)
            continue;
        else if (kind == "quad")
            ReadAQuad(in, *current);
        else if (kind == "leaves")
            current->leaves = LeftStateOf(in);
    }
    return layers;
}

std::vector<DrawnVertex> GuiVertices(const Render::GuiDrawList& list, const FakeTextureStore& store, const BarArt& art)
{
    std::vector<DrawnVertex> drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        const std::string texture = art.NameOf(store, command.texture);
        for (const std::uint32_t index : list.Indices(command.mesh))
        {
            const Render::GuiVertex& vertex = vertices[index];
            const glm::vec2 position = vertex.position + command.translation;
            drawn.push_back(
                {.bits = {std::bit_cast<std::uint32_t>(position.x), std::bit_cast<std::uint32_t>(-position.y),
                          std::bit_cast<std::uint32_t>(vertex.uv.x), std::bit_cast<std::uint32_t>(vertex.uv.y)},
                 .color = {std::bit_cast<std::uint32_t>(vertex.color.r), std::bit_cast<std::uint32_t>(vertex.color.g),
                           std::bit_cast<std::uint32_t>(vertex.color.b), std::bit_cast<std::uint32_t>(vertex.color.a)},
                 .texture = texture,
                 .blend = command.blend});
        }
    }
    return drawn;
}
} // namespace Client::Tests
