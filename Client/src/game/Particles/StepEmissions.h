#pragma once

#include "GameApi.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainLighting.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <vector>

// ADR 0030: what an own step leaves only for the next draw, the frame sprites (0x5491e0) and the dynamic lights
// (0x5f9780). At 60 the own step runs on the 40 ms marks, and the steps up to the next mark leave it again where its
// emitter went since, so it shows in every draw as it does in every frame of the original.
namespace Client::Particles
{
class Particles;

struct StepEmissions
{
    std::vector<Sprite> sprites;
    std::vector<Terrain::TerrainLightAdd> lights;
    // Where the emitter was when it left them.
    glm::vec3 origin{};
    // The slots of the particles the own step made, which go along with the emitter up to the next mark, and where the
    // emitter was when they last went along.
    std::vector<std::size_t> particles;
    glm::vec3 particlesAt{};
};

// The tables an own step leaves them in; any may be null.
struct EmissionTables
{
    FrameSprites* sprites = nullptr;
    Terrain::TerrainLighting* lighting = nullptr;
    Particles* particles = nullptr;
};

// While it lives, what reaches the tables is also copied to `emissions`, emptied first.
class GAME_API RecordedEmissions
{
public:
    RecordedEmissions(StepEmissions& emissions, const EmissionTables& tables);
    ~RecordedEmissions();
    RecordedEmissions(const RecordedEmissions&) = delete;
    RecordedEmissions& operator=(const RecordedEmissions&) = delete;
    RecordedEmissions(RecordedEmissions&&) = delete;
    RecordedEmissions& operator=(RecordedEmissions&&) = delete;

private:
    EmissionTables m_tables;
    std::vector<Sprite>* m_previousSprites = nullptr;
    std::vector<Terrain::TerrainLightAdd>* m_previousLights = nullptr;
    std::vector<std::size_t>* m_previousParticles = nullptr;
};

// Leaves them again in the tables, moved by `offset`.
GAME_API void EmitAgain(const StepEmissions& emissions, const glm::vec3& offset, const EmissionTables& tables);

// The particles the own step made move as far as the emitter went since they last moved, to `emitter`; one that died
// stays where it is.
GAME_API void BringTheParticlesAlong(StepEmissions& emissions, const glm::vec3& emitter, Particles* particles);
} // namespace Client::Particles
