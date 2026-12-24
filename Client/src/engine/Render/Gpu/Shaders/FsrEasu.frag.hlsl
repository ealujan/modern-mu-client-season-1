// FSR 1's EASU: the scene, drawn at the render scale, upscaled to the window's pixels. The scene and its linear sampler
// are one combined binding (SDL GPU's set 2, t0/s0 of space 2 in DXIL); con0 to con3 are FsrEasuCon's constants.
[[vk::combinedImageSampler]] Texture2D<float4> scene : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState sceneSampler : register(s0, space2);

cbuffer EasuUniforms : register(b0, space3)
{
    uint4 con0;
    uint4 con1;
    uint4 con2;
    uint4 con3;
};

float4 FsrEasuRF(float2 p)
{
    return scene.GatherRed(sceneSampler, p);
}

float4 FsrEasuGF(float2 p)
{
    return scene.GatherGreen(sceneSampler, p);
}

float4 FsrEasuBF(float2 p)
{
    return scene.GatherBlue(sceneSampler, p);
}

#include "FsrCommon.hlsli"

float4 main(float4 position : SV_Position) : SV_Target0
{
    float3 color;
    FsrEasuF(color, uint2(position.xy), con0, con1, con2, con3);
    return float4(color, 1.0);
}
