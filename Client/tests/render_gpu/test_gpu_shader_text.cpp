#include "Render/AlphaTest.h"

#include <gtest/gtest.h>

#include <format>
#include <fstream>
#include <iterator>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
std::string SourceOf(const char* file)
{
    std::ifstream stream(std::string(MU_GPU_SHADER_DIR) + "/" + file);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}
} // namespace

// The HLSL writes the alpha test's reference as a literal: it is the one Render::AlphaTestReference names, as the
// GLSL's is (test_gl_shader).
TEST(GpuShaderText, TheSpriteAndModelShadersWriteTheReferenceTheCppNames)
{
    const std::string declaration = std::format("static const float AlphaReference = {};", AlphaTestReference);

    EXPECT_NE(SourceOf("Sprite.frag.hlsl").find(declaration), std::string::npos);
    EXPECT_NE(SourceOf("Model.frag.hlsl").find(declaration), std::string::npos);
}
} // namespace Client::Render::Gpu
