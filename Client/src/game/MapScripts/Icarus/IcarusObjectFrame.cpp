#include "MapScripts/Icarus/IcarusObjectFrame.h"

#include "Core/Expected.h"
#include "Particles/KalimaParticleKernels.h"
#include "Particles/ParticleOwner.h"
#include "Particles/Particles.h"
#include "Kernel/WorldObject.h"
#include "Kernel/ObjectPass.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Client::MapScripts::Icarus
{
namespace
{
// 0x603f09..0x6040ac: the clouds' light, 0x3dcccccd in all three components.
constexpr float CloudLight = std::bit_cast<float>(0x3dcccccdu);
constexpr int ManyClouds = 20;
constexpr int FewClouds = 10;
constexpr std::int16_t LastManyClouds = 2;
constexpr std::int16_t LastCloud = 5;
constexpr std::int16_t Flare = 10;
// 0x6040f3: 0x68b18ac, bone 3 from 0x68b181c, in steps of 0x30.
constexpr std::size_t FlareBone = 3;

Core::Expected<void, std::string> Emit(const Kernel::GameObjectPass& pass, std::int32_t type, const glm::vec3& position,
                                       const glm::vec3& angles, const glm::vec3& light, std::int32_t subtype,
                                       float scale, Particles::ParticleOwner owner, std::string_view address)
{
    if (pass.particles == nullptr || pass.random == nullptr)
        return Core::Unexpected(
            std::format("{}: falta el pool de partículas 0x743a198 para {:#x}/{}", address, type, subtype));
    const auto created = pass.particles->CreateOwnedChecked({type, position, angles, light, subtype, scale},
                                                            pass.worldClock, *pass.random, pass.scene, owner);
    if (!created.HasValue())
        return Core::Unexpected(std::format("{}: el alta de {:#x}/{} falla con error {}", address, type, subtype,
                                            static_cast<unsigned>(created.Error())));
    return {};
}
} // namespace

Core::Expected<void, std::string> StepIcarusObjectFrame(Kernel::WorldObject& object, const Kernel::GameObjectPass& pass)
{
    if (object.type >= 0 && object.type <= LastCloud)
    {
        // 0x603f03..0x6040db: with +0x58 at −2 it does not emit; afterwards it leaves it at −2 anyway.
        if (object.state.hiddenMesh != Kernel::HiddenObject)
        {
            const int count = object.type <= LastManyClouds ? ManyClouds : FewClouds;
            const Particles::ParticleOwner owner{Particles::ParticleOwnerKind::WorldObject, object.identity};
            for (int cloud = 0; cloud < count; ++cloud)
            {
                if (auto emitted =
                        Emit(pass, Particles::CloudParticle, object.transform.position, object.transform.angles,
                             glm::vec3(CloudLight), object.type, object.transform.scale, owner, "0x603f3b");
                    !emitted.HasValue())
                    return emitted;
            }
        }
        object.state.hiddenMesh = Kernel::HiddenObject;
        return {};
    }
    if (object.type != Flare)
        return {};
    // 0x6040e9..0x604143: 0x4ec110(bone 3, zero, out, 0) and 0x53fe70(0x5ac, point, angles, 1, 0, 1, 0).
    const auto point = Kernel::ObjectBonePoint(pass, FlareBone, glm::vec3(0.0f));
    if (!point.HasValue())
        return Core::Unexpected(point.Error());
    return Emit(pass, Particles::KalimaFlare, point.Value(), object.transform.angles, glm::vec3(1.0f), 0, 1.0f, {},
                "0x604143");
}
} // namespace Client::MapScripts::Icarus
