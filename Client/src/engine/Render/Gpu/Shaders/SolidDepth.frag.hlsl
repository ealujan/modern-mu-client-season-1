// The depth alone of what writes it: the sun's shadow map, and the depth the scene's effects read.
[[vk::combinedImageSampler]] Texture2D<float4> image : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState imageSampler : register(s0, space2);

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

struct Input
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
};

static const float AlphaReference = 0.25;

void main(Input input)
{
    if (alphaTest == 0)
        return;
    const float alpha = textured != 0 ? image.Sample(imageSampler, input.uv).a * input.color.a : input.color.a;
    if (alpha <= AlphaReference)
        discard;
}
