// The drawn scene into the frame: the glow over it, highlights that roll off instead of clipping, the air between the
// eye and what is far, and the color.
#include "SceneCommon.hlsli"

[[vk::combinedImageSampler]] Texture2D<float4> scene : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState sceneSampler : register(s0, space2);
[[vk::combinedImageSampler]] Texture2D<float4> glowMap : register(t1, space2);
[[vk::combinedImageSampler]] SamplerState glowSampler : register(s1, space2);
[[vk::combinedImageSampler]] Texture2D<float4> depthMap : register(t2, space2);
[[vk::combinedImageSampler]] SamplerState depthSampler : register(s2, space2);
[[vk::combinedImageSampler]] Texture2D<float4> wideGlowMap : register(t3, space2);
[[vk::combinedImageSampler]] SamplerState wideGlowSampler : register(s3, space2);

cbuffer FinishUniforms : register(b0, space3)
{
    SceneCamera camera;
    float2 targetTexel;
    float glow;
    int grading;
    float3 air;
    float airStart;
    float airReach;
    float airMost;
    float saturation;
    float contrast;
    float3 darkTint;
    float vignette;
    float3 brightTint;
    float exposure;
};

static const float3 Luma = float3(0.299f, 0.587f, 0.114f);
static const float MostGlow = 0.34f;
static const float Spill = 3.0f;
static const float MostSpill = 1.3f;
static const float GlowKeptOut = 0.75f;
static const float Knee = 0.8f;
// How much of a light over the top keeps its hue; the rest burns to yellow and white.
static const float HueKept = 0.04f;

// Untouched up to the knee, then ever slower towards 1.
float3 Bent(float3 value)
{
    const float3 over = max(value - Knee, 0.0f);
    return min(value, Knee) + (1.0f - Knee) * (1.0f - exp(-over / (1.0f - Knee)));
}

float3 RollOff(float3 color)
{
    const float strongest = max(color.r, max(color.g, max(color.b, 0.0001f)));
    return lerp(Bent(color), color * (Bent(strongest.xxx).x / strongest), HueKept);
}

// The glow, up to MostGlow: a flame keeps its own drawing, so it takes little of it, and so does what is already bright.
float3 GlowOver(float3 color, float shines, float2 uv)
{
    const float3 light = glowMap.Sample(glowSampler, uv).rgb * glow;
    const float strongest = max(light.r, max(light.g, max(light.b, 0.0001f)));
    const float kept = MostGlow * (1.0f - exp(-strongest / MostGlow));
    return light * (kept / strongest) * (1.0f - 0.85f * saturate(color)) * (1.0f - GlowKeptOut * shines);
}

// The light a flame or a spell throws on what is around it, in that thing's own color.
float3 LitByTheGlow(float3 color, float shines, float2 uv)
{
    return color * min(wideGlowMap.Sample(wideGlowSampler, uv).rgb * glow * Spill, MostSpill) * (1.0f - saturate(shines * 3.0f));
}

// The map's own color, for its surfaces: a spell keeps the one it has.
float3 Graded(float3 color, float shines, float2 pixel)
{
    const float depth = depthMap.Load(int3(int2(pixel), 0)).r;
    if (depth < 1.0f)
    {
        const float distance = EyeDistance(camera, depth);
        color = lerp(color, air, airMost * (1.0f - exp(-max(distance - airStart, 0.0f) / airReach)));
    }
    const float luma = dot(color, Luma);
    color = lerp(luma.xxx, color, saturation);
    color = lerp(color, color * color * (3.0f - 2.0f * color), contrast);
    color *= lerp(lerp(darkTint, brightTint, smoothstep(0.1f, 0.75f, luma)), 1.0f, shines);
    const float2 fromCenter = pixel * targetTexel - 0.5f;
    return color * (1.0f - vignette * smoothstep(0.15f, 0.62f, dot(fromCenter, fromCenter) * 1.3f));
}

float4 main(float4 position : SV_Position) : SV_Target0
{
    const float4 drawn = max(scene.Load(int3(int2(position.xy), 0)), 0.0f);
    const float2 uv = position.xy * targetTexel;
    // How much of the pixel is a flame, a spell or a shine itself.
    const float shines = saturate(drawn.a);
    float3 color = drawn.rgb * lerp(exposure, 1.0f, shines);
    if (glow > 0.0f)
    {
        color += LitByTheGlow(color, shines, uv);
        color += GlowOver(color, shines, uv);
    }
    if (glow > 0.0f || grading != 0)
        color = RollOff(color);
    color = saturate(color);
    if (grading != 0)
        color = saturate(Graded(color, shines, position.xy));
    return float4(color, 1.0f);
}
