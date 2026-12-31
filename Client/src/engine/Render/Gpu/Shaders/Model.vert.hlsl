// The 3D's vertex shader: ModelVertexShader of Render/Gl/Shaders.h in HLSL, with the clip position's z moved to SDL
// GPU's 0 to 1 as in Sprite.vert.hlsl.
//
// The view-projection comes as glm's four columns and is multiplied as GLSL's mat4 * vec4 is: a sum of the columns
// scaled by the position. HLSL's mul() becomes four dot products, which round differently, so the clip positions, the
// depths and the pixels the triangles cover were not GL's.
cbuffer ModelVertexUniforms : register(b0, space1)
{
    float4 viewProjectionColumns[4];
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
    // SceneModel.frag.hlsl's: the place in the world, and no normal.
    [[vk::location(3)]] float3 world : TEXCOORD3;
    [[vk::location(4)]] float4 normalAndLit : TEXCOORD4;
    [[vk::location(5)]] float3 unlit : TEXCOORD5;
    float4 position : SV_Position;
};

Output main(Input input)
{
    Output output;
    output.uv = input.uv;
    output.color = saturate(input.color);
    const float3 position = input.position;
    float4 clip = viewProjectionColumns[0] * position.x + viewProjectionColumns[1] * position.y +
                  viewProjectionColumns[2] * position.z + viewProjectionColumns[3];
    clip.z = (clip.z + clip.w) * 0.5;
    output.position = clip;
    output.distance = abs(dot(eyeDepthAxis, input.position) + eyeDepthOffset);
    output.world = position;
    output.normalAndLit = 0.0;
    output.unlit = output.color.rgb;
    return output;
}
