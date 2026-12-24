#pragma once

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/GuiDrawList.h"
#include "support/BarArt.h"
#include "support/FakeTextureStore.h"
#include "support/GuiParity.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// The bar's ported drawing (Hud::BarDrawing, deleted in bar Task 7) as test data: for each of BarStates at 1024 × 768
// and 1920 × 1080, each layer's vertices as the documents must give them and the batch state it left for the next
// ported piece. Recorded from the live drawing before it was deleted (data/bar/ported-layers.txt), so the check
// outlives it. The recording's types and format are GuiParity's (RecordedCase); this adds the bar's names for them.
namespace Client::Tests
{
// By PortedLayerKey.
using PortedLayers = std::map<std::string, RecordedCase, std::less<>>;

[[nodiscard]] std::string PortedLayerKey(Core::PixelSize screen, std::string_view state, Hud::BarLayer layer);

// ReadRecordedCases(path) by key.
[[nodiscard]] PortedLayers ReadPortedLayers(const std::filesystem::path& path);

// The vertices of `list`'s commands in the recording's terms (VerticesOf), the bar's art named by `art` from `store`,
// the host's.
[[nodiscard]] std::vector<DrawnVertex> GuiVertices(const Render::GuiDrawList& list, const FakeTextureStore& store,
                                                   const BarArt& art);
} // namespace Client::Tests
