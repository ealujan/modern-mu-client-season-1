#pragma once

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "support/BarArt.h"
#include "support/FakeTextureStore.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

// The bar's ported drawing (Hud::BarDrawing, deleted in bar Task 7) as test data: for each of BarStates at 1024 × 768
// and 1920 × 1080, each layer's vertices as the documents must give them and the batch state it left for the next
// ported piece. Recorded from the live drawing before it was deleted (data/bar/ported-layers.txt), so the check
// outlives it.
namespace Client::Tests
{
// A drawn vertex: where it lands (x, then y up as the batch keeps it, as GL's pixels) and its UV, and its straight
// color (red, green, blue, alpha), each as float bits, what draws it (the art's file, a text's pixels or nothing) and
// its blend.
struct DrawnVertex
{
    std::array<std::uint32_t, 4> bits{};
    std::array<std::uint32_t, 4> color{};
    std::string texture;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;

    friend bool operator==(const DrawnVertex&, const DrawnVertex&) = default;
};

void PrintTo(const DrawnVertex& vertex, std::ostream* out);

// What the batch gives the next quad after a ported layer: its color, its blend, its alpha test and whether its
// texture is on.
struct LeftState
{
    Render::Color color{};
    Render::BlendMode blend = Render::BlendMode::Alpha;
    bool alphaTest = true;
    bool textureOn = true;

    friend bool operator==(const LeftState&, const LeftState&) = default;
};

void PrintTo(const LeftState& state, std::ostream* out);

// What the batch gives a quad drawn now, read from a probe quad on a copy of it.
[[nodiscard]] LeftState StateOf(const Render::SpriteBatch& batch);

struct PortedLayer
{
    // Six for each quad, in the fan's order.
    std::vector<DrawnVertex> vertices;
    LeftState leaves;
};

// By PortedLayerKey.
using PortedLayers = std::map<std::string, PortedLayer, std::less<>>;

[[nodiscard]] std::string PortedLayerKey(Core::PixelSize screen, std::string_view state, Hud::BarLayer layer);

// The recording, one record per line, every float as the eight hex digits of its bits (a NaN has no stable text):
// "layer" (the screen as <width>x<height>, the state and the layer's name), "quad" (its GUI blend, its color's four
// channels, its four corners' x, y up, u and v, and its texture, "-" for none) and "leaves" (the color's four channels,
// the blend, the alpha test and the texture switch). A line end of \r\n reads as \n.
[[nodiscard]] PortedLayers ReadPortedLayers(const std::filesystem::path& path);

// The vertices of `list`'s commands in the recording's terms: each index's vertex moved by its command's translation
// (a straight blend's mesh keeps -y, y up negated, so that the batch's y survives exactly), its color, its texture
// named by `art` from `store`, the host's, and its blend.
[[nodiscard]] std::vector<DrawnVertex> GuiVertices(const Render::GuiDrawList& list, const FakeTextureStore& store,
                                                   const BarArt& art);
} // namespace Client::Tests
