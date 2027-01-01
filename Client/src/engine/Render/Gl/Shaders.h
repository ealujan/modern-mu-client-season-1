#pragma once

#include <string_view>

// The 2D GLSL 330 core (D-C3), replacing the original's fixed function and matrix stack (06 § Primitivas 2D): the
// gluOrtho2D matrix, texture × vertex color as glTexEnv's GL_MODULATE, and an alpha test that discards alpha ≤ 0.25
// like glAlphaFunc(GL_GREATER, 0.25) (06 § Cámara). Blending is glBlendFunc's, in GlSpriteRenderer.
namespace Client::Render::Gl
{
// Vulkan's clip space, which both vertex shaders write when compiled with this define: where the context
// UsesVulkanConventions (GlConventions.h), which inserts it after the #version line. y is negated, which
// glClipControl's GL_UPPER_LEFT turns back to the same pixels, and the depth moves from GL's -w..w to 0..w, as SDL
// GPU's shaders move it (Render/Gpu/Shaders), so that both round it the same.
inline constexpr std::string_view VulkanClipSpaceDefine = "MU_VULKAN_CLIP_SPACE";

// SpriteVertex's attribute locations in GlRenderer's VAO.
inline constexpr unsigned SpritePositionLocation = 0;
inline constexpr unsigned SpriteUvLocation = 1;
inline constexpr unsigned SpriteColorLocation = 2;

// Column-major, as glm::value_ptr gives it.
inline constexpr const char* SpriteProjectionUniform = "projection";
// Fragment shader flags, which GL stores as int (glUniform1i, 0 or 1).
inline constexpr const char* SpriteTexturedUniform = "textured";
inline constexpr const char* SpriteAlphaTestUniform = "alphaTest";

inline constexpr std::string_view SpriteVertexShader = R"(#version 330 core
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
uniform mat4 projection;
out vec2 fragmentUv;
out vec4 fragmentColor;
void main()
{
    fragmentUv = uv;
    fragmentColor = color;
    gl_Position = projection * vec4(position, 0.0, 1.0);
#ifdef MU_VULKAN_CLIP_SPACE
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
}
)";

inline constexpr std::string_view SpriteFragmentShader = R"(#version 330 core
in vec2 fragmentUv;
in vec4 fragmentColor;
uniform sampler2D image;
uniform bool textured;
uniform bool alphaTest;
out vec4 outputColor;
// glAlphaFunc(GL_GREATER, 0.25): what is above it passes. Render::AlphaTestReference (a test compares).
const float alphaReference = 0.25;
void main()
{
    vec4 color = textured ? texture(image, fragmentUv) * fragmentColor : fragmentColor;
    if (alphaTest && color.a <= alphaReference)
    {
        discard;
    }
    outputColor = color;
}
)";

// The GUI's program (GlGuiRenderer): a GuiVertex's pixel position from the top left plus the command's translation,
// mapped to clip space with the screen size; vertex color (floats) times the texel, or alone without a texture,
// discarded at or below the command's alpha reference (Render::AlphaReferenceOf), as the sprite program's alpha test.
// A ported 2D blend's command (Render::UsesSpriteSpace) has the SpriteBatch's vertex with y negated, and goes to clip
// space as the sprite program's does: the same matrix times the same vector, so that a texel's edge falls on the same
// side. The same arithmetic as the SDL GPU's GUI shader, so that both draw the same pixels.
inline constexpr unsigned GuiPositionLocation = 0;
inline constexpr unsigned GuiColorLocation = 1;
inline constexpr unsigned GuiUvLocation = 2;

inline constexpr const char* GuiScreenUniform = "screen";
inline constexpr const char* GuiTranslationUniform = "translation";
inline constexpr const char* GuiTexturedUniform = "textured";
inline constexpr const char* GuiAlphaReferenceUniform = "alphaReference";
inline constexpr const char* GuiProjectionUniform = "projection";
inline constexpr const char* GuiSpriteSpaceUniform = "spriteSpace";

inline constexpr std::string_view GuiVertexShader = R"(#version 330 core
layout(location = 0) in vec2 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
uniform vec2 screen;
uniform vec2 translation;
uniform mat4 projection;
uniform bool spriteSpace;
out vec2 fragmentUv;
out vec4 fragmentColor;
void main()
{
    vec2 pixel = position + translation;
    fragmentUv = uv;
    fragmentColor = color;
    if (spriteSpace)
    {
        gl_Position = projection * vec4(pixel.x, -pixel.y, 0.0, 1.0);
    }
    else
    {
        gl_Position = vec4(pixel.x / screen.x * 2.0 - 1.0, 1.0 - pixel.y / screen.y * 2.0, 0.0, 1.0);
    }
#ifdef MU_VULKAN_CLIP_SPACE
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
}
)";

inline constexpr std::string_view GuiFragmentShader = R"(#version 330 core
in vec2 fragmentUv;
in vec4 fragmentColor;
uniform sampler2D image;
uniform bool textured;
uniform float alphaReference;
out vec4 outputColor;
void main()
{
    vec4 color = textured ? texture(image, fragmentUv) * fragmentColor : fragmentColor;
    if (color.a <= alphaReference)
    {
        discard;
    }
    outputColor = color;
}
)";

// The 3D counterpart for a ModelVertex. The color is clamped to [0, 1] before the texture, as the fixed function clamps
// the vertex glColor (the original's light exceeds 1: 1.34 in the selection, up to 3.45 with per-vertex light). With
// `textureAdd`, GL_ADD (6ac/2, 0x5489eb): texel + color clamped to [0, 1], alpha texel · color. Then GL_LINEAR fog
// (Render/ModelFog.h, 0x42b0a0) on eye |z|; the alpha test does not depend on fog, which leaves alpha alone.
inline constexpr unsigned ModelPositionLocation = 0;
inline constexpr unsigned ModelUvLocation = 1;
inline constexpr unsigned ModelColorLocation = 2;

inline constexpr const char* ModelViewProjectionUniform = "viewProjection";
inline constexpr const char* ModelEyeDepthAxisUniform = "eyeDepthAxis";
inline constexpr const char* ModelEyeDepthOffsetUniform = "eyeDepthOffset";
inline constexpr const char* ModelTexturedUniform = "textured";
inline constexpr const char* ModelAlphaTestUniform = "alphaTest";
// Texture env and fog: the GL_ADD and GL_FOG flags as int (glUniform1i, 0 or 1), the color (glUniform3f), and start
// and end (glUniform1f).
inline constexpr const char* ModelTextureAddUniform = "textureAdd";
inline constexpr const char* ModelFogUniform = "fog";
inline constexpr const char* ModelFogColorUniform = "fogColor";
inline constexpr const char* ModelFogStartUniform = "fogStart";
inline constexpr const char* ModelFogEndUniform = "fogEnd";

inline constexpr std::string_view ModelVertexShader = R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
uniform mat4 viewProjection;
uniform vec3 eyeDepthAxis;
uniform float eyeDepthOffset;
out vec2 fragmentUv;
out vec4 fragmentColor;
out float fragmentDistance;
void main()
{
    fragmentUv = uv;
    fragmentColor = clamp(color, 0.0, 1.0);
    gl_Position = viewProjection * vec4(position, 1.0);
#ifdef MU_VULKAN_CLIP_SPACE
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
    fragmentDistance = abs(dot(eyeDepthAxis, position) + eyeDepthOffset);
}
)";

inline constexpr std::string_view ModelFragmentShader = R"(#version 330 core
in vec2 fragmentUv;
in vec4 fragmentColor;
in float fragmentDistance;
uniform sampler2D image;
uniform bool textured;
uniform bool alphaTest;
uniform bool textureAdd;
uniform bool fog;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;
out vec4 outputColor;
// glAlphaFunc(GL_GREATER, 0.25): what is above it passes. Render::AlphaTestReference (a test compares).
const float alphaReference = 0.25;
void main()
{
    vec4 color = fragmentColor;
    if (textured)
    {
        vec4 texel = texture(image, fragmentUv);
        color = textureAdd ? vec4(min(texel.rgb + fragmentColor.rgb, 1.0), texel.a * fragmentColor.a)
                           : texel * fragmentColor;
    }
    if (alphaTest && color.a <= alphaReference)
    {
        discard;
    }
    if (fog)
    {
        float factor = clamp((fogEnd - fragmentDistance) / (fogEnd - fogStart), 0.0, 1.0);
        color.rgb = mix(fogColor, color.rgb, factor);
    }
    outputColor = color;
}
)";

// The skinned 3D's vertex shader: SkinnedModel.vert.hlsl (Render/Gpu/Shaders) in GLSL, with the same operations in the
// same order, so that both backends draw the same pixels. It reads a mesh's rest corner (Render::SkinnedCorner) from
// the mesh's VAO (GlSkinnedMeshes), its bones' rows (Render/Skin/PaletteRows.h) from the palettes' buffer texture
// (GlBonePalettes) and the draw's SkinRecipe and SkinnedLook from uniforms named as the HLSL's SkinnedDrawUniforms;
// from the skinned position on it does what ModelVertexShader does with a vertex, and its program shares
// ModelFragmentShader. GLSL 3.30 has no `precise`: where the context has GL_ARB_gpu_shader5 the shader enables it and
// marks precise what the HLSL marks precise, so that no driver fuses a multiply into an add there.
inline constexpr unsigned SkinnedPositionLocation = 0;
inline constexpr unsigned SkinnedNormalLocation = 1;
inline constexpr unsigned SkinnedUvLocation = 2;

inline constexpr const char* SkinnedPositionUniform = "position";
inline constexpr const char* SkinnedScaleUniform = "scale";
// Render::SkinFormula's value, as int (glUniform1i).
inline constexpr const char* SkinnedFormulaUniform = "formula";
inline constexpr const char* SkinnedBoneScaleUniform = "boneScale";
// A uint (glUniform1ui): the row of the palettes' texture where the draw's palette starts.
inline constexpr const char* SkinnedFirstPaletteRowUniform = "firstPaletteRow";
// 0 or 1, as int (glUniform1i).
inline constexpr const char* SkinnedLitUniform = "lit";
inline constexpr const char* SkinnedColorUniform = "color";
inline constexpr const char* SkinnedUvShiftUniform = "uvShift";
// 0 or 1, as int (glUniform1i): whether the recipe has a ground, whose spread and origin follow.
inline constexpr const char* SkinnedFlattenedUniform = "flattened";
inline constexpr const char* SkinnedGroundSpreadUniform = "groundSpread";
inline constexpr const char* SkinnedGroundOriginUniform = "groundOrigin";
// The palettes' buffer texture: a samplerBuffer, given its texture unit (glUniform1i).
inline constexpr const char* SkinnedPaletteRowsUniform = "paletteRows";
// That unit; the fragment shader's image stays on unit 0, where everything else binds its textures.
inline constexpr unsigned SkinnedPaletteTextureUnit = 1;

inline constexpr std::string_view SkinnedModelVertexShader = R"(#version 330 core
#ifdef GL_ARB_gpu_shader5
#extension GL_ARB_gpu_shader5 : enable
#define MU_PRECISE precise
#else
#define MU_PRECISE
#endif
layout(location = 0) in vec4 positionAndBone;
layout(location = 1) in vec4 normalAndBone;
layout(location = 2) in vec2 uv;
uniform mat4 viewProjection;
uniform vec3 eyeDepthAxis;
uniform float eyeDepthOffset;
uniform vec3 position;
uniform float scale;
uniform int formula;
uniform float boneScale;
uniform uint firstPaletteRow;
uniform int lit;
uniform vec4 color;
uniform vec2 uvShift;
uniform int flattened;
uniform float groundSpread;
uniform vec3 groundOrigin;
uniform samplerBuffer paletteRows;
out vec2 fragmentUv;
out vec4 fragmentColor;
out float fragmentDistance;
// Render::SkinFormula's values.
const int FormulaWorld = 1;
const int FormulaAroundBones = 2;
const uint RowsPerBone = 3u;
// Render::NormalLight's light, gain, ambient and darkest.
const vec3 Light = vec3(1.3, 0.0, 2.0);
const float Gain = 0.8;
const float Ambient = 0.4;
const float Darkest = 0.2;
// Render::FlattenOnTheGround's horizon and lift.
const float Horizon = 4000.0;
const float Lift = 5.0;
struct Bone
{
    vec4 x;
    vec4 y;
    vec4 z;
};
Bone BoneAt(float index)
{
    uint row = firstPaletteRow + uint(index) * RowsPerBone;
    return Bone(texelFetch(paletteRows, int(row)), texelFetch(paletteRows, int(row + 1u)),
                texelFetch(paletteRows, int(row + 2u)));
}
// Math::VectorRotate: glm's mat3 * vec3.
vec3 Rotate(Bone bone, vec3 v)
{
    MU_PRECISE vec3 rotated;
    rotated.x = bone.x.x * v.x + bone.x.y * v.y + bone.x.z * v.z;
    rotated.y = bone.y.x * v.x + bone.y.y * v.y + bone.y.z * v.z;
    rotated.z = bone.z.x * v.x + bone.z.y * v.y + bone.z.z * v.z;
    return rotated;
}
// Render::SkinPosition as (R·p·k + t)·s + P: Object is k = 1, and World is k = 1 without s and P.
vec3 SkinPosition(Bone bone, vec3 rest)
{
    float k = formula == FormulaAroundBones ? boneScale : 1.0;
    vec3 translation = vec3(bone.x.w, bone.y.w, bone.z.w);
    MU_PRECISE vec3 around = Rotate(bone, rest) * k + translation;
    if (formula == FormulaWorld)
    {
        return around;
    }
    MU_PRECISE vec3 world = around * scale + position;
    return world;
}
// Render::FlattenOnTheGround, which works in double on the CPU.
vec3 OnTheGround(vec3 world)
{
    float x = world.x - groundOrigin.x;
    float z = world.z - groundOrigin.z;
    MU_PRECISE vec3 flattenedPosition;
    flattenedPosition.x = (x + groundSpread) * z / (z - Horizon) + x + groundOrigin.x;
    flattenedPosition.y = (world.y - groundOrigin.y) + groundOrigin.y;
    flattenedPosition.z = groundOrigin.z + Lift;
    return flattenedPosition;
}
// Render::NormalLight, in its order: y, x and z.
float NormalLight(vec3 normal)
{
    MU_PRECISE float light = (Light.y * normal.y + Light.x * normal.x + Light.z * normal.z) * Gain + Ambient;
    return light < Darkest ? Darkest : light;
}
void main()
{
    Bone positionBone = BoneAt(positionAndBone.w);
    vec3 world = SkinPosition(positionBone, positionAndBone.xyz);
    if (flattened != 0)
    {
        world = OnTheGround(world);
    }
    vec4 shaded = color;
    if (lit != 0)
    {
        Bone normalBone = BoneAt(normalAndBone.w);
        MU_PRECISE vec3 rgb = color.rgb * NormalLight(Rotate(normalBone, normalAndBone.xyz));
        shaded = vec4(rgb, color.a);
    }
    MU_PRECISE vec2 shiftedUv = uv + uvShift;
    fragmentUv = shiftedUv;
    fragmentColor = clamp(shaded, 0.0, 1.0);
    gl_Position = viewProjection * vec4(world, 1.0);
#ifdef MU_VULKAN_CLIP_SPACE
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
    fragmentDistance = abs(dot(eyeDepthAxis, world) + eyeDepthOffset);
}
)";
} // namespace Client::Render::Gl
