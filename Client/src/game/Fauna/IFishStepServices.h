#pragma once

#include "Core/Expected.h"
#include "Kernel/JointRequest.h"
#include "Kernel/StepTime.h"
#include "Maps/MapId.h"
#include "Math/OriginalRotation.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace Client::Fauna
{
inline constexpr std::size_t FishPoolSize = 10;

// References to canonical storage. No field is initialized when building the view.
struct FishStepView
{
    std::uint8_t& active;
    std::int16_t& model;
    std::int32_t& counter;
    float& scale;
    glm::vec3& position;
    glm::vec3& angles;
    glm::vec3& previousPosition;
    std::int32_t& field58;
    std::int32_t& timer;
    std::int32_t& field64;
    float& oscillation;
    float& phase;
    std::uint8_t& field8f;
    Math::OriginalMatrix& matrix;
    float& aheadX;
    float& aheadY;
    float& speed;
    float& turnRate;
    std::uint8_t& fieldE8;
    glm::vec3& light;
    std::uint8_t& action;
    std::uint8_t& previousAction;
    float& frame;
    float& previousFrame;
    std::uint8_t& field16d;
    float& field170;
    float& field174;
    // Stable identity of the canonical slot/subsystem, valid for the whole retention in effects/audio. Core provides
    // it: it is never the address of this view or of a temporary request.
    void* context;
};

struct FishHeroView
{
    const glm::vec3& position;
    const std::uint8_t& flag;
};

struct FishStepWorld
{
    const Maps::MapId& map;
    const FishHeroView* const& hero;
    std::span<const std::uint8_t> surfaces;
    std::span<const std::uint16_t> attributes;
};

struct FishModelStepView
{
    std::uint8_t& action;
    void* identity; // Opaque identity of the borrowed model, never an owner.
};

// Every service is mandatory when reached. Expected carries binding failures; ignored native returns stay ignored,
// without turning AL/EAX into a universal success. Conditional PC53/RN: no x87 traps/status. The math backend must
// reuse OriginalRetainedMath; this interface brings in no alternative algorithm, RNG, pool or clock.
class IFishStepServices
{
public:
    virtual ~IFishStepServices() = default;
    [[nodiscard]] virtual Core::Expected<std::int32_t, std::error_code> Random() = 0;
    [[nodiscard]] virtual Core::Expected<std::int32_t, std::error_code> Truncate(double value) = 0;
    [[nodiscard]] virtual Core::Expected<std::uint8_t, std::error_code> EventGate() = 0;
    [[nodiscard]] virtual Core::Expected<std::uint32_t, std::error_code>
    CreateEffect(const Kernel::JointRequest& request) = 0;
    [[nodiscard]] virtual Core::Expected<double, std::error_code> Height(float x, float y) = 0;
    [[nodiscard]] virtual Core::Expected<FishModelStepView, std::error_code> LookupModel(std::int16_t model) = 0;
    [[nodiscard]] virtual Core::Expected<std::uint8_t, std::error_code>
    AdvanceModel(FishModelStepView model, FishStepView& fish, float speed) = 0;
    [[nodiscard]] virtual Core::Expected<void, std::error_code> Move(FishStepView& fish, std::int32_t mode) = 0;
    [[nodiscard]] virtual Core::Expected<void, std::error_code> Steer(FishStepView& fish, std::size_t index,
                                                                      std::span<FishStepView, FishPoolSize> pool) = 0;
    [[nodiscard]] virtual Core::Expected<void, std::error_code> AngleMatrix(FishStepView& fish) = 0;
    [[nodiscard]] virtual Core::Expected<glm::vec3, std::error_code> Rotate(const glm::vec3& input,
                                                                            const Math::OriginalMatrix& matrix) = 0;
    [[nodiscard]] virtual Core::Expected<std::int32_t, std::error_code> Sound(std::int32_t id, void* context,
                                                                              std::int32_t mode) = 0;
    [[nodiscard]] virtual Core::Expected<void, std::error_code> Finalize(FishStepView& fish) = 0;
    // Pure boundary without mutations: SineProductPC53(double(phase), F32 bits 0x3ecccccd). Returns the retained
    // product before adding 0.5 PC53 and storing F32; profile errors when reached.
    [[nodiscard]] virtual Core::Expected<double, std::error_code> OscillationProductPC53(float phase) = 0;
    // ADR 0030: the world's time base.
    [[nodiscard]] virtual const Kernel::StepTime& Time()
    {
        return Kernel::OriginalStepTime();
    }
};
} // namespace Client::Fauna
