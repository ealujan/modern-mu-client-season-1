#include "MapScripts/Crywolf/CrywolfObjectStep.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldObject.h"
#include "Particles/ObjectFire.h"
#include "Terrain/DynamicWorldLight.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstdint>
#include <string>

namespace Client::MapScripts::Crywolf
{
Core::Expected<void, std::string> StepCrywolfObject(Kernel::WorldObject& object, Crt::CrtRandom& random,
                                                    const Kernel::ObjectStepGlobals& globals)
{
    // 0x430429..0x430437: (0.2f; 0.7f; 0.5f), in the ASM's bits.
    constexpr glm::vec3 GlowLight(std::bit_cast<float>(0x3e4ccccdu), std::bit_cast<float>(0x3f333333u),
                                  std::bit_cast<float>(0x3f000000u));
    // 0x6b8a20 (0.6f) and 0x6b8854 (0.2f)
    constexpr float TorchGreen = std::bit_cast<float>(0x3f19999au);
    constexpr float TorchBlue = std::bit_cast<float>(0x3e4ccccdu);
    constexpr std::int32_t GlowRadius = 2;
    constexpr std::int32_t TorchRadius = 3;
    constexpr int TorchMask = 3, TorchBase = 3;
    constexpr float FaintAlpha = std::bit_cast<float>(0x3e4ccccdu);
    switch (object.type)
    {
    case 0x29:
        return Terrain::AddDynamicLight(globals.dynamicLighting, object.transform.position, GlowLight, GlowRadius,
                                        "0x43043e");
    case 0x39:
    case 0x47:
    {
        // 0x43044d..0x430494: fst of the red; the green and the blue come from the unrounded product.
        const auto drawn = static_cast<float>((random.Next() & TorchMask) + TorchBase);
        const float intensity = Particles::FlickeringIntensity(object.flickers[0], drawn, Kernel::TimeOf(globals));
        return Terrain::AddDynamicLight(globals.dynamicLighting, object.transform.position,
                                        Particles::WarmLight(intensity, TorchGreen, TorchBlue), TorchRadius,
                                        "0x430497");
    }
    case 0x51:
        object.alpha = FaintAlpha; // 0x4304a6
        return {};
    case 0x52:
    case 0x53:
    case 0x54:
        object.state.hiddenMesh = Kernel::HiddenObject; // 0x4304b7
        return {};
    default:
        return {};
    }
}
} // namespace Client::MapScripts::Crywolf
