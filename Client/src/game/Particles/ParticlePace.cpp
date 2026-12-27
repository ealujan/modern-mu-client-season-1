#include "Particles/ParticlePace.h"

#include "Kernel/StepChange.h"
#include "Kernel/StepTime.h"
#include "Particles/Particles.h"
#include "Particles/PortableParticleTrigonometry.h"
#include "Particles/StepEmissions.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Particles
{
namespace
{
// Where the way an own step took a particle starts. 0x540112 and 0x544a9d: Swell Life's light is created where its
// flare stands, the place of the cast, and its first step puts it on its owner's bone, raised by its lift. No draw of
// the original shows it at the cast's place, so of that step only the lift is a way to spread.
glm::vec3 StartOfTheWay(const Particle& particle, const ParticleBefore& was)
{
    const bool bornInThisStep = particle.type == SwellLifeParticle && particle.subtype == SwellLifeParticleSubtype &&
                                was.life == SwellLifeParticleLife;
    if (!bornInThisStep)
        return was.position;
    return particle.position - glm::vec3(0.0f, 0.0f, particle.verticalSpeed);
}
} // namespace

std::vector<ParticleBefore> BeforeTheOwnSteps(std::span<const Particle> particles)
{
    std::vector<ParticleBefore> before;
    before.reserve(particles.size());
    for (const Particle& particle : particles)
        before.push_back({particle.alive, particle.position, particle.angles, particle.light, particle.scale,
                          particle.rotation, particle.life});
    return before;
}

void SpreadTheOwnSteps(std::span<Particle> particles, std::span<const ParticleBefore> before,
                       const Kernel::StepTime& time)
{
    PortableParticleTrigonometry trigonometry;
    for (std::size_t slot = 0; slot < particles.size() && slot < before.size(); ++slot)
    {
        Particle& particle = particles[slot];
        Kernel::StepChange& change = particle.stepChange;
        const ParticleBefore& was = before[slot];
        if (!particle.alive || !was.alive)
        {
            change = {};
            continue;
        }
        const glm::vec3 start = StartOfTheWay(particle, was);
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            change.motion[axis] = particle.position[axis] - start[axis];
            particle.position[axis] = time.Spread(start[axis], particle.position[axis]); // 0x4e98d0
            change.turn[axis] = Kernel::TurnBetween(was.angles[axis], particle.angles[axis]);
            particle.angles[axis] =
                time.Spread(particle.angles[axis] - change.turn[axis], particle.angles[axis]); // 0x5446e0
            change.fade[axis] = particle.light[axis] - was.light[axis];
            particle.light[axis] = time.Spread(was.light[axis], particle.light[axis]); // 0x5446e0
        }
        change.growth = particle.scale - was.scale;
        particle.scale = time.Spread(was.scale, particle.scale); // 0x5446e0
        change.spin = Kernel::TurnBetween(was.rotation, particle.rotation);
        particle.rotation = time.Spread(particle.rotation - change.spin, particle.rotation); // 0x5446e0
        PlaceTheOrbit(particle, time.SinceTheMark(), trigonometry);                          // 0x5471bd
    }
}

void GoOnWithTheOwnSteps(std::span<Particle> particles, const Kernel::StepTime& time)
{
    PortableParticleTrigonometry trigonometry;
    for (Particle& particle : particles)
    {
        if (!particle.alive)
            continue;
        const Kernel::StepChange& change = particle.stepChange;
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            particle.position[axis] += time.Rate(change.motion[axis]);                                     // 0x4e98d0
            particle.angles[axis] += time.Rate(change.turn[axis]);                                         // 0x5446e0
            particle.light[axis] = Kernel::GoOnToZero(particle.light[axis], time.Rate(change.fade[axis])); // 0x5446e0
        }
        particle.scale = Kernel::GoOnToZero(particle.scale, time.Rate(change.growth)); // 0x5446e0
        particle.rotation += time.Rate(change.spin);                                   // 0x5446e0
        PlaceTheOrbit(particle, time.SinceTheMark(), trigonometry);                    // 0x5471bd
    }
}

void KeepTheEmissions(std::span<Particle> particles)
{
    for (Particle& particle : particles)
        if (particle.alive)
            particle.emissions.origin = particle.position;
}

void EmitWhatTheOwnStepsLeft(std::span<const Particle> particles, const EmissionTables& tables)
{
    for (const Particle& particle : particles)
        if (particle.alive)
            EmitAgain(particle.emissions, particle.position - particle.emissions.origin, tables);
}
} // namespace Client::Particles
