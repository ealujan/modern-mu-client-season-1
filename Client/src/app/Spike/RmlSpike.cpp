#include "Spike/RmlSpike.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/Window.h"
#include "Spike/RmlGlRenderer.h"

#include <RmlUi/Core.h>

#include <algorithm>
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
struct DocumentKind
{
    std::string_view name;     // the file, without .rml
    std::string_view switchOf; // the name in MURET_SPIKE_RMLUI that asks for it
    Screen screen;
};
// The footer (the notice, Menu, Credit, the ornament and the two texts) is under both login screens: one copy each.
constexpr std::array<DocumentKind, 9> DocumentOrder{{{"bar", "bar", Screen::Game},
                                                     {"chat", "chat", Screen::Game},
                                                     {"inventory", "inventory", Screen::Game},
                                                     {"tooltip", "tooltip", Screen::Game},
                                                     {"footer", "login", Screen::Account},
                                                     {"footer", "login", Screen::ServerList},
                                                     {"login", "login", Screen::Account},
                                                     {"servers", "login", Screen::ServerList},
                                                     {"selection", "selection", Screen::Selection}}};
// 1 dp is one unit of the original's 640 x 480 screen. Emanuel, 2026-12-09 (card "Tamaño de 1024x768"): every
// document measures what the original does at 1024 x 768, 1.6 px a unit, times the display scale the user set
// (Windows at 150 %: 2.4 px); a screen smaller than that shrinks it so the 640 x 480 design still fits.
constexpr float ReferenceWidth = 640.0f;
constexpr float ReferenceHeight = 480.0f;
constexpr float OriginalScaleAt1024 = 1.6f;

float DpRatio(Core::PixelSize pixels, float displayScale)
{
    const float fit = std::min(static_cast<float>(pixels.width) / ReferenceWidth,
                               static_cast<float>(pixels.height) / ReferenceHeight);
    const float display = displayScale > 0.0f ? displayScale : 1.0f;
    return std::min(fit, OriginalScaleAt1024 * display);
}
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
    float dpRatio = 0.0f;
    struct Shown
    {
        Rml::ElementDocument* document = nullptr;
        std::string_view name;
        Screen screen = Screen::None;
        bool visible = false;
    };
    std::vector<Shown> documents;
    bool initialised = false;
    int frames = 0;
    double updateSeconds = 0.0;
    double renderSeconds = 0.0;

    ~Impl()
    {
        if (initialised)
            Rml::Shutdown();
    }

    void Follow(Core::PixelSize pixels, float displayScale)
    {
        const float ratio = DpRatio(pixels, displayScale);
        if (pixels == size && ratio == dpRatio)
            return;
        size = pixels;
        dpRatio = ratio;
        context->SetDimensions(Rml::Vector2i(pixels.width, pixels.height));
        context->SetDensityIndependentPixelRatio(ratio);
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
    impl->dpRatio = DpRatio(impl->size, window.DisplayScale());
    impl->context->SetDensityIndependentPixelRatio(impl->dpRatio);

    const std::filesystem::path fonts = assets / "fonts";
    // Alegreya Sans for the numbers and the lines (Medium is the regular weight), Alegreya for the titles.
    const bool medium =
        Rml::LoadFontFace((fonts / "AlegreyaSans-Medium.ttf").string(), false, Rml::Style::FontWeight::Normal);
    const bool bold =
        Rml::LoadFontFace((fonts / "AlegreyaSans-Bold.ttf").string(), false, Rml::Style::FontWeight::Bold);
    const bool serif = Rml::LoadFontFace((fonts / "Alegreya[wght].ttf").string());
    // Liberation Sans (Arial's metrics) for the classic tooltip, which matches the original's 12 px Arial.
    const bool arial =
        Rml::LoadFontFace((fonts / "LiberationSans-Regular.ttf").string(), false, Rml::Style::FontWeight::Normal) &&
        Rml::LoadFontFace((fonts / "LiberationSans-Bold.ttf").string(), false, Rml::Style::FontWeight::Bold);
    log.Info("RmlUi spike: fonts medium {}, bold {}, serif {}, arial {}", medium, bold, serif, arial);

    const std::vector<std::string> wanted = Split(value);
    for (const DocumentKind& kind : DocumentOrder)
    {
        if (!Wants(wanted, kind.switchOf))
            continue;
        const std::string path = (assets / "rml" / (std::string(kind.name) + ".rml")).string();
        Rml::ElementDocument* document = impl->context->LoadDocument(path);
        if (document == nullptr)
        {
            log.Error("RmlUi spike: cannot load {}", path);
            continue;
        }
        // Shown by Draw, when the client is on the document's screen.
        document->Hide();
        impl->documents.push_back(
            Impl::Shown{.document = document, .name = kind.name, .screen = kind.screen, .visible = false});
        log.Info("RmlUi spike: loaded {}", path);
    }
    log.Info("RmlUi spike: {}x{}, display scale {}, 1 dp = {} px", impl->size.width, impl->size.height,
             static_cast<double>(window.DisplayScale()), static_cast<double>(impl->dpRatio));
    return std::unique_ptr<RmlSpike>(new RmlSpike(std::move(impl)));
}

void RmlSpike::Draw(Screen screen)
{
    Impl& spike = *m_impl;
    spike.Follow(spike.window.PixelSize(), spike.window.DisplayScale());
    for (Impl::Shown& entry : spike.documents)
    {
        const bool wanted = entry.screen == screen;
        if (wanted == entry.visible)
            continue;
        entry.visible = wanted;
        if (wanted)
        {
            entry.document->Show();
            // The capture's evidence that the screen's documents drew (its log keeps the RmlUi lines).
            spike.log.Info("RmlUi spike: shows {}", entry.name);
        }
        else
            entry.document->Hide();
    }
    // Nothing to draw (the loading, a login without its windows yet): no cost, and the stats count only drawn frames.
    if (screen == Screen::None)
        return;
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
        const RmlGlRenderer::DrawCounts counts = spike.renderer.TakeDrawCounts();
        spike.log.Info("RmlUi spike: {} frames, update {:.3f} ms and render {:.3f} ms per frame (CPU side), "
                       "{:.1f} RenderGeometry calls and {:.0f} vertices per frame",
                       spike.frames, spike.updateSeconds * 1000.0 / StatsEvery,
                       spike.renderSeconds * 1000.0 / StatsEvery,
                       static_cast<double>(counts.calls) / StatsEvery,
                       static_cast<double>(counts.vertices) / StatsEvery);
        spike.updateSeconds = 0.0;
        spike.renderSeconds = 0.0;
    }
}
} // namespace Client::App::Spike
