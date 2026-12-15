#include "support/PortedBar.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::array<std::string_view, 4> LayerNames{"Fondo", "Medidores", "Barra", "Frente"};
} // namespace

std::string PortedLayerKey(Core::PixelSize screen, std::string_view state, Hud::BarLayer layer)
{
    return std::format("{}x{} {} {}", screen.width, screen.height, state, LayerNames[static_cast<std::size_t>(layer)]);
}

PortedLayers ReadPortedLayers(const std::filesystem::path& path)
{
    PortedLayers layers;
    for (RecordedCase& recorded : ReadRecordedCases(path))
    {
        std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
        layers.emplace(std::move(key), std::move(recorded));
    }
    return layers;
}

std::vector<DrawnVertex> GuiVertices(const Render::GuiDrawList& list, const FakeTextureStore& store, const BarArt& art)
{
    return VerticesOf(list,
                      [&art, &store](std::optional<Render::TextureSlot> slot) { return art.NameOf(store, slot); });
}
} // namespace Client::Tests
