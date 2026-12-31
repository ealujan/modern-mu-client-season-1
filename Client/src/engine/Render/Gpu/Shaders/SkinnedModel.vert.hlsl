// The skinned 3D's vertex shader: a mesh's rest corner (Render::SkinnedCorner) moved by its bones from the frame's
// palette as Render/Skin/SkinMath.cpp moves it, then handed to Model.frag.hlsl as Model.vert.hlsl hands a vertex.
//
// The skinning is written as the CPU computes it, each sum from left to right as glm adds, and it is precise: DXC marks
// it NoContraction, so no driver fuses a multiply into an add. OpenGL's skinned shader repeats these operations in this
// order, and both backends must draw the same pixels.
cbuffer ModelVertexUniforms : register(b0, space1)
{
    float4 viewProjectionColumns[4];
    float3 eyeDepthAxis;
    float eyeDepthOffset;
};

// The draw's Render::SkinRecipe and Render::SkinnedLook, and the row where its palette starts.
cbuffer SkinnedDrawUniforms : register(b1, space1)
{
    float3 position;
    float scale;
    int formula;
    float boneScale;
    uint firstPaletteRow;
    int lit;
    float4 color;
    float2 uvShift;
    int flattened;
    float groundSpread;
    float3 groundOrigin;
    float unused;
};

// The frame's bones, three rows each: row r of a bone is (m[0][r], m[1][r], m[2][r], m[3][r]) of its
// Math::BoneTransform, a row of the rotation and then the translation's r. Read as bytes: SDL's Direct3D 12 backend
// views a storage buffer as raw bytes (SDL_CreateGPUShader's ByteAddressBuffer), and Vulkan reads the same bits.
ByteAddressBuffer paletteRows : register(t0, space0);

struct Input
{
    [[vk::location(0)]] float4 positionAndBone : TEXCOORD0;
    [[vk::location(1)]] float4 normalAndBone : TEXCOORD1;
    [[vk::location(2)]] float2 uv : TEXCOORD2;
};

struct Output
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    [[vk::location(2)]] float distance : TEXCOORD2;
    // SceneModel.frag.hlsl's: the place in the world, the normal and whether the light of the normal applies, and the
    // color before that light.
    [[vk::location(3)]] float3 world : TEXCOORD3;
    [[vk::location(4)]] float4 normalAndLit : TEXCOORD4;
    [[vk::location(5)]] float3 unlit : TEXCOORD5;
    float4 position : SV_Position;
};

// Render::SkinFormula's values.
static const int FormulaWorld = 1;
static const int FormulaAroundBones = 2;
static const uint RowsPerBone = 3;
// A row's four floats.
static const uint RowBytes = 16;
// Render::NormalLight's light, gain, ambient and darkest.
static const float3 Light = float3(1.3f, 0.0f, 2.0f);
static const float Gain = 0.8f;
static const float Ambient = 0.4f;
static const float Darkest = 0.2f;
// Render::FlattenOnTheGround's horizon and lift.
static const float Horizon = 4000.0f;
static const float Lift = 5.0f;

struct SkinnedDraw
{
    float3 position;
    float scale;
    int formula;
    float boneScale;
    uint firstPaletteRow;
    bool lit;
    float4 color;
    float2 uvShift;
    bool flattened;
    float groundSpread;
    float3 groundOrigin;
};

struct Bone
{
    float4 x;
    float4 y;
    float4 z;
};

SkinnedDraw ReadDraw()
{
    SkinnedDraw draw;
    draw.position = position;
    draw.scale = scale;
    draw.formula = formula;
    draw.boneScale = boneScale;
    draw.firstPaletteRow = firstPaletteRow;
    draw.lit = lit != 0;
    draw.color = color;
    draw.uvShift = uvShift;
    draw.flattened = flattened != 0;
    draw.groundSpread = groundSpread;
    draw.groundOrigin = groundOrigin;
    return draw;
}

float4 PaletteRow(uint row)
{
    return asfloat(paletteRows.Load4(row * RowBytes));
}

Bone BoneAt(uint firstRow, float index)
{
    const uint row = firstRow + uint(index) * RowsPerBone;
    Bone bone;
    bone.x = PaletteRow(row);
    bone.y = PaletteRow(row + 1);
    bone.z = PaletteRow(row + 2);
    return bone;
}

// Math::VectorRotate: glm's mat3 * vec3.
float3 Rotate(Bone bone, float3 v)
{
    precise float3 rotated;
    rotated.x = bone.x.x * v.x + bone.x.y * v.y + bone.x.z * v.z;
    rotated.y = bone.y.x * v.x + bone.y.y * v.y + bone.y.z * v.z;
    rotated.z = bone.z.x * v.x + bone.z.y * v.y + bone.z.z * v.z;
    return rotated;
}

// Render::SkinPosition as (R·p·k + t)·s + P: Object is k = 1, and World is k = 1 without s and P, which its bones
// already carry. AroundBones at k = 1 is Object, as the original's.
float3 SkinPosition(SkinnedDraw draw, Bone bone, float3 rest)
{
    const float k = draw.formula == FormulaAroundBones ? draw.boneScale : 1.0f;
    const float3 translation = float3(bone.x.w, bone.y.w, bone.z.w);
    precise float3 around = Rotate(bone, rest) * k + translation;
    if (draw.formula == FormulaWorld)
    {
        return around;
    }
    precise float3 world = around * draw.scale + draw.position;
    return world;
}

// Render::FlattenOnTheGround, which works in double on the CPU.
float3 OnTheGround(SkinnedDraw draw, float3 world)
{
    const float3 origin = draw.groundOrigin;
    const float x = world.x - origin.x;
    const float z = world.z - origin.z;
    precise float3 flat;
    flat.x = (x + draw.groundSpread) * z / (z - Horizon) + x + origin.x;
    flat.y = (world.y - origin.y) + origin.y;
    flat.z = origin.z + Lift;
    return flat;
}

// Render::NormalLight, in its order: y, x and z.
float NormalLight(float3 normal)
{
    precise float light = (Light.y * normal.y + Light.x * normal.x + Light.z * normal.z) * Gain + Ambient;
    return light < Darkest ? Darkest : light;
}

Output main(Input input)
{
    // The uniforms before the palette (MuMain's trap: SPIRV-Cross numbers Metal's buffers in the order they are read).
    const SkinnedDraw draw = ReadDraw();
    const float4 columns[4] = viewProjectionColumns;
    const float3 depthAxis = eyeDepthAxis;
    const float depthOffset = eyeDepthOffset;
    const Bone positionBone = BoneAt(draw.firstPaletteRow, input.positionAndBone.w);
    float3 world = SkinPosition(draw, positionBone, input.positionAndBone.xyz);
    if (draw.flattened)
    {
        world = OnTheGround(draw, world);
    }
    float4 shaded = draw.color;
    const float3 normal = Rotate(BoneAt(draw.firstPaletteRow, input.normalAndBone.w), input.normalAndBone.xyz);
    if (draw.lit)
    {
        precise float3 rgb = draw.color.rgb * NormalLight(normal);
        shaded = float4(rgb, draw.color.a);
    }
    precise float2 uv = input.uv + draw.uvShift;

    Output output;
    output.uv = uv;
    output.color = saturate(shaded);
    float4 clip = columns[0] * world.x + columns[1] * world.y + columns[2] * world.z + columns[3];
    clip.z = (clip.z + clip.w) * 0.5;
    output.position = clip;
    output.distance = abs(dot(depthAxis, world) + depthOffset);
    output.world = world;
    output.normalAndLit = float4(normal, draw.lit ? 1.0f : 0.0f);
    output.unlit = draw.color.rgb;
    return output;
}
