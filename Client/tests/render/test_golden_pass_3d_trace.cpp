#include "Core/PixelSize.h"
#include "Math/RoundedMath.h"
#include "Render/Pass3D.h"
#include "Camera/SceneCameras.h"
#include "Camera/GameCamera.h"

#include "support/GlTrace.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int4.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

// Client::Render::MakePass3D against the 3D passes of the lab's GL traces (MU_CLIENT_GL_TRACE_DIR; 06 § Cámara): each
// glViewport, its perspective's glMultMatrixd and its view's glRotatef and glTranslatef. In the selection, the two
// passes with scene 4's camera (SelectionCamera): the top strip, 0x620db0(0, 0, 640, 48), and the world, 0x620db0(0,
// 25, 640, 430). In Lorencia the camera moves: the world's pass, 0x620db0(0, 0, 640, 432), with the camera computed
// from the trace's hero, gives its perspective and its view. Before those, each selection frame has a 45° perspective
// that draws nothing and the 2D one, which are not from a MuRet camera.
namespace
{
using Client::Camera::SelectionCamera;
using Client::Camera::WorldViewport;
using Client::Core::PixelSize;
using Client::Math::RoundedCos;
using Client::Math::RoundedSin;
using Client::Render::Camera3D;
using Client::Render::MakePass3D;
using Client::Render::Pass3D;
using Client::Render::ViewportRect;
using Client::Tests::GlTrace;
using Client::Tests::GlTraceFrame;
using Client::Tests::GlTraceMatrixCall;
using Client::Tests::GlTraceViewport;
using Client::Tests::ReadGlTrace;

constexpr std::string_view SelectionTrace = "character-selection-Frame_003207.txt";
constexpr std::string_view LorenciaTrace = "lorencia-Frame_016215.txt";

// The window of both traces.
constexpr PixelSize TraceWindow{1024, 768};

// The top strip and Lorencia's world (06 § Cámara).
constexpr ViewportRect TopStrip{0, 0, 640, 48};
constexpr ViewportRect LorenciaWorld{0, 0, 640, 432};

// The trace writes six decimals: how much the perspective may differ, relative to its value, and how much the view may
// differ, which carries coordinates of 15,000.
constexpr double ProjectionTolerance = 2e-6;
constexpr float ViewTolerance = 0.02f;

// A pass of the trace: its viewport, the perspective (by columns, like glMultMatrixd) and the glRotatef and
// glTranslatef that follow, in order: the first four are the camera's, and in Lorencia those of what the pass draws
// follow.
struct TracedPass
{
    GlTraceViewport viewport;
    std::vector<double> projection;
    std::vector<GlTraceMatrixCall> view;
};

// Each glViewport of a frame carries exactly one glMultMatrixd after it: pass n is viewport n with glMultMatrixd n and
// what follows up to the next one.
std::vector<TracedPass> PassesOf(const GlTraceFrame& frame)
{
    std::vector<TracedPass> passes;
    for (const GlTraceMatrixCall& call : frame.matrices)
    {
        if (call.name == "glMultMatrixd")
        {
            TracedPass pass;
            if (passes.size() < frame.viewports.size())
            {
                pass.viewport = frame.viewports[passes.size()];
            }
            pass.projection = call.values;
            passes.push_back(std::move(pass));
        }
        else if (!passes.empty() && (call.name == "glRotatef" || call.name == "glTranslatef"))
        {
            passes.back().view.push_back(call);
        }
    }
    return passes;
}

const TracedPass* FindPass(const std::vector<TracedPass>& passes, const glm::ivec4& viewport)
{
    for (const TracedPass& pass : passes)
    {
        if (glm::ivec4(pass.viewport.x, pass.viewport.y, pass.viewport.width, pass.viewport.height) == viewport)
        {
            return &pass;
        }
    }
    return nullptr;
}

// The glRotatef(angle, axis) matrix of the GL specification, by columns.
glm::mat4 GlRotation(double degrees, const glm::vec3& axis)
{
    const double radians = degrees * std::numbers::pi / 180.0;
    const auto c = static_cast<float>(RoundedCos(radians));
    const auto s = static_cast<float>(RoundedSin(radians));
    const glm::vec3 a = axis;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(a.x * a.x * (1 - c) + c, a.y * a.x * (1 - c) + a.z * s, a.x * a.z * (1 - c) - a.y * s, 0);
    m[1] = glm::vec4(a.x * a.y * (1 - c) - a.z * s, a.y * a.y * (1 - c) + c, a.y * a.z * (1 - c) + a.x * s, 0);
    m[2] = glm::vec4(a.x * a.z * (1 - c) + a.y * s, a.y * a.z * (1 - c) - a.x * s, a.z * a.z * (1 - c) + c, 0);
    return m;
}

// The camera's calls: three glRotatef and one glTranslatef.
constexpr std::size_t CameraCalls = 4;

// The trace camera's view: its three glRotatef and its glTranslatef multiplied in order, like the GL stack.
glm::mat4 TracedView(const TracedPass& pass)
{
    glm::mat4 view(1.0f);
    for (std::size_t k = 0; k < CameraCalls && k < pass.view.size(); ++k)
    {
        const GlTraceMatrixCall& call = pass.view[k];
        if (call.name == "glRotatef" && call.values.size() == 4)
        {
            const glm::vec3 axis(static_cast<float>(call.values[1]), static_cast<float>(call.values[2]),
                                 static_cast<float>(call.values[3]));
            view = view * GlRotation(call.values[0], axis);
        }
        else if (call.name == "glTranslatef" && call.values.size() == 3)
        {
            glm::mat4 translation(1.0f);
            translation[3] = glm::vec4(static_cast<float>(call.values[0]), static_cast<float>(call.values[1]),
                                       static_cast<float>(call.values[2]), 1.0f);
            view = view * translation;
        }
    }
    return view;
}

void ExpectTheProjection(const Pass3D& pass, const TracedPass& traced, std::size_t frame)
{
    ASSERT_EQ(traced.projection.size(), 16u) << "frame " << frame;
    const float* mine = glm::value_ptr(pass.projection);
    for (std::size_t k = 0; k < 16; ++k)
    {
        const double expected = traced.projection[k];
        EXPECT_NEAR(static_cast<double>(mine[k]), expected, ProjectionTolerance * std::max(1.0, std::abs(expected)))
            << "frame " << frame << ", la " << k << " de la perspectiva";
    }
}

void ExpectTheView(const Pass3D& pass, const TracedPass& traced, std::size_t frame)
{
    ASSERT_GE(traced.view.size(), CameraCalls) << "frame " << frame << ": tres glRotatef y un glTranslatef";
    const glm::mat4 expected = TracedView(traced);
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            EXPECT_NEAR(pass.view[column][row], expected[column][row], ViewTolerance)
                << "frame " << frame << ", la vista en [" << column << "][" << row << "]";
        }
    }
}

class GoldenPass3DTrace : public Client::Tests::GoldenAndGlTraceTest
{
protected:
    std::optional<GlTrace> LoadTrace(std::string_view name) const
    {
        const auto path = TraceFile(name);
        if (!path)
        {
            return std::nullopt;
        }
        auto trace = ReadGlTrace(*path);
        if (!trace.HasValue())
        {
            ADD_FAILURE() << name << ": " << trace.Error();
            return std::nullopt;
        }
        return std::move(trace).Value();
    }
};

// In each selection frame, the strip and the world with SelectionCamera give the trace's viewport, perspective and
// view.
TEST_F(GoldenPass3DTrace, TheSelectionCameraPassesMatch)
{
    const std::optional<GlTrace> trace = LoadTrace(SelectionTrace);
    ASSERT_TRUE(trace.has_value());
    ASSERT_FALSE(trace->frames.empty());

    for (std::size_t f = 0; f < trace->frames.size(); ++f)
    {
        const std::vector<TracedPass> passes = PassesOf(trace->frames[f]);
        for (const ViewportRect& rect : {TopStrip, WorldViewport})
        {
            const Pass3D pass = MakePass3D(TraceWindow, rect, SelectionCamera());
            const TracedPass* traced = FindPass(passes, pass.viewport);
            ASSERT_NE(traced, nullptr) << "frame " << f << ": ningún glViewport es el del pase de (" << rect.x << ", "
                                       << rect.y << ", " << rect.width << ", " << rect.height << ")";
            ExpectTheProjection(pass, *traced, f);
            ExpectTheView(pass, *traced, f);
        }
    }
}

// CL7.3 A: the camera is computed from the hero, without taking from the trace itself what is being checked.
TEST_F(GoldenPass3DTrace, TheLorenciaWorldPassMatches)
{
    const std::optional<GlTrace> trace = LoadTrace(LorenciaTrace);
    ASSERT_TRUE(trace.has_value());
    ASSERT_FALSE(trace->frames.empty());

    Client::Camera::GameCamera state;
    const Client::Camera::GameCameraInput input{.hero = {14350.0f, 12050.0f, 165.0f}, .cellAttribute = 0x01};
    for (std::size_t f = 0; f < trace->frames.size(); ++f)
    {
        const std::vector<TracedPass> passes = PassesOf(trace->frames[f]);
        const Camera3D camera = Client::Camera::StepGameCamera(state, input);
        const Pass3D pass = MakePass3D(TraceWindow, LorenciaWorld, camera);
        const TracedPass* traced = FindPass(passes, pass.viewport);
        ASSERT_NE(traced, nullptr) << "frame " << f << ": ningún glViewport es el del mundo";
        ASSERT_GE(traced->view.size(), CameraCalls) << "frame " << f;
        ExpectTheProjection(pass, *traced, f);
        ExpectTheView(pass, *traced, f);
    }
}
} // namespace
