// FSR 1's RCAS: sharpens the upscaled scene at the window's pixels. The image and its point sampler are one combined
// binding (SDL GPU's set 2, t0/s0 of space 2 in DXIL); con is FsrRcasCon's constant, the sharpness in con.x.
[[vk::combinedImageSampler]] Texture2D<float4> image : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState imageSampler : register(s0, space2);

cbuffer RcasUniforms : register(b0, space3)
{
    uint4 con;
};

// A neighbor past the image's edge reads the edge's texel.
float4 FsrRcasLoadF(int2 p)
{
    uint width;
    uint height;
    image.GetDimensions(width, height);
    return image.Load(int3(clamp(p, int2(0, 0), int2(width, height) - 1), 0));
}

#define FSR_RCAS_ONLY
#include "FsrCommon.hlsli"

float4 main(float4 position : SV_Position) : SV_Target0
{
    float3 color;
    FsrRcasF(color.r, color.g, color.b, uint2(position.xy), con);
    return float4(color, 1.0);
}
