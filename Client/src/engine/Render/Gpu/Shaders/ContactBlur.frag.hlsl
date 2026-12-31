// Averages Contact.frag.hlsl's 4 x 4 pattern of turns, without crossing from one surface to another.
[[vk::combinedImageSampler]] Texture2D<float4> contactMap : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState contactSampler : register(s0, space2);

static const float SameSurface = 25.0f;

float4 main(float4 position : SV_Position) : SV_Target0
{
    uint width;
    uint height;
    contactMap.GetDimensions(width, height);
    const int2 pixel = int2(position.xy);
    const float2 center = contactMap.Load(int3(pixel, 0)).rg;
    float sum = 0.0f;
    float weights = 0.0f;
    [unroll] for (int y = -2; y < 2; ++y)
        [unroll] for (int x = -2; x < 2; ++x)
        {
            const float2 near = contactMap.Load(int3(clamp(pixel + int2(x, y), 0, int2(width, height) - 1), 0)).rg;
            const float weight = saturate(1.0f - abs(near.y - center.y) / SameSurface) + 0.001f;
            sum += near.x * weight;
            weights += weight;
        }
    return float4(sum / weights, center.y, 0.0f, 1.0f);
}
