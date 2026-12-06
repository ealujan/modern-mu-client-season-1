#include "Particles/StepEmissions.h"

#include "Particles/Particles.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainLighting.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace Client::Particles
{
RecordedEmissions::RecordedEmissions(StepEmissions& emissions, const EmissionTables& tables) : m_tables(tables)
{
    emissions.sprites.clear();
    emissions.lights.clear();
    emissions.particles.clear();
    if (m_tables.sprites != nullptr)
        m_previousSprites = m_tables.sprites->Record(&emissions.sprites);
    if (m_tables.lighting != nullptr)
        m_previousLights = std::exchange(m_tables.lighting->journal, &emissions.lights);
    if (m_tables.particles != nullptr)
        m_previousParticles = m_tables.particles->Record(&emissions.particles);
}

RecordedEmissions::~RecordedEmissions()
{
    if (m_tables.sprites != nullptr)
        m_tables.sprites->Record(m_previousSprites);
    if (m_tables.lighting != nullptr)
        m_tables.lighting->journal = m_previousLights;
    if (m_tables.particles != nullptr)
        m_tables.particles->Record(m_previousParticles);
}

void EmitAgain(const StepEmissions& emissions, const glm::vec3& offset, const EmissionTables& tables)
{
    if (tables.sprites != nullptr)
        for (const Sprite& sprite : emissions.sprites)
            static_cast<void>(tables.sprites->Create(sprite.texture, sprite.position + offset, sprite.scale,
                                                     sprite.light, sprite.rotation, sprite.blend));
    if (tables.lighting != nullptr)
        for (const Terrain::TerrainLightAdd& light : emissions.lights)
            Terrain::AddTerrainLight(*tables.lighting, light.worldX + offset.x, light.worldY + offset.y, light.color,
                                     light.radius);
}

void BringTheParticlesAlong(StepEmissions& emissions, const glm::vec3& emitter, Particles* particles)
{
    const glm::vec3 moved = emitter - emissions.particlesAt;
    emissions.particlesAt = emitter;
    if (particles == nullptr || moved == glm::vec3(0.0f))
        return;
    const std::span<Particle> all = particles->All();
    for (const std::size_t slot : emissions.particles)
        if (slot < all.size() && all[slot].alive)
            all[slot].position += moved;
}
} // namespace Client::Particles
