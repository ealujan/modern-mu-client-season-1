// Model.frag.hlsl with the scene's effects: the sun's shadow, the light of each pixel's normal, the lamps and spells
// near it, the contact between things, and effects that fade where they meet a surface. The alpha it writes for an
// additive draw is how much of it glows (GpuPipelines adds it up in the target's alpha).
#include "SceneCommon.hlsli"

[[vk::combinedImageSampler]] Texture2D<float4> image : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState imageSampler : register(s0, space2);
[[vk::combinedImageSampler]] Texture2D<float> shadowMap : register(t1, space2);
[[vk::combinedImageSampler]] SamplerComparisonState shadowSampler : register(s1, space2);
[[vk::combinedImageSampler]] Texture2D<float4> contactMap : register(t2, space2);
[[vk::combinedImageSampler]] SamplerState contactSampler : register(s2, space2);
[[vk::combinedImageSampler]] Texture2D<float4> depthMap : register(t3, space2);
[[vk::combinedImageSampler]] SamplerState depthSampler : register(s3, space2);

cbuffer ModelFragmentUniforms : register(b0, space3)
{
    int textured;
    int alphaTest;
    int textureAdd;
    int fog;
    float3 fogColor;
    float fogStart;
    float fogEnd;
    int surface;
    float unused1;
    float unused2;
};

static const int MostLamps = 24;

cbuffer SceneUniforms : register(b1, space3)
{
    SceneCamera camera;
    float4 shadowRight;
    float4 shadowDown;
    float4 shadowDepth;
    // The way to the sun, and the shadow map's texel.
    float3 sun;
    float shadowTexel;
    int shadows;
    int pixelLight;
    int contact;
    int softness;
    int glow;
    int lampCount;
    int edges;
    int unusedScene;
    float4 shadowTint;
    float4 lampPlaceAndReach[MostLamps];
    float4 lampColor[MostLamps];
};

struct Input
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    [[vk::location(2)]] float distance : TEXCOORD2;
    [[vk::location(3)]] float3 world : TEXCOORD3;
    [[vk::location(4)]] float4 normalAndLit : TEXCOORD4;
    [[vk::location(5)]] float3 unlit : TEXCOORD5;
    float4 position : SV_Position;
};

static const float AlphaReference = 0.25f;
static const float SampleCount = 4.0f;
static const uint AllSamples = 0xffffffffu;
// GpuPassRecorder's Surface.
static const int Solid = 1;
static const int Shine = 2;
static const int Veil = 3;
// Render::NormalLight's, as in SkinnedModel.vert.hlsl.
static const float3 Light = float3(1.3f, 0.0f, 2.0f);
static const float Gain = 0.8f;
static const float Ambient = 0.4f;
static const float Darkest = 0.2f;

static const int ShadowTaps = 12;
static const float ShadowBlurTexels = 3.2f;
// World units: how far off its surface a point is looked up.
static const float ShadowLift = 5.0f;
static const float ContactTint = 0.85f;
// How much the shine of a mesh glows, next to a flame or a spell.
static const float WornGlow = 0.22f;
// World units over which an effect fades into the surface behind it.
static const float SoftReach = 45.0f;

// The triangle's own, for a mesh that brings none.
float3 FaceNormal(float3 world)
{
    const float3 normal = normalize(cross(ddx(world), ddy(world)));
    return dot(normal, camera.eye - world) < 0.0f ? -normal : normal;
}

// 1 in the sun, 0 in shadow.
float SunOn(float3 world, float3 normal, float2 pixel)
{
    const float4 at = float4(world + normal * ShadowLift, 1.0f);
    const float3 place = float3(dot(at, shadowRight), dot(at, shadowDown), dot(at, shadowDepth));
    const float2 fromEdge = min(place.xy, 1.0f - place.xy);
    const float inside = saturate(min(fromEdge.x, fromEdge.y) * 12.0f);
    if (inside <= 0.0f)
        return 1.0f;
    const float turn = GradientNoise(pixel);
    float sunny = 0.0f;
    [unroll] for (int tap = 0; tap < ShadowTaps; ++tap)
        sunny += shadowMap.SampleCmpLevelZero(
            shadowSampler, place.xy + DiskPoint(tap, ShadowTaps, turn) * shadowTexel * ShadowBlurTexels, place.z);
    return lerp(1.0f, sunny / ShadowTaps, inside);
}

// The lamps, fires and spells of the ground's light, on this pixel.
float3 LampsOn(float3 world, float3 normal, bool shaped)
{
    float3 sum = 0.0f;
    for (int lamp = 0; lamp < lampCount; ++lamp)
    {
        const float3 way = lampPlaceAndReach[lamp].xyz - world;
        const float away = length(way);
        const float near = saturate(1.0f - away / lampPlaceAndReach[lamp].w);
        if (near <= 0.0f)
            continue;
        const float facing = shaped ? saturate(dot(normal, way / max(away, 1.0f)) * 0.75f + 0.25f) : 1.0f;
        sum += lampColor[lamp].rgb * near * near * facing;
    }
    return sum;
}

float3 ShadeOf(Input input, float3 normal, float sunny)
{
    const bool lit = input.normalAndLit.w > 0.5f;
    if (!lit || pixelLight == 0)
        return input.color.rgb * lerp(shadowTint.rgb, 1.0f, sunny);
    const float light = max(dot(Light, normal) * Gain + Ambient, Darkest);
    const float shaded = min(light, 0.62f);
    const float3 view = normalize(camera.eye - input.world);
    const float rim = pow(1.0f - saturate(dot(normal, view)), 3.0f) * saturate(normal.z * 0.5f + 0.6f);
    const float gloss = pow(saturate(dot(normal, normalize(view + sun))), 22.0f) * sunny;
    return saturate(input.unlit * lerp(shaded, light, sunny)) + input.unlit * (rim * 0.30f + gloss * 0.22f);
}

// An effect that faces the eye fades where it cuts a surface; one that lies on the ground stays whole.
float SoftEdge(float2 pixel, float depth)
{
    const float distance = EyeDistance(camera, depth);
    const float slope = fwidth(distance);
    const float behind = EyeDistance(camera, depthMap.Load(int3(int2(pixel), 0)).r);
    const float facing = saturate(1.0f - slope * 1.6f);
    return lerp(1.0f, saturate((behind - distance) / SoftReach), facing);
}

// The samples a cut-out texel covers: its border runs across one pixel instead of stepping.
uint CoverageOf(float alpha)
{
    const float covered = saturate((alpha - AlphaReference) / max(fwidth(alpha), 0.0001f) + 0.5f);
    return (1u << uint(round(covered * SampleCount))) - 1u;
}

struct Output
{
    float4 color : SV_Target0;
    uint coverage : SV_Coverage;
};

Output main(Input input)
{
    Output output;
    output.coverage = AllSamples;
    const float slopeGuard = input.position.z;
    float4 texel = float4(1.0f, 1.0f, 1.0f, 1.0f);
    if (textured != 0)
        texel = image.Sample(imageSampler, input.uv);
    const float soft = softness != 0 && (surface == Shine || surface == Veil)
                           ? SoftEdge(input.position.xy, slopeGuard)
                           : 1.0f;
    const float alpha = texel.a * input.color.a;
    if (alphaTest != 0 && edges != 0)
        output.coverage = CoverageOf(alpha);
    if (alphaTest != 0 && (edges != 0 ? output.coverage == 0u : alpha <= AlphaReference))
        discard;
    float3 shade = input.color.rgb;
    if (surface == Solid)
    {
        const bool shaped = dot(input.normalAndLit.xyz, input.normalAndLit.xyz) > 0.01f;
        const float3 normal = shaped ? normalize(input.normalAndLit.xyz) : float3(0.0f, 0.0f, 1.0f);
        const float sunny =
            shadows != 0 ? SunOn(input.world, shaped ? normal : FaceNormal(input.world), input.position.xy) : 1.0f;
        shade = ShadeOf(input, normal, sunny);
        if (pixelLight != 0)
            shade += LampsOn(input.world, normal, shaped) * (1.0f - 0.6f * saturate(shade));
        if (contact != 0)
            shade *= lerp(1.0f, contactMap.Load(int3(int2(input.position.xy), 0)).r, ContactTint);
    }
    float3 color = textureAdd != 0 ? min(texel.rgb + shade, 1.0f) : texel.rgb * shade;
    if (fog != 0)
    {
        const float factor = saturate((fogEnd - input.distance) / (fogEnd - fogStart));
        color = lerp(fogColor, color, factor);
    }
    if (surface == Shine)
    {
        color *= soft;
        const bool worn = dot(input.normalAndLit.xyz, input.normalAndLit.xyz) > 0.01f;
        const float strength = max(color.r, max(color.g, color.b)) * (worn ? WornGlow : 1.0f);
        output.color = float4(color, strength);
        return output;
    }
    output.color = float4(color, surface == Veil ? alpha * soft : alpha);
    return output;
}
