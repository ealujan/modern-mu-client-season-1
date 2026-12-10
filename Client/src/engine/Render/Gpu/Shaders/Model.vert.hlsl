// The 3D's vertex shader: ModelVertexShader of Render/Gl/Shaders.h in HLSL, with the clip position's z moved to SDL
// GPU's 0 to 1 as in Sprite.vert.hlsl.
cbuffer ModelVertexUniforms : register(b0, space1)
{
    float4x4 viewProjection;
    float3 eyeDepthAxis;
    float eyeDepthOffset;
};

struct Input
{
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(1)]] float2 uv : TEXCOORD1;
    [[vk::location(2)]] float4 color : TEXCOORD2;
};

struct Output
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    [[vk::location(2)]] float distance : TEXCOORD2;
    float4 position : SV_Position;
};

Output main(Input input)
{
    Output output;
    output.uv = input.uv;
    output.color = saturate(input.color);
    float4 clip = mul(viewProjection, float4(input.position, 1.0));
    clip.z = (clip.z + clip.w) * 0.5;
    output.position = clip;
    output.distance = abs(dot(eyeDepthAxis, input.position) + eyeDepthOffset);
    return output;
}
