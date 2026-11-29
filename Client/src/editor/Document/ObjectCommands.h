#pragma once

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// A world's objects added, removed and changed one at a time; every float keeps its bits.
namespace Client::Document
{
class InsertObject final : public Command
{
public:
    InsertObject(std::uint8_t world, std::size_t index, Data::Terrain::TerrainObject object);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::uint8_t m_world;
    std::size_t m_index;
    Data::Terrain::TerrainObject m_object;
};

class EraseObject final : public Command
{
public:
    EraseObject(std::uint8_t world, std::size_t index);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::uint8_t m_world;
    std::size_t m_index;
    // Kept when applied.
    std::optional<Data::Terrain::TerrainObject> m_erased;
};

class SetObject final : public Command
{
public:
    SetObject(std::uint8_t world, std::size_t index, Data::Terrain::TerrainObject object);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::uint8_t m_world;
    std::size_t m_index;
    Data::Terrain::TerrainObject m_object;
    // Kept when applied.
    std::optional<Data::Terrain::TerrainObject> m_before;
};
} // namespace Client::Document
