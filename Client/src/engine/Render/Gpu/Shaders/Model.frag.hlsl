// The 3D's fragment shader: ModelFragmentShader of Render/Gl/Shaders.h in HLSL (the texture as in Sprite.frag.hlsl).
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
    // SceneModel.frag.hlsl's. Single values, not a vector of three: Vulkan 1.0's uniform layout puts one on 16 bytes,
    // past the 48 the C++ side sends.
    int surface;
    float unused1;
    float unused2;
};

struct Input
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    [[vk::location(2)]] float distance : TEXCOORD2;
};

static const float AlphaReference = 0.25;

float4 main(Input input) : SV_Target0
{
    float4 color = input.color;
    if (textured != 0)
    {
        float4 texel = image.Sample(imageSampler, input.uv);
        color = textureAdd != 0 ? float4(min(texel.rgb + input.color.rgb, 1.0), texel.a * input.color.a)
                                : texel * input.color;
    }
    if (alphaTest != 0 && color.a <= AlphaReference)
    {
        discard;
    }
    if (fog != 0)
    {
        float factor = saturate((fogEnd - input.distance) / (fogEnd - fogStart));
        color.rgb = lerp(fogColor, color.rgb, factor);
    }
    return color;
}
