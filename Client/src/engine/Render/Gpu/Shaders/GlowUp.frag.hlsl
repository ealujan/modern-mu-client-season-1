// A step up of the glow: a 3 x 3 tent of the smaller target, added over the bigger one.
[[vk::combinedImageSampler]] Texture2D<float4> source : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState sourceSampler : register(s0, space2);

cbuffer GlowUniforms : register(b0, space3)
{
    float2 texel;
    float2 targetTexel;
    float weight;
    float unused0;
    float unused1;
    float unused2;
};

float4 main(float4 position : SV_Position) : SV_Target0
{
    const float2 uv = position.xy * targetTexel;
    float3 sum = 0.0f;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            sum += source.Sample(sourceSampler, uv + float2(x, y) * texel).rgb * ((2 - abs(x)) * (2 - abs(y)) / 16.0f);
    return float4(sum * weight, 1.0f);
}
