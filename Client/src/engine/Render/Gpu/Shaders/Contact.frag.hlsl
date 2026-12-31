// How closed in each point is by what is near it (scalable ambient obscurance, McGuire 2012): 1 in the open. The green
// channel is the eye's distance, for ContactBlur.frag.hlsl.
#include "SceneCommon.hlsli"

[[vk::combinedImageSampler]] Texture2D<float4> depthMap : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState depthSampler : register(s0, space2);

cbuffer ContactUniforms : register(b0, space3)
{
    SceneCamera camera;
};

static const int Taps = 14;
// World units.
static const float Reach = 90.0f;
static const float Lift = 1.5f;
static const float Strength = 4.6f;
static const float Farthest = 6000.0f;

float3 PlaceAt(int2 pixel)
{
    const int2 inside = clamp(pixel, int2(camera.origin), int2(camera.origin + camera.size) - 1);
    return PlaceOf(camera, float2(inside) + 0.5f, depthMap.Load(int3(inside, 0)).r);
}

// The shorter of the two steps along an axis, so that an edge does not bend the surface.
float3 StepAlong(float3 place, int2 pixel, int2 axis)
{
    const float3 forward = PlaceAt(pixel + axis) - place;
    const float3 backward = place - PlaceAt(pixel - axis);
    return dot(forward, forward) < dot(backward, backward) ? forward : backward;
}

float4 main(float4 position : SV_Position) : SV_Target0
{
    const int2 pixel = int2(position.xy);
    const float depth = depthMap.Load(int3(pixel, 0)).r;
    const float distance = EyeDistance(camera, depth);
    if (depth >= 1.0f || distance > Farthest)
        return float4(1.0f, Farthest, 0.0f, 1.0f);
    const float3 place = PlaceOf(camera, position.xy, depth);
    float3 normal = normalize(cross(StepAlong(place, pixel, int2(0, 1)), StepAlong(place, pixel, int2(1, 0))));
    if (dot(normal, camera.eye - place) < 0.0f)
        normal = -normal;
    const float pixelsPerUnit = camera.size.x / (length(camera.right) * distance);
    const float turn = float((pixel.x % 4) * 4 + pixel.y % 4) / 16.0f;
    float closed = 0.0f;
    [unroll] for (int tap = 0; tap < Taps; ++tap)
    {
        const float2 offset = DiskPoint(tap, Taps, turn) * Reach * pixelsPerUnit;
        const float3 way = PlaceAt(pixel + int2(offset)) - place;
        const float squared = dot(way, way);
        const float fall = max(1.0f - squared / (Reach * Reach), 0.0f);
        closed += fall * max(dot(way, normal) - Lift, 0.0f) / sqrt(squared + 1.0f);
    }
    return float4(saturate(1.0f - closed * Strength / Taps), distance, 0.0f, 1.0f);
}
