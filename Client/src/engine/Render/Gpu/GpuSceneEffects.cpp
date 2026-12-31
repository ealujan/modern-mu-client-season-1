#include "Render/Gpu/GpuSceneEffects.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuFrameTextures.h"
#include "Render/Gpu/GpuFullscreen.h"
#include "Render/Gpu/GpuPassRecorder.h"
#include "Render/Gpu/GpuPipelines.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/SdlReason.h"
#include "Render/SceneLamp.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
constexpr SDL_GPUTextureFormat SceneFormat = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
constexpr SDL_GPUTextureFormat ContactFormat = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
constexpr SDL_GPUTextureFormat DepthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
constexpr SDL_GPUSampleCount Samples = SDL_GPU_SAMPLECOUNT_4;
constexpr int SunDepthSide = 2048;
constexpr int MostLamps = 24;

// The way to the sun: lower than Render::NormalLight's, so that a shadow falls beside its body and not under it.
const glm::vec3 SunWay = glm::normalize(glm::vec3(1.3f, 0.55f, 1.55f));
// World units: how far along the eye's way the picture's middle is, how far around it the shadows reach, and how far
// towards the sun a caster may be.
constexpr float FocusDistance = 1150.0f;
constexpr float SunReach = 1250.0f;
constexpr float SunDepthReach = 2500.0f;

// Shaders/SceneCommon.hlsli's SceneCamera.
struct CameraUniforms
{
    glm::vec3 eye{};
    float depthScale = 0.0f;
    glm::vec3 corner{};
    float depthOffset = 0.0f;
    glm::vec3 right{};
    float unused0 = 0.0f;
    glm::vec3 down{};
    float unused1 = 0.0f;
    glm::vec2 origin{};
    glm::vec2 size{};
};
static_assert(sizeof(CameraUniforms) == 80);

// SceneModel.frag.hlsl's.
struct SceneUniforms
{
    CameraUniforms camera;
    glm::vec4 shadowRight{};
    glm::vec4 shadowDown{};
    glm::vec4 shadowDepth{};
    glm::vec3 sun{};
    float shadowTexel = 0.0f;
    std::int32_t shadows = 0;
    std::int32_t pixelLight = 0;
    std::int32_t contact = 0;
    std::int32_t softness = 0;
    std::int32_t glow = 0;
    std::int32_t lampCount = 0;
    std::int32_t edges = 0;
    std::int32_t unused = 0;
    glm::vec4 shadowTint{};
    std::array<glm::vec4, MostLamps> lampPlaceAndReach{};
    std::array<glm::vec4, MostLamps> lampColor{};
};
static_assert(sizeof(SceneUniforms) == 192 + 2 * 16 * MostLamps);

// GlowDown.frag.hlsl's and GlowUp.frag.hlsl's.
struct GlowDownUniforms
{
    glm::vec2 texel{};
    std::int32_t first = 0;
    float unused = 0.0f;
};
struct GlowUpUniforms
{
    glm::vec2 texel{};
    glm::vec2 targetTexel{};
    float weight = 1.0f;
    float unused0 = 0.0f;
    float unused1 = 0.0f;
    float unused2 = 0.0f;
};

// SceneFinish.frag.hlsl's, with the look of the grading.
struct FinishUniforms
{
    CameraUniforms camera;
    glm::vec2 targetTexel{};
    float glow = 0.0f;
    std::int32_t grading = 0;
    glm::vec3 air{};
    float airStart = 1150.0f;
    float airReach = 1500.0f;
    float airMost = 0.0f;
    float saturation = 1.0f;
    float contrast = 0.0f;
    glm::vec3 darkTint{1.0f};
    float vignette = 0.18f;
    glm::vec3 brightTint{1.0f};
    float exposure = 1.0f;
};
static_assert(sizeof(FinishUniforms) == 160);

// The scene's alpha counts what glows, and an empty scene does not.
constexpr float NoGlow = 0.0f;
constexpr float GlowStrength = 0.6f;
constexpr float GlowSpread = 0.8f;
// The glow's step that lights what is around a flame.
constexpr std::size_t WideGlow = 3;

template <typename Uniforms> std::span<const std::byte> BytesOf(const Uniforms& uniforms)
{
    return std::as_bytes(std::span(&uniforms, 1));
}

SDL_GPUTexture* CreateTexture(SDL_GPUDevice* device, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage,
                              Core::PixelSize area, SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1)
{
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<std::uint32_t>(std::max(area.width, 1));
    info.height = static_cast<std::uint32_t>(std::max(area.height, 1));
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = samples;
    return SDL_CreateGPUTexture(device, &info);
}

SDL_GPUSampler* CreateShadowSampler(SDL_GPUDevice* device)
{
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = SDL_GPU_FILTER_LINEAR;
    info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    info.enable_compare = true;
    return SDL_CreateGPUSampler(device, &info);
}

Core::PixelSize HalfOf(Core::PixelSize size)
{
    return {std::max(size.width / 2, 1), std::max(size.height / 2, 1)};
}

glm::vec2 TexelOf(Core::PixelSize size)
{
    return {1.0f / static_cast<float>(size.width), 1.0f / static_cast<float>(size.height)};
}

// The first draw that is in the world: its pass's camera is the scene's.
const GpuQueuedDraw* FirstInTheWorld(std::span<const GpuQueuedPass> passes)
{
    for (const GpuQueuedPass& pass : passes)
        for (const GpuQueuedDraw& draw : pass.draws)
            if ((draw.kind == GpuDrawKind::Model || draw.kind == GpuDrawKind::SkinnedModel) && draw.model.world)
                return &draw;
    return nullptr;
}

glm::vec3 Unprojected(const glm::mat4& inverse, float x, float y)
{
    const glm::vec4 point = inverse * glm::vec4(x, y, 0.0f, 1.0f);
    return glm::vec3(point) / point.w;
}

// The camera back from a draw's view-projection: P·V's third row is the eye's depth times P's own, and its rays start
// at the point where the four planes of the sides meet.
CameraUniforms CameraOf(const GpuQueuedDraw& draw, int frameHeight)
{
    const glm::mat4& matrix = draw.model.viewProjection;
    const glm::vec3 axis = draw.model.eyeDepthAxis;
    CameraUniforms camera;
    camera.depthScale = glm::dot(glm::vec3(matrix[0][2], matrix[1][2], matrix[2][2]), axis);
    camera.depthOffset = matrix[3][2] - camera.depthScale * draw.model.eyeDepthOffset;
    const glm::mat4 inverse = glm::inverse(matrix);
    // The eye is where the clip position is (0, 0, z, 0).
    const glm::vec4 eye = inverse * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f);
    camera.eye = glm::vec3(eye) / eye.w;
    const auto way = [&](float x, float y)
    {
        const glm::vec3 to = Unprojected(inverse, x, y) - camera.eye;
        return to / -glm::dot(axis, to);
    };
    camera.corner = way(-1.0f, 1.0f);
    camera.right = way(1.0f, 1.0f) - camera.corner;
    camera.down = way(-1.0f, -1.0f) - camera.corner;
    camera.origin = {static_cast<float>(draw.viewport.x),
                     static_cast<float>(frameHeight - draw.viewport.y - draw.viewport.height)};
    camera.size = {static_cast<float>(draw.viewport.width), static_cast<float>(draw.viewport.height)};
    return camera;
}

struct Sun
{
    // What Model.vert.hlsl takes.
    glm::mat4 viewProjection{1.0f};
    // A place in the world to the map's u, v and depth.
    glm::vec4 right{};
    glm::vec4 down{};
    glm::vec4 depth{};
};

// The map moves by whole texels, so that the shadows' edges do not crawl as the camera does.
Sun SunOver(const CameraUniforms& camera)
{
    const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), SunWay));
    const glm::vec3 up = glm::cross(SunWay, right);
    const glm::vec3 middle = camera.eye + (camera.corner + camera.right * 0.5f + camera.down * 0.5f) * FocusDistance;
    constexpr float Texel = 2.0f * SunReach / static_cast<float>(SunDepthSide);
    const auto snapped = [](float value) { return std::floor(value / Texel) * Texel; };
    const float x = snapped(glm::dot(middle, right));
    const float y = snapped(glm::dot(middle, up));
    const float z = glm::dot(middle, SunWay);
    const glm::vec4 rowX(right / SunReach, -x / SunReach);
    const glm::vec4 rowY(up / SunReach, -y / SunReach);
    const glm::vec4 rowZ(-SunWay / SunDepthReach, z / SunDepthReach);
    const glm::vec4 last(0.0f, 0.0f, 0.0f, 1.0f);
    return Sun{.viewProjection = glm::transpose(glm::mat4(rowX, rowY, rowZ, last)),
               .right = rowX * 0.5f + last * 0.5f,
               .down = rowY * -0.5f + last * 0.5f,
               .depth = rowZ * 0.5f + last * 0.5f};
}
} // namespace

bool GpuEffects::Any() const
{
    return edges || filtering || glow || shadows || light || contact || softness || grading;
}

GpuEffects GpuEffectsFrom(std::string_view names)
{
    const auto has = [&](std::string_view name) { return names == "todo" || names.find(name) != names.npos; };
    return GpuEffects{.edges = has("bordes"),
                      .filtering = has("filtro"),
                      .glow = has("brillo"),
                      .shadows = has("sombras"),
                      .light = has("luz"),
                      .contact = has("contacto"),
                      .softness = has("suave"),
                      .grading = has("color")};
}

struct GpuSceneEffects::View
{
    CameraUniforms camera;
    Sun sun;
};

// The pipelines, their recorders and the samplers.
struct GpuSceneEffects::Pipelines
{
    GpuPipelines scene;
    GpuPipelines manyScene;
    GpuPipelines depth;
    GpuPipelines sunDepth;
    GpuPassRecorder sceneRecorder;
    GpuPassRecorder manySceneRecorder;
    GpuPassRecorder depthRecorder;
    GpuPassRecorder sunRecorder;
    SDL_GPUGraphicsPipeline* contact = nullptr;
    SDL_GPUGraphicsPipeline* contactBlur = nullptr;
    SDL_GPUGraphicsPipeline* glowDown = nullptr;
    SDL_GPUGraphicsPipeline* glowUp = nullptr;
    SDL_GPUGraphicsPipeline* finish = nullptr;
    SDL_GPUSampler* nearest = nullptr;
    SDL_GPUSampler* linear = nullptr;
    SDL_GPUSampler* shadow = nullptr;

    Pipelines(std::array<Core::Expected<GpuPipelines, std::string>, 4> made, const GpuTextureTable& textures,
              const GpuSkinnedMeshes& meshes, Core::Log& log)
        : scene(std::move(made[0]).Value()), manyScene(std::move(made[1]).Value()), depth(std::move(made[2]).Value()),
          sunDepth(std::move(made[3]).Value()), sceneRecorder(scene, textures, meshes, log),
          manySceneRecorder(manyScene, textures, meshes, log), depthRecorder(depth, textures, meshes, log),
          sunRecorder(sunDepth, textures, meshes, log)
    {
    }
};

Core::Expected<std::unique_ptr<GpuSceneEffects>, std::string> GpuSceneEffects::Create(GpuDevice& device,
                                                                                      const GpuTextureTable& textures,
                                                                                      const GpuSkinnedMeshes& meshes,
                                                                                      Core::Log& log)
{
    const auto make = [&](GpuPipelineUse use, SDL_GPUSampleCount samples)
    { return GpuPipelines::Create(device, SceneFormat, DepthFormat, {}, GpuPipelineLook{use, samples}); };
    std::array<Core::Expected<GpuPipelines, std::string>, 4> made{
        make(GpuPipelineUse::Scene, SDL_GPU_SAMPLECOUNT_1), make(GpuPipelineUse::Scene, Samples),
        make(GpuPipelineUse::Depth, SDL_GPU_SAMPLECOUNT_1), make(GpuPipelineUse::SunDepth, SDL_GPU_SAMPLECOUNT_1)};
    for (const auto& pipelines : made)
        if (!pipelines.HasValue())
            return Core::Unexpected(pipelines.Error());
    std::unique_ptr<GpuSceneEffects> effects(new GpuSceneEffects(device, log));
    effects->m_pipelines = std::make_unique<Pipelines>(std::move(made), textures, meshes, log);
    if (auto fullscreen = effects->CreateFullscreenPipelines(); !fullscreen.HasValue())
        return Core::Unexpected(fullscreen.Error());
    effects->m_sunDepth = CreateTexture(device.Device(), DepthFormat,
                                        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                        {SunDepthSide, SunDepthSide});
    if (effects->m_sunDepth == nullptr)
        return Core::Unexpected(SdlFailure("crear el mapa de sombras"));
    return effects;
}

GpuSceneEffects::GpuSceneEffects(GpuDevice& device, Core::Log& log) : m_device(device), m_log(log) {}

Core::Expected<void, std::string> GpuSceneEffects::CreateFullscreenPipelines()
{
    SDL_GPUDevice* gpu = m_device.Device();
    auto vertex = CreateGpuShader(m_device, GpuProgram::FullscreenVertex);
    if (!vertex.HasValue())
        return Core::Unexpected(vertex.Error());
    struct Wanted
    {
        GpuProgram program;
        SDL_GPUTextureFormat format;
        SDL_GPUGraphicsPipeline** pipeline;
        FullscreenBlend blend = FullscreenBlend::Replace;
    };
    for (const Wanted& wanted :
         {Wanted{GpuProgram::ContactFragment, ContactFormat, &m_pipelines->contact},
          Wanted{GpuProgram::ContactBlurFragment, ContactFormat, &m_pipelines->contactBlur},
          Wanted{GpuProgram::GlowDownFragment, SceneFormat, &m_pipelines->glowDown},
          Wanted{GpuProgram::GlowUpFragment, SceneFormat, &m_pipelines->glowUp, FullscreenBlend::Add},
          Wanted{GpuProgram::SceneFinishFragment, ColorFormat, &m_pipelines->finish}})
    {
        auto fragment = CreateGpuShader(m_device, wanted.program);
        if (!fragment.HasValue())
            return Core::Unexpected(fragment.Error());
        *wanted.pipeline =
            CreateFullscreenPipeline(gpu, wanted.format, vertex.Value().Get(), fragment.Value().Get(), wanted.blend);
        if (*wanted.pipeline == nullptr)
            return Core::Unexpected(SdlFailure("armar un pipeline de los efectos de la escena"));
    }
    m_pipelines->nearest = CreateClampedSampler(gpu, SDL_GPU_FILTER_NEAREST);
    m_pipelines->linear = CreateClampedSampler(gpu, SDL_GPU_FILTER_LINEAR);
    m_pipelines->shadow = CreateShadowSampler(gpu);
    if (m_pipelines->nearest == nullptr || m_pipelines->linear == nullptr || m_pipelines->shadow == nullptr)
        return Core::Unexpected(SdlFailure("crear los samplers de los efectos de la escena"));
    return {};
}

GpuSceneEffects::~GpuSceneEffects()
{
    SDL_GPUDevice* gpu = m_device.Device();
    ReleaseTargets();
    if (m_sunDepth != nullptr)
        SDL_ReleaseGPUTexture(gpu, m_sunDepth);
    if (m_pipelines == nullptr)
        return;
    for (SDL_GPUGraphicsPipeline* pipeline : {m_pipelines->contact, m_pipelines->contactBlur, m_pipelines->glowDown,
                                              m_pipelines->glowUp, m_pipelines->finish})
        if (pipeline != nullptr)
            SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
    for (SDL_GPUSampler* sampler : {m_pipelines->nearest, m_pipelines->linear, m_pipelines->shadow})
        if (sampler != nullptr)
            SDL_ReleaseGPUSampler(gpu, sampler);
}

void GpuSceneEffects::ReleaseTargets()
{
    const auto release = [this](SDL_GPUTexture*& texture)
    {
        if (texture != nullptr)
            SDL_ReleaseGPUTexture(m_device.Device(), std::exchange(texture, nullptr));
    };
    for (SDL_GPUTexture** texture :
         {&m_depth, &m_contact, &m_contactSmooth, &m_color, &m_plainDepth, &m_manyColor, &m_manyDepth})
        release(*texture);
    for (SDL_GPUTexture*& texture : m_glow)
        release(texture);
    m_area = {};
}

bool GpuSceneEffects::Follow(Core::PixelSize area)
{
    if (area == m_area)
        return true;
    ReleaseTargets();
    SDL_GPUDevice* gpu = m_device.Device();
    constexpr SDL_GPUTextureUsageFlags ColorUse = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    constexpr SDL_GPUTextureUsageFlags DepthUse = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    m_depth = CreateTexture(gpu, DepthFormat, DepthUse | SDL_GPU_TEXTUREUSAGE_SAMPLER, area);
    m_contact = CreateTexture(gpu, ContactFormat, ColorUse, area);
    m_contactSmooth = CreateTexture(gpu, ContactFormat, ColorUse, area);
    m_color = CreateTexture(gpu, SceneFormat, ColorUse, area);
    m_plainDepth = CreateTexture(gpu, DepthFormat, DepthUse, area);
    m_manyColor = CreateTexture(gpu, SceneFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, area, Samples);
    m_manyDepth = CreateTexture(gpu, DepthFormat, DepthUse, area, Samples);
    bool made = m_depth != nullptr && m_contact != nullptr && m_contactSmooth != nullptr && m_color != nullptr &&
                m_plainDepth != nullptr && m_manyColor != nullptr && m_manyDepth != nullptr;
    Core::PixelSize size = area;
    for (SDL_GPUTexture*& texture : m_glow)
    {
        size = HalfOf(size);
        texture = CreateTexture(gpu, SceneFormat, ColorUse, size);
        made = made && texture != nullptr;
    }
    if (!made)
    {
        m_log.Error("{}", SdlFailure("crear las texturas de los efectos de la escena"));
        ReleaseTargets();
        return false;
    }
    m_area = area;
    return true;
}

bool GpuSceneEffects::Draw(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const GpuEffects& effects,
                           SDL_GPUTexture* frame, Core::PixelSize area)
{
    const GpuQueuedDraw* first = FirstInTheWorld(scene.passes);
    if (first == nullptr || !Follow(area))
        return false;
    View view;
    view.camera = CameraOf(*first, area.height);
    view.sun = SunOver(view.camera);
    RecordDepth(commands, scene, view);
    if (effects.contact)
        RecordContact(commands, view);
    RecordScene(commands, scene, effects, view);
    if (effects.glow)
        RecordGlow(commands);
    RecordFinish(commands, scene.mood, effects, view, frame);
    return true;
}

void GpuSceneEffects::RecordDepth(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const View& view)
{
    GpuPassTarget sun{.depth = m_sunDepth, .area = {SunDepthSide, SunDepthSide}, .clearDepth = true};
    GpuPassTarget eye{.depth = m_depth, .area = m_area, .clearDepth = true};
    for (const GpuQueuedPass& pass : scene.passes)
    {
        m_pipelines->sunRecorder.Record(
            commands, pass, scene.vertices, sun, m_area, scene.background,
            GpuPassLook{.draws = GpuPassDraws::Casters, .viewProjection = view.sun.viewProjection});
        m_pipelines->depthRecorder.Record(commands, pass, scene.vertices, eye, m_area, scene.background,
                                          GpuPassLook{.draws = GpuPassDraws::Solids});
        sun.clearDepth = false;
        eye.clearDepth = false;
    }
}

void GpuSceneEffects::RecordContact(SDL_GPUCommandBuffer* commands, const View& view)
{
    const SDL_GPUTextureSamplerBinding depth{.texture = m_depth, .sampler = m_pipelines->nearest};
    Fullscreen(commands, "el contacto", m_pipelines->contact, {&depth, 1}, BytesOf(view.camera), m_contact);
    const SDL_GPUTextureSamplerBinding rough{.texture = m_contact, .sampler = m_pipelines->nearest};
    Fullscreen(commands, "el contacto suavizado", m_pipelines->contactBlur, {&rough, 1}, {}, m_contactSmooth);
}

void GpuSceneEffects::RecordScene(SDL_GPUCommandBuffer* commands, const GpuSceneFrame& scene, const GpuEffects& effects,
                                  const View& view)
{
    SceneUniforms uniforms{.camera = view.camera,
                           .shadowRight = view.sun.right,
                           .shadowDown = view.sun.down,
                           .shadowDepth = view.sun.depth,
                           .sun = SunWay,
                           .shadowTexel = 1.0f / static_cast<float>(SunDepthSide),
                           .shadows = Flag(effects.shadows),
                           .pixelLight = Flag(effects.light),
                           .contact = Flag(effects.contact),
                           .softness = Flag(effects.softness),
                           .glow = Flag(effects.glow),
                           .edges = Flag(effects.edges),
                           .shadowTint = glm::vec4(scene.mood.shadow, 1.0f)};
    for (const SceneLamp& lamp : scene.lamps)
    {
        if (uniforms.lampCount == MostLamps)
            break;
        const auto slot = static_cast<std::size_t>(uniforms.lampCount++);
        uniforms.lampPlaceAndReach[slot] = glm::vec4(lamp.position, lamp.reach);
        uniforms.lampColor[slot] = glm::vec4(lamp.color, 0.0f);
    }
    const std::array<SDL_GPUTextureSamplerBinding, 3> inputs{
        {{m_sunDepth, m_pipelines->shadow}, {m_contactSmooth, m_pipelines->nearest}, {m_depth, m_pipelines->nearest}}};
    const GpuPassLook look{.draws = effects.shadows ? GpuPassDraws::WithoutFlatShadows : GpuPassDraws::All,
                           .filtered = effects.filtering,
                           .inputs = inputs,
                           .uniforms = BytesOf(uniforms)};
    GpuPassTarget target{.color = effects.edges ? m_manyColor : m_color,
                         .depth = effects.edges ? m_manyDepth : m_plainDepth,
                         .area = m_area,
                         .clearDepth = true,
                         .resolved = effects.edges ? m_color : nullptr,
                         .clearAlpha = NoGlow};
    GpuPassRecorder& recorder = effects.edges ? m_pipelines->manySceneRecorder : m_pipelines->sceneRecorder;
    for (const GpuQueuedPass& pass : scene.passes)
    {
        recorder.Record(commands, pass, scene.vertices, target, m_area, scene.background, look);
        target.loadColor = true;
        target.clearDepth = false;
    }
}

// Down to a target of a few pixels, and back up adding each one to the bigger.
void GpuSceneEffects::RecordGlow(SDL_GPUCommandBuffer* commands)
{
    Core::PixelSize size = m_area;
    std::array<Core::PixelSize, GlowSteps> sizes{};
    SDL_GPUTexture* source = m_color;
    for (std::size_t step = 0; step < GlowSteps; ++step)
    {
        const GlowDownUniforms uniforms{.texel = TexelOf(size), .first = Flag(step == 0)};
        const SDL_GPUTextureSamplerBinding image{.texture = source, .sampler = m_pipelines->linear};
        Fullscreen(commands, "el brillo", m_pipelines->glowDown, {&image, 1}, BytesOf(uniforms), m_glow[step]);
        source = m_glow[step];
        size = HalfOf(size);
        sizes[step] = size;
    }
    for (std::size_t step = GlowSteps - 1; step > 0; --step)
    {
        const GlowUpUniforms uniforms{
            .texel = TexelOf(sizes[step]), .targetTexel = TexelOf(sizes[step - 1]), .weight = GlowSpread};
        const SDL_GPUTextureSamplerBinding image{.texture = m_glow[step], .sampler = m_pipelines->linear};
        Fullscreen(commands, "el brillo", m_pipelines->glowUp, {&image, 1}, BytesOf(uniforms), m_glow[step - 1], true);
    }
}

void GpuSceneEffects::RecordFinish(SDL_GPUCommandBuffer* commands, const SceneMood& mood, const GpuEffects& effects,
                                   const View& view, SDL_GPUTexture* frame)
{
    const FinishUniforms uniforms{.camera = view.camera,
                                  .targetTexel = TexelOf(m_area),
                                  .glow = effects.glow ? GlowStrength : 0.0f,
                                  .grading = Flag(effects.grading),
                                  .air = mood.air,
                                  .airMost = mood.airMost,
                                  .saturation = mood.saturation,
                                  .contrast = mood.contrast,
                                  .darkTint = mood.darkTint,
                                  .brightTint = mood.brightTint,
                                  .exposure = effects.grading ? mood.exposure : 1.0f};
    const std::array<SDL_GPUTextureSamplerBinding, 4> images{{{m_color, m_pipelines->nearest},
                                                              {m_glow[0], m_pipelines->linear},
                                                              {m_depth, m_pipelines->nearest},
                                                              {m_glow[WideGlow], m_pipelines->linear}}};
    Fullscreen(commands, "la escena terminada", m_pipelines->finish, images, BytesOf(uniforms), frame);
}

void GpuSceneEffects::Fullscreen(SDL_GPUCommandBuffer* commands, std::string_view name,
                                 SDL_GPUGraphicsPipeline* pipeline,
                                 std::span<const SDL_GPUTextureSamplerBinding> images,
                                 std::span<const std::byte> constants, SDL_GPUTexture* target, bool adds)
{
    const auto drawn = DrawFullscreen(commands,
                                      FullscreenPass{.name = name,
                                                     .pipeline = pipeline,
                                                     .images = images,
                                                     .constants = constants,
                                                     .blend = adds ? FullscreenBlend::Add : FullscreenBlend::Replace},
                                      target);
    if (!drawn.HasValue())
        m_log.Error("{}", drawn.Error());
}
} // namespace Client::Render::Gpu
