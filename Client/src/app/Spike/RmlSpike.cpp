#include "Spike/RmlSpike.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/Window.h"
#include "Spike/RmlGlRenderer.h"

#include <RmlUi/Core.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::App::Spike
{
namespace
{
// RmlUi's clock: seconds since the spike started, from a steady clock.
class SpikeSystem final : public Rml::SystemInterface
{
public:
    double GetElapsedTime() override
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    }

    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        std::fprintf(stderr, "[rmlui-spike] rml(%d): %s\n", static_cast<int>(type), message.c_str());
        return true;
    }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

// The documents in the order they stack: the tooltip is last, over the inventory.
constexpr std::array<std::string_view, 4> DocumentOrder{"bar", "chat", "inventory", "tooltip"};
// The brief's reference height, 480: 1 dp is one unit of the original's 640 x 480 screen.
constexpr float ReferenceHeight = 480.0f;
constexpr int StatsEvery = 240;

std::vector<std::string> Split(std::string_view list)
{
    std::vector<std::string> names;
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string_view::npos)
            end = list.size();
        if (end > start)
            names.emplace_back(list.substr(start, end - start));
        start = end + 1;
    }
    return names;
}

bool Wants(const std::vector<std::string>& names, std::string_view name)
{
    for (const std::string& wanted : names)
    {
        if (wanted == name)
            return true;
    }
    return false;
}
} // namespace

struct RmlSpike::Impl
{
    Impl(Platform::Sdl::Window& windowOfTheGame, Core::Log& logOfTheGame)
        : window(windowOfTheGame), log(logOfTheGame), renderer(windowOfTheGame.Gl())
    {
    }

    Platform::Sdl::Window& window;
    Core::Log& log;
    SpikeSystem system;
    RmlGlRenderer renderer;
    Rml::Context* context = nullptr;
    Core::PixelSize size{};
    bool initialised = false;
    int frames = 0;
    double updateSeconds = 0.0;
    double renderSeconds = 0.0;

    ~Impl()
    {
        if (initialised)
            Rml::Shutdown();
    }

    void Follow(Core::PixelSize pixels)
    {
        if (pixels == size)
            return;
        size = pixels;
        context->SetDimensions(Rml::Vector2i(pixels.width, pixels.height));
        context->SetDensityIndependentPixelRatio(static_cast<float>(pixels.height) / ReferenceHeight);
    }
};

RmlSpike::RmlSpike(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

RmlSpike::~RmlSpike() = default;

std::unique_ptr<RmlSpike> RmlSpike::FromEnvironment(Platform::Sdl::Window& window, const std::filesystem::path& assets,
                                                    Core::Log& log)
{
    const char* value = std::getenv("MURET_SPIKE_RMLUI");
    if (value == nullptr)
        return nullptr;
    auto impl = std::make_unique<Impl>(window, log);
    if (!impl->renderer.Ready())
    {
        log.Error("RmlUi spike: {}", impl->renderer.Error());
        return nullptr;
    }
    Rml::SetSystemInterface(&impl->system);
    Rml::SetRenderInterface(&impl->renderer);
    if (!Rml::Initialise())
    {
        log.Error("RmlUi spike: Rml::Initialise failed");
        return nullptr;
    }
    impl->initialised = true;
    impl->size = window.PixelSize();
    impl->context = Rml::CreateContext("spike", Rml::Vector2i(impl->size.width, impl->size.height));
    if (impl->context == nullptr)
    {
        log.Error("RmlUi spike: CreateContext failed");
        return nullptr;
    }
    impl->context->SetDensityIndependentPixelRatio(static_cast<float>(impl->size.height) / ReferenceHeight);

    const std::filesystem::path fonts = assets / "fonts";
    // Alegreya Sans for the numbers and the lines (Medium is the regular weight), Alegreya for the titles.
    const bool medium =
        Rml::LoadFontFace((fonts / "AlegreyaSans-Medium.ttf").string(), false, Rml::Style::FontWeight::Normal);
    const bool bold =
        Rml::LoadFontFace((fonts / "AlegreyaSans-Bold.ttf").string(), false, Rml::Style::FontWeight::Bold);
    const bool serif = Rml::LoadFontFace((fonts / "Alegreya[wght].ttf").string());
    log.Info("RmlUi spike: fonts medium {}, bold {}, serif {}", medium, bold, serif);

    const std::vector<std::string> wanted = Split(value);
    for (const std::string_view name : DocumentOrder)
    {
        if (!Wants(wanted, name))
            continue;
        const std::string path = (assets / "rml" / (std::string(name) + ".rml")).string();
        Rml::ElementDocument* document = impl->context->LoadDocument(path);
        if (document == nullptr)
        {
            log.Error("RmlUi spike: cannot load {}", path);
            continue;
        }
        document->Show();
        log.Info("RmlUi spike: showing {}", path);
    }
    log.Info("RmlUi spike: {}x{}, 1 dp = {} px", impl->size.width, impl->size.height,
             static_cast<double>(impl->size.height) / static_cast<double>(ReferenceHeight));
    return std::unique_ptr<RmlSpike>(new RmlSpike(std::move(impl)));
}

void RmlSpike::Draw()
{
    Impl& spike = *m_impl;
    spike.Follow(spike.window.PixelSize());
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    spike.context->Update();
    const auto updated = Clock::now();
    spike.renderer.BeginFrame(spike.size.width, spike.size.height);
    spike.context->Render();
    spike.renderer.EndFrame();
    const auto rendered = Clock::now();
    spike.updateSeconds += std::chrono::duration<double>(updated - start).count();
    spike.renderSeconds += std::chrono::duration<double>(rendered - updated).count();
    if (++spike.frames % StatsEvery == 0)
    {
        spike.log.Info("RmlUi spike: {} frames, update {:.3f} ms and render {:.3f} ms per frame (CPU side)",
                       spike.frames, spike.updateSeconds * 1000.0 / StatsEvery,
                       spike.renderSeconds * 1000.0 / StatsEvery);
        spike.updateSeconds = 0.0;
        spike.renderSeconds = 0.0;
    }
}
} // namespace Client::App::Spike
