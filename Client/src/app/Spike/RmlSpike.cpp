#include "Spike/RmlSpike.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/Window.h"
#include "Render/CanvasTransform.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Spike/MuImage.h"
#include "Spike/MuText.h"
#include "Spike/RmlGlRenderer.h"
#include "Ui/SpikeSwitch.h"

#include <RmlUi/Core.h>

#include <array>
#include <chrono>
#include <cmath>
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

float F32(double value)
{
    return static_cast<float>(value);
}

// One digit of Ui::DrawNumber (0x6218f0): its left edge in reference units and its column in FontTest, in texels.
struct Digit
{
    Rml::String left;
    float u = 0.0f;
};

// An orb as 0x5a9840 draws it: the top, the height (which subtracts the v and not the pixels, like the original) and
// the texture's rect: always 48 rows (dv 0.75), from row v · 64, so the quad runs past the screen's bottom.
struct Orb
{
    Rml::String top;
    Rml::String height;
    Rml::String rect;
    bool shown = false;
};

// One of 0x621aa0's rectangles, in reference units, and its glColor.
struct RectView
{
    Rml::String left;
    Rml::String top;
    Rml::String width;
    Rml::String height;
    Rml::String color;
};

// A help box as Ui::DrawHelp (0x554340) draws it: the frame's four black lines, the background at 0.8 and the text.
struct HelpView
{
    std::vector<RectView> rects;
    Rml::String x;
    Rml::String y;
    Rml::String text;
};

// What the bar's documents bind: Ui::SpikeBar's values in the shapes the documents draw.
struct BarView
{
    bool dragons = false;
    bool experience = false;
    Rml::String experienceWidth;
    std::vector<Digit> experienceDigits;
    int agHeight = 0;
    std::vector<Digit> agDigits;
    bool poisoned = false;
    Orb life;
    Orb mana;
    bool partyOpen = false;
    bool characterOpen = false;
    bool inventoryOpen = false;
    bool commandsOpen = false;
    bool guildOpen = false;
    std::vector<Digit> cellX;
    std::vector<Digit> cellY;
    std::vector<Digit> lifeDigits;
    std::vector<Digit> manaDigits;
    std::vector<Digit> quickDigits;
    // The helps of each layer that has them.
    std::vector<HelpView> helpsMiddle;
    std::vector<HelpView> helpsOver;
    std::vector<HelpView> helpsButtons;
};

// A float as the documents read it, every bit kept: RmlUi's own conversion prints three decimals, which moves the
// digits and the orbs a fraction of a unit away from the ported quads.
Rml::String Exact(float value, const char* unit = "")
{
    std::array<char, 48> text{};
    std::snprintf(text.data(), text.size(), "%.9g%s", static_cast<double>(value), unit);
    return Rml::String(text.data());
}

// FontTest's digits: 16 columns of 16 texels.
constexpr float DigitColumn = 16.0f;
// Ui::DrawNumber's advance, w · 0.7 as float.
constexpr float DigitAdvance = 0.7f;

// Ui::DrawNumber's places: the number centered on x (len · w · 0.5 to the left), each digit w · 0.7 after the last.
void AppendDigits(std::vector<Digit>& digits, float x, int number, float width)
{
    const std::string text = std::to_string(number);
    float at = F32(static_cast<double>(x) - static_cast<double>(text.size()) * static_cast<double>(width) * 0.5);
    const float advance = F32(static_cast<double>(width) * static_cast<double>(DigitAdvance));
    for (const char digit : text)
    {
        digits.push_back(Digit{.left = Exact(at, "dp"), .u = static_cast<float>(digit - '0') * DigitColumn});
        at = F32(static_cast<double>(advance) + static_cast<double>(at));
    }
}

std::vector<Digit> DigitsOf(float x, int number, float width)
{
    std::vector<Digit> digits;
    AppendDigits(digits, x, number, width);
    return digits;
}

// 0x5a9840's orb for `missing` (0 full, 1 empty): 48 rows of the 64 texture from missing · 48 · 64 / 64 down.
Orb OrbOf(float missing)
{
    if (std::isnan(missing))
        return Orb{};
    const double pixels = static_cast<double>(missing) * 48.0;
    const float v = F32(pixels * 0.015625);
    return Orb{.top = Exact(F32(pixels + 432.0), "dp"),
               .height = Exact(F32(48.0 - static_cast<double>(v)), "dp"),
               .rect = "0 " + Exact(v * 64.0f) + " 53 48",
               .shown = true};
}

// Ui::DrawHelp's numbers for a help at (x, y): the text measured in pixels and brought to reference units by the
// canvas's ratios, the frame 3 above and 2 left of the text, as the original's float math stores them.
HelpView HelpOf(const Ui::SpikeHelp& help, const SpikeText& text, Core::PixelSize area)
{
    const Render::Text::TextExtent extent = text.Measure(Render::Text::FontKind::Normal, help.text);
    const double textWidth = static_cast<double>(extent.width) / static_cast<double>(Render::RatioX(area));
    const double textHeight = static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(area));
    const auto fx = static_cast<float>(help.x);
    const auto fy = static_cast<float>(help.y);
    const float top = F32(static_cast<double>(fy) - 3.0);
    const float left = F32(static_cast<double>(fx) - 2.0);
    const float frameWidth = F32(textWidth + 4.0);
    const float frameHeight = F32(textHeight + 4.0);
    const auto rect = [](float x, float y, float width, float height, const char* color)
    { return RectView{Exact(x, "dp"), Exact(y, "dp"), Exact(width, "dp"), Exact(height, "dp"), color}; };
    HelpView view;
    view.rects = {rect(left, top, frameWidth, 1.0f, "0 0 0 1"), rect(left, top, 1.0f, frameHeight, "0 0 0 1"),
                  rect(F32(textWidth + static_cast<double>(left) + 3.0), top, 1.0f, frameHeight, "0 0 0 1"),
                  rect(left, F32(textHeight + static_cast<double>(top) + 3.0), frameWidth, 1.0f, "0 0 0 1"),
                  rect(F32(static_cast<double>(fx) - 1.0), F32(static_cast<double>(fy) - 2.0), F32(textWidth + 2.0),
                       F32(textHeight + 2.0), "0 0 0 0.8")};
    view.x = std::to_string(help.x) + "dp";
    view.y = std::to_string(help.y) + "dp";
    view.text = help.text;
    return view;
}

BarView ViewOf(const Ui::SpikeBar& bar, const SpikeText& text, Core::PixelSize area)
{
    BarView view;
    view.dragons = bar.dragons;
    view.experience = bar.experience;
    view.experienceWidth = Exact(bar.experienceWidth, "dp");
    if (bar.experience)
        view.experienceDigits = DigitsOf(425.0f, bar.experienceDigit, 9.0f);
    view.agHeight = bar.agHeight;
    view.agDigits = DigitsOf(571.0f, bar.ag, 9.0f);
    view.poisoned = bar.poisoned;
    view.life = OrbOf(bar.missingLife);
    view.mana = OrbOf(bar.missingMana);
    view.partyOpen = bar.partyOpen;
    view.characterOpen = bar.characterOpen;
    view.inventoryOpen = bar.inventoryOpen;
    view.commandsOpen = bar.commandsOpen;
    view.guildOpen = bar.guildOpen;
    view.cellX = DigitsOf(24.0f, bar.cellX, 8.0f);
    view.cellY = DigitsOf(48.0f, bar.cellY, 8.0f);
    view.lifeDigits = DigitsOf(100.0f, bar.life, 9.0f);
    view.manaDigits = DigitsOf(540.0f, bar.mana, 9.0f);
    for (int slot = 0; slot < 3; ++slot)
    {
        if (bar.quickSlots[slot] > 0)
            AppendDigits(view.quickDigits, F32(static_cast<double>(slot) * 31.0 + 226.0), bar.quickSlots[slot], 9.0f);
    }
    for (const Ui::SpikeHelp& help : bar.helps)
    {
        std::vector<HelpView>* helps = help.layer == Ui::SpikeBarMiddle
                                           ? &view.helpsMiddle
                                           : (help.layer == Ui::SpikeBarOver ? &view.helpsOver : &view.helpsButtons);
        helps->push_back(HelpOf(help, text, area));
    }
    return view;
}

// The bar's layers, in drawing order: layer n draws at marker n (Ui::SpikeBarUnder, Middle, Over, Buttons, Numbers).
constexpr std::array<std::string_view, 5> BarLayers{"bar-under", "bar-middle", "bar-over", "bar-buttons",
                                                    "bar-numbers"};

bool Wants(std::string_view list, std::string_view name)
{
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string_view::npos)
            end = list.size();
        if (list.substr(start, end - start) == name)
            return true;
        start = end + 1;
    }
    return false;
}
} // namespace

struct RmlSpike::Impl
{
    Impl(Platform::Sdl::Window& windowOfTheGame, Render::Gl::TextureTable& textures,
         Render::Frame::RasterizerFactory fonts, Core::Log& logOfTheGame, std::filesystem::path assetsFolder)
        : window(windowOfTheGame), log(logOfTheGame), assets(std::move(assetsFolder)),
          renderer(windowOfTheGame.Gl(), textures), text(std::move(fonts), textures, logOfTheGame)
    {
        SetSpikeText(&text);
    }

    struct Layer
    {
        Rml::Context* context = nullptr;
        Rml::ElementDocument* document = nullptr;
        Rml::DataModelHandle model;
    };

    Platform::Sdl::Window& window;
    Core::Log& log;
    std::filesystem::path assets;
    SpikeSystem system;
    RmlGlRenderer renderer;
    SpikeText text;
    bool initialised = false;
    bool barWanted = false;
    // The layers are made at the first marker, in the game scene, when the slots they name are uploaded.
    bool barTried = false;
    std::array<Layer, BarLayers.size()> bar{};
    BarView view;
    Core::PixelSize size{};
    Render::CanvasTransform center{};
    int frames = 0;
    int layersDrawn = 0;
    double seconds = 0.0;

    ~Impl()
    {
        Render::Gl::SetSpriteMarkerHook({});
        SetSpikeText(nullptr);
        if (initialised)
            Rml::Shutdown();
    }

    bool MakeBar()
    {
        barTried = true;
        for (std::size_t index = 0; index < BarLayers.size(); ++index)
        {
            Layer& layer = bar[index];
            const std::string name(BarLayers[index]);
            layer.context = Rml::CreateContext(name, Rml::Vector2i(1, 1));
            if (layer.context == nullptr)
            {
                log.Error("RmlUi spike: CreateContext {} failed", name);
                return false;
            }
            Rml::DataModelConstructor model = layer.context->CreateDataModel("bar");
            if (Rml::StructHandle<Digit> digit = model.RegisterStruct<Digit>())
            {
                digit.RegisterMember("left", &Digit::left);
                digit.RegisterMember("u", &Digit::u);
            }
            model.RegisterArray<std::vector<Digit>>();
            if (Rml::StructHandle<RectView> rect = model.RegisterStruct<RectView>())
            {
                rect.RegisterMember("left", &RectView::left);
                rect.RegisterMember("top", &RectView::top);
                rect.RegisterMember("width", &RectView::width);
                rect.RegisterMember("height", &RectView::height);
                rect.RegisterMember("color", &RectView::color);
            }
            model.RegisterArray<std::vector<RectView>>();
            if (Rml::StructHandle<HelpView> help = model.RegisterStruct<HelpView>())
            {
                help.RegisterMember("rects", &HelpView::rects);
                help.RegisterMember("x", &HelpView::x);
                help.RegisterMember("y", &HelpView::y);
                help.RegisterMember("text", &HelpView::text);
            }
            model.RegisterArray<std::vector<HelpView>>();
            if (Rml::StructHandle<Orb> orb = model.RegisterStruct<Orb>())
            {
                orb.RegisterMember("top", &Orb::top);
                orb.RegisterMember("height", &Orb::height);
                orb.RegisterMember("rect", &Orb::rect);
                orb.RegisterMember("shown", &Orb::shown);
            }
            model.Bind("dragons", &view.dragons);
            model.Bind("experience", &view.experience);
            model.Bind("experience_width", &view.experienceWidth);
            model.Bind("experience_digits", &view.experienceDigits);
            model.Bind("ag_height", &view.agHeight);
            model.Bind("ag_digits", &view.agDigits);
            model.Bind("poisoned", &view.poisoned);
            model.Bind("life", &view.life);
            model.Bind("mana", &view.mana);
            model.Bind("party_open", &view.partyOpen);
            model.Bind("character_open", &view.characterOpen);
            model.Bind("inventory_open", &view.inventoryOpen);
            model.Bind("commands_open", &view.commandsOpen);
            model.Bind("guild_open", &view.guildOpen);
            model.Bind("cell_x", &view.cellX);
            model.Bind("cell_y", &view.cellY);
            model.Bind("life_digits", &view.lifeDigits);
            model.Bind("mana_digits", &view.manaDigits);
            model.Bind("quick_digits", &view.quickDigits);
            model.Bind("helps_middle", &view.helpsMiddle);
            model.Bind("helps_over", &view.helpsOver);
            model.Bind("helps_buttons", &view.helpsButtons);
            layer.model = model.GetModelHandle();
            const std::string path = (assets / "identical" / (name + ".rml")).string();
            layer.document = layer.context->LoadDocument(path);
            if (layer.document == nullptr)
            {
                log.Error("RmlUi spike: cannot load {}", path);
                return false;
            }
            layer.document->Show();
            log.Info("RmlUi spike: loaded {}", path);
        }
        return true;
    }

    // The window's size and the center canvas the bar stands on: 1 dp is one reference unit of it.
    void Follow()
    {
        const Core::PixelSize now = window.PixelSize();
        if (now == size)
            return;
        size = now;
        center = Render::ScreenLayout::For(now).Transform(Render::Canvas::Center);
        const float ratio = static_cast<float>(center.area.width) / 640.0f;
        SetMuCanvas(center);
        text.Follow(now);
        for (Layer& layer : bar)
        {
            layer.context->SetDimensions(Rml::Vector2i(now.width, now.height));
            layer.context->SetDensityIndependentPixelRatio(ratio);
            layer.document->SetProperty(Rml::PropertyId::Left,
                                        Rml::Property(static_cast<float>(center.offsetX), Rml::Unit::PX));
            layer.document->SetProperty(Rml::PropertyId::Top,
                                        Rml::Property(static_cast<float>(center.offsetY), Rml::Unit::PX));
        }
        log.Info("RmlUi spike: {}x{}, center canvas {}x{} at ({}, {}), 1 dp = {} px", now.width, now.height,
                 center.area.width, center.area.height, center.offsetX, center.offsetY, static_cast<double>(ratio));
    }

    // At SpriteBatch::Mark: the layer's document over what the 2D drew so far.
    void DrawLayer(std::uint8_t marker)
    {
        if (!barWanted || marker < 1 || marker > bar.size())
            return;
        if (!barTried && !MakeBar())
            return;
        Layer& layer = bar[marker - 1];
        if (layer.document == nullptr)
            return;
        const auto start = std::chrono::steady_clock::now();
        Follow();
        view = ViewOf(Ui::SpikeBarNow(), text, center.area);
        layer.model.DirtyAllVariables();
        layer.context->Update();
        renderer.BeginFrame(size.width, size.height);
        layer.context->Render();
        renderer.EndFrame();
        ++layersDrawn;
        seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
};

RmlSpike::RmlSpike(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

RmlSpike::~RmlSpike() = default;

std::unique_ptr<RmlSpike> RmlSpike::FromEnvironment(Platform::Sdl::Window& window, Render::Gl::TextureTable& textures,
                                                    Render::Frame::RasterizerFactory fonts,
                                                    const std::filesystem::path& assets, Core::Log& log)
{
    const char* value = std::getenv("MURET_SPIKE_RMLUI");
    if (value == nullptr)
        return nullptr;
    auto impl = std::make_unique<Impl>(window, textures, std::move(fonts), log, assets);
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
    RegisterMuImage();
    RegisterMuText();
    impl->barWanted = Wants(value, "bar");
    Impl* drawing = impl.get();
    Render::Gl::SetSpriteMarkerHook([drawing](std::uint8_t marker) { drawing->DrawLayer(marker); });
    log.Info("RmlUi spike: identical pieces '{}' (bar {})", value, impl->barWanted);
    return std::unique_ptr<RmlSpike>(new RmlSpike(std::move(impl)));
}

void RmlSpike::EndFrame()
{
    Impl& spike = *m_impl;
    constexpr int StatsEvery = 240;
    if (spike.layersDrawn == 0)
        return;
    if (++spike.frames % StatsEvery != 0)
        return;
    const RmlGlRenderer::DrawCounts counts = spike.renderer.TakeDrawCounts();
    spike.log.Info(
        "RmlUi spike: {} frames, {:.3f} ms of RmlUi (update and render, CPU side) and {:.1f} draws per frame",
        spike.frames, spike.seconds * 1000.0 / StatsEvery, static_cast<double>(counts.calls) / StatsEvery);
    spike.seconds = 0.0;
}
} // namespace Client::App::Spike
