#include "Camera/GameCamera.h"

#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Maps/MapId.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Math/OriginalRotation.h"
#include "Math/RoundedMath.h"
#include "Render/Pass3D.h"
#include "Terrain/TerrainCulling.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace Client::Camera
{
namespace
{
// 06 § La cámara del juego: 0x635ae0's constants, with the bits of its .data.
constexpr std::uint8_t FixedHeightAttribute = 0x40;
constexpr std::uint8_t ZoomAttribute = 0x80;
constexpr std::uint8_t RockingMap = Maps::LowByte(Maps::ExileMap);
constexpr std::uint8_t WebzenMap = Maps::LowByte(Maps::ArenaMap);
constexpr std::uint8_t CastleMap = Maps::LowByte(Maps::CastleSiegeMap);
constexpr float HeightOffset = 150.0f;
constexpr float CastleHeight = 255.0f;
constexpr float AttributeHeight = 1201.0f;
constexpr float ZoomStep = 10.0f;
constexpr float ZoomLimit = 200.0f;
constexpr float ZoomYaw = -45.0f;
constexpr double Third = Math::ThirdAsDouble;
constexpr double RockingPitchRate = std::bit_cast<float>(std::uint32_t{0x3a03126f});
constexpr double RockingYRate = std::bit_cast<float>(std::uint32_t{0x3a51b717});
constexpr std::array<float, 5> LevelFar{2000.0f, 2500.0f, 2600.0f, 2950.0f, 3200.0f};
constexpr float LoginFar = 20400.0f;
constexpr float SelectionFar = std::bit_cast<float>(std::uint32_t{0x4633ff9a});
constexpr float WebzenFar = 5000.0f;
// 0x6361e3..0x636231 (table 0x636270): D's target by the level word. Each case's FLD (0x6b88c4, 0x6b8bdc, 0x6ba198,
// 0x6ba6e0 and 0x6ba188) loads the same float as the MOV to 0x6d5ee0.
constexpr std::array<float, 5> LevelDistance{1000.0f, 1100.0f, 1200.0f, 1300.0f, 1400.0f};
constexpr float CastleDistance = 1100.0f;
constexpr float WebzenDistance = 3200.0f;
constexpr glm::vec3 LoginPosition{12778.0f, 12678.0f, 579.0f};
constexpr float LoginYaw = -36.0f;
constexpr float LoginPitch = -96.5f;
constexpr glm::vec3 SelectionPosition{13909.0f, 14482.0f, 543.0f};
constexpr float SelectionYaw = -45.0f;
constexpr float SelectionPitch = -84.5f;
constexpr float NormalPitch = -48.5f;
constexpr glm::vec3 WebzenTarget{5400.0f, 16000.0f, 0.0f};
constexpr float WebzenHeight = 1000.0f;
constexpr float WebzenYaw = -40.0f;
constexpr float WebzenPitch = -70.0f;
constexpr double RockingYAmplitude = 2.5;

using Math::F32;

glm::vec3 Offset(float distance, float yaw)
{
    return Math::OriginalVectorIRotate({0.0f, distance, 0.0f}, Math::OriginalAngleMatrix({0.0f, 0.0f, yaw}));
}

glm::vec3 Add(const glm::vec3& left, const glm::vec3& right)
{
    return {F32(static_cast<double>(left.x) + static_cast<double>(right.x)),
            F32(static_cast<double>(left.y) + static_cast<double>(right.y)),
            F32(static_cast<double>(left.z) + static_cast<double>(right.z))};
}

float FarPlaneOf(const GameCamera& state, const GameCameraInput& input)
{
    constexpr float RectangleMinX = 16100.0f, RectangleMaxX = 19000.0f;
    constexpr float RectangleMinY = 18900.0f, RectangleMaxY = 21700.0f;
    constexpr float RectangleFar = 3000.0f;
    if (input.hero.x >= RectangleMinX && input.hero.x <= RectangleMaxX && input.hero.y >= RectangleMinY &&
        input.hero.y <= RectangleMaxY)
        return RectangleFar;
    if (input.map == CastleMap && input.scene == Terrain::CullingScene::Game)
        return LevelFar[1];
    if (state.level < 0 || state.level >= static_cast<int>(LevelFar.size()))
        return state.farPlane;
    if (state.level != 0)
        return LevelFar[static_cast<std::size_t>(state.level)];
    if (input.scene == Terrain::CullingScene::Login)
        return LoginFar;
    if (input.scene == Terrain::CullingScene::CharacterSelect)
        return SelectionFar;
    return LevelFar[0];
}

void SetFixedSceneCamera(Render::Camera3D& camera, const GameCameraInput& input)
{
    float pitch = NormalPitch;
    if (input.scene == Terrain::CullingScene::Login)
    {
        camera.position = LoginPosition;
        camera.angles.z = LoginYaw;
        pitch = LoginPitch;
    }
    else if (input.scene == Terrain::CullingScene::CharacterSelect)
    {
        camera.position = SelectionPosition;
        camera.angles.z = SelectionYaw;
        pitch = SelectionPitch;
    }
    camera.angles.x = F32(static_cast<double>(input.shake) + static_cast<double>(pitch));
}

bool AtTheOriginalPace(const Kernel::StepTime& time)
{
    return time.StepsPerSecond() == Kernel::StepRate::Original;
}

const Kernel::StepTime& TimeOf(const GameCameraInput& input)
{
    return input.time != nullptr ? *input.time : Kernel::OriginalStepTime();
}

void AdvanceZoom(GameCamera& state, std::uint8_t attribute, const Kernel::StepTime& time)
{
    const bool zoomIn = (attribute & ZoomAttribute) != 0;
    if (!AtTheOriginalPace(time))
    {
        // ADR 0030: a draw's share of the frame's 10, stopping where the original's frames stop (210 and 0), which the
        // shares do not land on.
        const float step = time.FrameRate(ZoomStep); // 0x636008
        state.zoom = zoomIn ? std::min(state.zoom + step, ZoomLimit + ZoomStep) : std::max(state.zoom - step, 0.0f);
        return;
    }
    if (zoomIn)
    {
        if (state.zoom <= ZoomLimit)
            state.zoom = F32(static_cast<double>(state.zoom) + ZoomStep);
    }
    else if (state.zoom > 0.0f)
        state.zoom = F32(static_cast<double>(state.zoom) - ZoomStep);
}

// The share of the gap to the target D that a draw closes: the original frame's third, or at 60 what leaves the same
// remainder after the original frame's time.
double DistanceShare(const Kernel::StepTime& time)
{
    if (AtTheOriginalPace(time))
        return Third;
    return 1.0 - static_cast<double>(time.FrameDecay(static_cast<float>(1.0 - Third))); // 0x636241
}

bool IsOrderedNonZero(float value)
{
    // 06 § La cámara del juego: 0x44dc60 tests C3, not C2; unordered does not pick the global target.
    return value < 0.0f || value > 0.0f;
}

Render::Camera3D NormalCamera(float distance, float yaw, float farPlane, float zoom, const GameCameraInput& input)
{
    Render::Camera3D camera;
    camera.angles.z = yaw;
    camera.farPlane = farPlane;
    const glm::vec3 offset = Offset(-distance, yaw);
    camera.position = Add(offset, FollowedPointOf(input));
    // 0x635f02..0x635f11: map 30 before the hero, whom the tour left at 300 (0x635ec0).
    float baseHeight = input.map == CastleMap ? CastleHeight : input.tour ? CameraTourHeroHeight : input.hero.z;
    if ((input.cellAttribute & FixedHeightAttribute) != 0)
    {
        baseHeight = AttributeHeight;
    }
    camera.position.z = F32((static_cast<double>(distance) - HeightOffset) + static_cast<double>(baseHeight));
    SetFixedSceneCamera(camera, input);
    if (zoom != 0.0f)
        camera.position = Add(camera.position, Offset(zoom, ZoomYaw));
    return camera;
}

Render::Camera3D WebzenCamera(float distance)
{
    Render::Camera3D camera;
    const glm::vec3 offset = Offset(-distance, WebzenYaw);
    camera.position = Add(offset, WebzenTarget);
    camera.position.z = WebzenHeight;
    camera.angles = {WebzenPitch, 0.0f, WebzenYaw};
    camera.farPlane = WebzenFar;
    return camera;
}

void ApplyRocking(Render::Camera3D& camera, const GameCameraInput& input)
{
    if (input.map == RockingMap)
    {
        const double pitchWave = Math::RoundedSin(static_cast<double>(input.worldTime) * RockingPitchRate);
        camera.angles.x = F32((pitchWave + pitchWave) + static_cast<double>(camera.angles.x));
        camera.angles.y =
            F32((Math::RoundedSin(static_cast<double>(input.worldTime) * RockingYRate) * RockingYAmplitude) +
                static_cast<double>(camera.angles.y));
    }
}

void FinishFrame(GameCamera& state, const GameCameraInput& input)
{
    if (input.map == RockingMap)
        return;
    if (input.map == WebzenMap && input.webzen)
    {
        state.targetDistance = state.distance = WebzenDistance;
        return;
    }
    if (input.map == CastleMap)
    {
        state.targetDistance = state.distance = CastleDistance;
        return;
    }
    // 0x6361d0..0x63624d: the level word already rewritten (0 or the tour's +0x150); outside 0..4 (the JA of 0x6361da)
    // it leaves D and its target untouched.
    if (state.level < 0 || state.level >= static_cast<int>(LevelDistance.size()))
        return;
    state.targetDistance = LevelDistance[static_cast<std::size_t>(state.level)];
    const double share = DistanceShare(TimeOf(input));
    state.distance = F32(((static_cast<double>(state.targetDistance) - static_cast<double>(state.distance)) * share) +
                         static_cast<double>(state.distance));
}
} // namespace

glm::vec3 CameraTargetOf(const GameCameraInput& input)
{
    const bool hasEffectTarget = IsOrderedNonZero(input.effectTarget.x) || IsOrderedNonZero(input.effectTarget.y) ||
                                 IsOrderedNonZero(input.effectTarget.z);
    return hasEffectTarget ? input.effectTarget : input.hero;
}

glm::vec3 FollowedPointOf(const GameCameraInput& input)
{
    return input.tour ? input.tour->position : CameraTargetOf(input);
}

Render::Camera3D StepGameCamera(GameCamera& state, const GameCameraInput& input)
{
    state.lastFrameDistance = state.distance;
    const bool webzen = input.map == WebzenMap && input.webzen;
    if (!webzen)
    {
        state.farPlane = FarPlaneOf(state, input);
        // 0x635ead..0x635ee3: the word 0x4034b0 returns with the tour; without it, 0.
        state.level = input.tour ? static_cast<std::int16_t>(input.tour->level) : 0;
        if ((input.cellAttribute & FixedHeightAttribute) != 0)
            state.fixedHeight = AttributeHeight;
        AdvanceZoom(state, input.cellAttribute, TimeOf(input));
    }
    Render::Camera3D camera = webzen ? WebzenCamera(state.distance)
                                     : NormalCamera(state.distance, state.yaw, state.farPlane, state.zoom, input);
    ApplyRocking(camera, input);
    FinishFrame(state, input);
    state.yaw = camera.angles.z;
    state.farPlane = camera.farPlane;
    return camera;
}

Render::Camera3D GameCameraOf(const GameCamera& state, const GameCameraInput& input)
{
    const float distance = state.lastFrameDistance.value_or(state.distance);
    Render::Camera3D camera = input.map == WebzenMap && input.webzen
                                  ? WebzenCamera(distance)
                                  : NormalCamera(distance, state.yaw, state.farPlane, state.zoom, input);
    camera.farPlane = state.farPlane;
    ApplyRocking(camera, input);
    return camera;
}
} // namespace Client::Camera
