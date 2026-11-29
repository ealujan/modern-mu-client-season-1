#pragma once

#include "Document/CellCommands.h"
#include "Document/DocumentState.h"

#include <vector>

// A cell layer as floats, what a stroke works on: its bytes are rounded once, when the stroke ends.
namespace Client::Tools
{
class StrokeCopy
{
public:
    StrokeCopy() = default;
    StrokeCopy(const Document::World& world, Document::CellLayer layer);

    [[nodiscard]] float At(int x, int y) const;
    [[nodiscard]] float& At(int x, int y);

    // The rectangle as it was and as the stroke leaves it, each value rounded and clamped to a byte.
    [[nodiscard]] Document::CellPatch Patch(Document::CellRect rect) const;

private:
    const Document::World* m_world = nullptr;
    Document::CellLayer m_layer = Document::CellLayer::Heights;
    std::vector<float> m_values;
};
} // namespace Client::Tools
