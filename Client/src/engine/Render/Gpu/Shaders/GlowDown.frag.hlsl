// A step down of the glow: 13 taps (Jimenez, 2014) into a target of half the size. The first step keeps only what
// glows, which is what the scene's alpha counts.
[[vk::combinedImageSampler]] Texture2D<float4> source : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState sourceSampler : register(s0, space2);

cbuffer GlowUniforms : register(b0, space3)
{
    float2 texel;
    int first;
    float unused;
};

float3 At(float2 uv, float x, float y)
{
    const float4 color = source.Sample(sourceSampler, uv + float2(x, y) * texel);
    if (first == 0)
        return color.rgb;
    const float brightest = max(color.r, max(color.g, max(color.b, 0.001f)));
    const float glows = saturate((min(color.a, brightest) - 0.12f) / 0.88f);
    float3 kept = color.rgb / brightest * min(glows * brightest, 1.1f);
    // Flames add up to yellow and white; their light keeps more of the color.
    kept = max(lerp(dot(kept, 1.0f / 3.0f).xxx, kept, 1.35f), 0.0f);
    // Karis's weight, so that a lone bright pixel does not flicker.
    return kept / (1.0f + max(kept.r, max(kept.g, kept.b)) * 0.25f);
}

float4 main(float4 position : SV_Position) : SV_Target0
{
    const float2 uv = position.xy * 2.0f * texel;
    float3 sum = At(uv, 0, 0) * 0.125f;
    sum += (At(uv, -1, -1) + At(uv, 1, -1) + At(uv, -1, 1) + At(uv, 1, 1)) * 0.125f;
    sum += (At(uv, -2, 0) + At(uv, 2, 0) + At(uv, 0, -2) + At(uv, 0, 2)) * 0.0625f;
    sum += (At(uv, -2, -2) + At(uv, 2, -2) + At(uv, -2, 2) + At(uv, 2, 2)) * 0.03125f;
    return float4(sum, 1.0f);
}
