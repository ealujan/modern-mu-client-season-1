// The 2D's vertex shader: SpriteVertexShader of Render/Gl/Shaders.h in HLSL. SDL GPU's depth goes from 0 to 1, not from
// GL's -1 to 1, so the clip position's z moves there; the projection stays glm's, column-major as GL reads it.
cbuffer SpriteVertexUniforms : register(b0, space1)
{
    float4x4 projection;
};

struct Input
{
    [[vk::location(0)]] float2 position : TEXCOORD0;
    [[vk::location(1)]] float2 uv : TEXCOORD1;
    [[vk::location(2)]] float4 color : TEXCOORD2;
};

struct Output
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    float4 position : SV_Position;
};

Output main(Input input)
{
    Output output;
    output.uv = input.uv;
    output.color = input.color;
    float4 clip = mul(projection, float4(input.position, 0.0, 1.0));
    clip.z = (clip.z + clip.w) * 0.5;
    output.position = clip;
    return output;
}
