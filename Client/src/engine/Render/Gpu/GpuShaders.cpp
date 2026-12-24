#include "Render/Gpu/GpuShaders.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuShaderBlobs.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Render::Gpu
{
namespace
{
constexpr const char* EntryPoint = "main";
// Every program reads one block of uniforms (the projection, the flags and the fog, or FSR's constants) but the
// fullscreen triangle's, which reads none; a fragment program also samples one texture. The skinned models' vertex
// program reads the model's block and the draw's, and the palettes.
constexpr std::uint32_t UniformBufferCount = 1;
constexpr std::uint32_t FragmentSamplerCount = 1;
constexpr std::uint32_t SkinnedUniformBufferCount = 2;
constexpr std::uint32_t SkinnedStorageBufferCount = 1;

struct ProgramBlobs
{
    std::string_view name;
    SDL_GPUShaderStage stage;
    std::span<const std::uint8_t> spirv;
    std::span<const std::uint8_t> dxil;
    std::uint32_t uniformBuffers = UniformBufferCount;
    std::uint32_t storageBuffers = 0;
};

ProgramBlobs BlobsOf(GpuProgram program)
{
    namespace Blobs = ShaderBlobs;
    switch (program)
    {
    case GpuProgram::SpriteVertex:
        return {"SpriteVertex", SDL_GPU_SHADERSTAGE_VERTEX, Blobs::SpriteVertexSpirv, Blobs::SpriteVertexDxil};
    case GpuProgram::SpriteFragment:
        return {"SpriteFragment", SDL_GPU_SHADERSTAGE_FRAGMENT, Blobs::SpriteFragmentSpirv, Blobs::SpriteFragmentDxil};
    case GpuProgram::GuiVertex:
        return {"GuiVertex", SDL_GPU_SHADERSTAGE_VERTEX, Blobs::GuiVertexSpirv, Blobs::GuiVertexDxil};
    case GpuProgram::GuiFragment:
        return {"GuiFragment", SDL_GPU_SHADERSTAGE_FRAGMENT, Blobs::GuiFragmentSpirv, Blobs::GuiFragmentDxil};
    case GpuProgram::ModelVertex:
        return {"ModelVertex", SDL_GPU_SHADERSTAGE_VERTEX, Blobs::ModelVertexSpirv, Blobs::ModelVertexDxil};
    case GpuProgram::ModelFragment:
        return {"ModelFragment", SDL_GPU_SHADERSTAGE_FRAGMENT, Blobs::ModelFragmentSpirv, Blobs::ModelFragmentDxil};
    case GpuProgram::SkinnedModelVertex:
        return {.name = "SkinnedModelVertex",
                .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                .spirv = Blobs::SkinnedModelVertexSpirv,
                .dxil = Blobs::SkinnedModelVertexDxil,
                .uniformBuffers = SkinnedUniformBufferCount,
                .storageBuffers = SkinnedStorageBufferCount};
    case GpuProgram::FullscreenVertex:
        return {"FullscreenVertex", SDL_GPU_SHADERSTAGE_VERTEX, Blobs::FullscreenVertexSpirv,
                Blobs::FullscreenVertexDxil, 0};
    case GpuProgram::FsrEasuFragment:
        return {"FsrEasuFragment", SDL_GPU_SHADERSTAGE_FRAGMENT, Blobs::FsrEasuFragmentSpirv,
                Blobs::FsrEasuFragmentDxil};
    case GpuProgram::FsrRcasFragment:
        return {"FsrRcasFragment", SDL_GPU_SHADERSTAGE_FRAGMENT, Blobs::FsrRcasFragmentSpirv,
                Blobs::FsrRcasFragmentDxil};
    }
    return {"unknown", SDL_GPU_SHADERSTAGE_VERTEX, {}, {}};
}
} // namespace

GpuShader::GpuShader(SDL_GPUDevice* device, SDL_GPUShader* shader) : m_device(device), m_shader(shader) {}

GpuShader::GpuShader(GpuShader&& other) noexcept
    : m_device(std::exchange(other.m_device, nullptr)), m_shader(std::exchange(other.m_shader, nullptr))
{
}

GpuShader& GpuShader::operator=(GpuShader&& other) noexcept
{
    if (this != &other)
    {
        Release();
        m_device = std::exchange(other.m_device, nullptr);
        m_shader = std::exchange(other.m_shader, nullptr);
    }
    return *this;
}

GpuShader::~GpuShader()
{
    Release();
}

SDL_GPUShader* GpuShader::Get() const
{
    return m_shader;
}

void GpuShader::Release()
{
    if (m_shader != nullptr)
    {
        SDL_ReleaseGPUShader(m_device, m_shader);
        m_shader = nullptr;
    }
}

Core::Expected<GpuShader, std::string> CreateGpuShader(const GpuDevice& device, GpuProgram program)
{
    const ProgramBlobs blobs = BlobsOf(program);
    const SDL_GPUShaderFormat format = device.ShaderFormat();
    const std::span<const std::uint8_t> code = format == SDL_GPU_SHADERFORMAT_SPIRV ? blobs.spirv : blobs.dxil;

    SDL_GPUShaderCreateInfo info{};
    info.code_size = code.size();
    info.code = code.data();
    info.entrypoint = EntryPoint;
    info.format = format;
    info.stage = blobs.stage;
    info.num_samplers = blobs.stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? FragmentSamplerCount : 0;
    info.num_uniform_buffers = blobs.uniformBuffers;
    info.num_storage_buffers = blobs.storageBuffers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device.Device(), &info);
    if (shader == nullptr)
    {
        return Core::Unexpected(std::string("no se pudo crear el shader ") + std::string(blobs.name) + ": " +
                                SDL_GetError());
    }
    return GpuShader(device.Device(), shader);
}
} // namespace Client::Render::Gpu
