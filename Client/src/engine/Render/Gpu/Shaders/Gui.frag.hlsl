// The GUI's fragment shader: GuiFragmentShader of Render/Gl/Shaders.h in HLSL. The premultiplied vertex color times the
// texel, or alone without a texture. The texture and its sampler are one combined binding in SPIR-V (SDL GPU's set 2)
// and t0/s0 of space 2 in DXIL.
[[vk::combinedImageSampler]] Texture2D<float4> image : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState imageSampler : register(s0, space2);

cbuffer GuiFragmentUniforms : register(b0, space3)
{
    int textured;
    int unused0;
    int unused1;
    int unused2;
};

struct Input
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
};

float4 main(Input input) : SV_Target0
{
    return textured != 0 ? image.Sample(imageSampler, input.uv) * input.color : input.color;
}
