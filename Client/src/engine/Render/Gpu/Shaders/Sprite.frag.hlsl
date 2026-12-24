// The 2D's fragment shader: SpriteFragmentShader of Render/Gl/Shaders.h in HLSL. The texture and its sampler are one
// combined binding in SPIR-V (SDL GPU's set 2) and t0/s0 of space 2 in DXIL.
[[vk::combinedImageSampler]] Texture2D<float4> image : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState imageSampler : register(s0, space2);

cbuffer SpriteFragmentUniforms : register(b0, space3)
{
    int textured;
    int alphaTest;
    int2 unused;
};

struct Input
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
};

static const float AlphaReference = 0.25;

float4 main(Input input) : SV_Target0
{
    float4 color = textured != 0 ? image.Sample(imageSampler, input.uv) * input.color : input.color;
    if (alphaTest != 0 && color.a <= AlphaReference)
    {
        discard;
    }
    return color;
}
