#include "Document/ObjectCommands.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Client::Document
{
namespace
{
using Data::Terrain::TerrainObject;

std::vector<TerrainObject>& ObjectsOf(DocumentState& state, std::uint8_t number)
{
    const auto world = state.worlds.find(number);
    assert(world != state.worlds.end() && world->second.objects.has_value());
    return world->second.objects->objects;
}

DocumentChange ObjectsChanged(std::uint8_t world)
{
    return {{{FileKind::Objects, world}}};
}

std::string OfTheWorld(std::size_t index, std::uint8_t world)
{
    return std::to_string(index) + " of World" + std::to_string(world);
}

void Insert(std::vector<TerrainObject>& objects, std::size_t index, const TerrainObject& object)
{
    assert(index <= objects.size());
    objects.insert(objects.begin() + static_cast<std::ptrdiff_t>(index), object);
}

TerrainObject Erase(std::vector<TerrainObject>& objects, std::size_t index)
{
    assert(index < objects.size());
    const TerrainObject erased = objects[index];
    objects.erase(objects.begin() + static_cast<std::ptrdiff_t>(index));
    return erased;
}
} // namespace

InsertObject::InsertObject(std::uint8_t world, std::size_t index, TerrainObject object)
    : m_world(world), m_index(index), m_object(object)
{
}

DocumentChange InsertObject::Apply(DocumentState& state)
{
    Insert(ObjectsOf(state, m_world), m_index, m_object);
    return ObjectsChanged(m_world);
}

DocumentChange InsertObject::Revert(DocumentState& state)
{
    Erase(ObjectsOf(state, m_world), m_index);
    return ObjectsChanged(m_world);
}

std::string InsertObject::Describe() const
{
    return "Add object " + std::to_string(m_index) + " to World" + std::to_string(m_world);
}

EraseObject::EraseObject(std::uint8_t world, std::size_t index) : m_world(world), m_index(index) {}

DocumentChange EraseObject::Apply(DocumentState& state)
{
    m_erased = Erase(ObjectsOf(state, m_world), m_index);
    return ObjectsChanged(m_world);
}

DocumentChange EraseObject::Revert(DocumentState& state)
{
    assert(m_erased.has_value());
    Insert(ObjectsOf(state, m_world), m_index, *m_erased);
    return ObjectsChanged(m_world);
}

std::string EraseObject::Describe() const
{
    return "Delete object " + OfTheWorld(m_index, m_world);
}

SetObject::SetObject(std::uint8_t world, std::size_t index, TerrainObject object)
    : m_world(world), m_index(index), m_object(object)
{
}

DocumentChange SetObject::Apply(DocumentState& state)
{
    std::vector<TerrainObject>& objects = ObjectsOf(state, m_world);
    assert(m_index < objects.size());
    m_before = objects[m_index];
    objects[m_index] = m_object;
    return ObjectsChanged(m_world);
}

DocumentChange SetObject::Revert(DocumentState& state)
{
    std::vector<TerrainObject>& objects = ObjectsOf(state, m_world);
    assert(m_index < objects.size() && m_before.has_value());
    objects[m_index] = *m_before;
    return ObjectsChanged(m_world);
}

std::string SetObject::Describe() const
{
    return "Change object " + OfTheWorld(m_index, m_world);
}
} // namespace Client::Document
