#include "editor/support/CheckHelpers.h"

#include "Checks/Finding.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Client::Tests
{
std::vector<std::string_view> CodesOf(const std::vector<Checks::Finding>& findings)
{
    std::vector<std::string_view> codes;
    codes.reserve(findings.size());
    for (const Checks::Finding& finding : findings)
    {
        codes.push_back(finding.code);
    }
    return codes;
}

void PaintBothCopies(Document::DocumentState& state, int left, int top, int right, int bottom, std::uint8_t value)
{
    Document::World& world = state.worlds.at(1);
    for (int y = top; y < bottom; ++y)
    {
        for (int x = left; x < right; ++x)
        {
            const std::size_t cell =
                Data::Terrain::CellIndex(static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y));
            world.attributes->cells[cell] = value;
            world.serverAttributes->cells[cell] = value;
        }
    }
}
} // namespace Client::Tests
