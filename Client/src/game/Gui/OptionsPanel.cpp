#include "Gui/OptionsPanel.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Gui/Languages.h"
#include "Gui/ModernGraphics.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Kernel/LoopTiming.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Render/InterfaceScale.h"
#include "Render/RenderScale.h"
#include "Render/ScreenLayout.h"
#include "Ui/BarDragons.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
using OptionKind = OptionsEvent::Kind;

constexpr std::string_view TabAction = "tab";
constexpr std::string_view DropdownAction = "dropdown";
constexpr std::string_view ScrollAction = "scroll";
constexpr std::string_view SetAction = "set";
constexpr std::string_view AcceptAction = "accept";
constexpr std::string_view CancelAction = "cancel";
constexpr std::string_view TabField = "tab";
constexpr std::string_view DropdownField = "dropdown";
constexpr std::string_view ResolutionField = "resolution";
constexpr std::string_view ResolutionsFirstField = "resolutionsFirst";
constexpr std::string_view ResolutionsShownField = "resolutionsShown";
constexpr std::string_view RestartNeededField = "restartNeeded";

constexpr std::string_view Video = "Video";
constexpr std::string_view Audio = "Audio";
constexpr std::string_view Interface = "Interface";
constexpr std::string_view Experimental = "Experimental";

// The interface size moves in steps of this many percent.
constexpr int InterfaceSizeStep = 5;
constexpr int TabCount = static_cast<int>(OptionsTab::Experimental) + 1;
constexpr int LastDisplayMode = static_cast<int>(Platform::DisplayMode::Fullscreen);
constexpr int LastBarDragons = static_cast<int>(Ui::BarDragons::Hidden);
constexpr int LastLanguage = static_cast<int>(Languages.size()) - 1;
// [Video] BarDragons as the config reads it, in Ui::BarDragons' order.
constexpr std::array<std::string_view, 3> BarDragonsNames{"auto", "shown", "hidden"};

// How a set() value becomes the field's.
enum class Rule : std::uint8_t
{
    // Shown and never set by a document: the panel keeps it.
    ReadOnly,
    Toggle,
    // Clamped to low..high.
    Slider,
    // A slider that snaps to the nearest InterfaceSizeStep.
    Steps,
    // 0 (no cap), or a slider from low to high.
    Cap,
    // One of low..high; any other is refused.
    Choice,
    // One of the sizes; any other is refused.
    Size,
};

// What accept() compares and where the changes go.
struct Change
{
    const OptionsView& start;
    const OptionsView& view;
    std::span<const Platform::Resolution> sizes;
    OptionsTarget& target;
    OptionsOutcome& outcome;
    // Set when the window refused the screen.
    bool& screenRefused;
};

using Effect = void (*)(const Change&);

// Which fields reach the game through one call. Compared by tag, not by function address: the linker may merge
// identical functions.
enum class Reach : std::uint8_t
{
    Own,
    Screen,
    SceneScale,
    ModernGraphics,
};

void Save(const Change& change, std::string_view section, std::string_view key, std::string_view value)
{
    change.outcome.saved.push_back({std::string(section), std::string(key), std::string(value)});
}

void Save(const Change& change, std::string_view section, std::string_view key, int value)
{
    Save(change, section, key, std::to_string(value));
}

int Flag(bool on)
{
    return on ? 1 : 0;
}

Platform::Resolution SizeAt(std::span<const Platform::Resolution> sizes, int index)
{
    return sizes[static_cast<std::size_t>(index)];
}

void SaveResolution(const Change& change)
{
    const Platform::Resolution size = SizeAt(change.sizes, change.view.resolution);
    Save(change, Video, "Width", size.width);
    Save(change, Video, "Height", size.height);
}

void SaveDisplayMode(const Change& change)
{
    Save(change, Video, "DisplayMode",
         Platform::DisplayModeName(static_cast<Platform::DisplayMode>(change.view.displayMode)));
}

void SaveInterfaceSize(const Change& change)
{
    Save(change, Video, "InterfaceScale", change.view.interfaceSize);
}

void SaveVSync(const Change& change)
{
    Save(change, Video, "VSync", change.view.vsync ? "on" : "off");
}

void SaveFpsLimit(const Change& change)
{
    Save(change, Video, "MaxFps", change.view.fpsLimit);
}

void SaveRenderScale(const Change& change)
{
    Save(change, Video, "RenderScale", change.view.renderScale);
}

void SaveSharpness(const Change& change)
{
    Save(change, Video, "Sharpness", change.view.sharpness);
}

void SaveItemGlow(const Change& change)
{
    Save(change, Video, "ItemGlow", change.view.itemGlow);
}

void SaveVolume(const Change& change)
{
    Save(change, Audio, "Volume", change.view.volume);
}

void SaveSounds(const Change& change)
{
    Save(change, Audio, "SoundOnOff", Flag(change.view.sounds));
}

void SaveMusic(const Change& change)
{
    Save(change, Audio, "MusicOnOff", Flag(change.view.music));
}

void SaveBarDragons(const Change& change)
{
    Save(change, Video, "BarDragons", BarDragonsNames[static_cast<std::size_t>(change.view.barDragons)]);
}

void SaveLanguage(const Change& change)
{
    Save(change, Interface, "Language", Languages[static_cast<std::size_t>(change.view.language)].code);
}

// The size and the display mode go to the window together; one it refuses changes nothing. One it takes as it was
// (borderless at another size) leaves nothing to keep or to give back: no question, and its keys are saved at once.
void ApplyScreen(const Change& change)
{
    const Platform::Resolution after = SizeAt(change.sizes, change.view.resolution);
    const ScreenAnswer answer = change.target.SetScreen(after, change.view.displayMode);
    change.screenRefused = answer == ScreenAnswer::Refused;
    if (answer != ScreenAnswer::Changed)
        return;
    change.outcome.screen = ScreenChange{.before = SizeAt(change.sizes, change.start.resolution),
                                         .after = after,
                                         .beforeMode = change.start.displayMode,
                                         .afterMode = change.view.displayMode,
                                         .saved = {}};
}

void ApplyInterfaceSize(const Change& change)
{
    change.target.SetInterfaceSize(change.view.interfaceSize);
}

void ApplyVSync(const Change& change)
{
    change.target.SetVSync(change.view.vsync);
}

void ApplyFpsLimit(const Change& change)
{
    change.target.SetFpsLimit(change.view.fpsLimit);
}

void ApplySceneScale(const Change& change)
{
    change.target.SetSceneScale(change.view.renderScale, change.view.sharpness);
}

void ApplyItemGlow(const Change& change)
{
    change.target.ApplyOption({.kind = OptionKind::GlowDetail, .value = change.view.itemGlow});
}

void ApplyVolume(const Change& change)
{
    change.target.ApplyOption({.kind = OptionKind::Volume, .value = change.view.volume});
}

// Muted or heard again at once; turned on when the audio started without them, they wait for the next start.
void ApplySounds(const Change& change)
{
    if (!change.target.SetSounds(change.view.sounds))
        change.outcome.restartNeeded = true;
}

void ApplyMusic(const Change& change)
{
    if (!change.target.SetMusic(change.view.music))
        change.outcome.restartNeeded = true;
}

// The server keeps the next three (C1 F3 30): the scenes send them when the old dialog did, and the config has none.
void ApplyNoticeSound(const Change& change)
{
    change.target.ApplyOption({.kind = OptionKind::NoticeSound, .value = Flag(change.view.noticeSound)});
}

void ApplyAutoAttack(const Change& change)
{
    change.target.ApplyOption({.kind = OptionKind::AutoAttack, .value = Flag(change.view.autoAttack)});
}

void ApplyHelpBar(const Change& change)
{
    change.target.ApplyOption({.kind = OptionKind::SlidesOn, .value = Flag(change.view.helpBar)});
}

void ApplyBarDragons(const Change& change)
{
    change.target.SetBarDragons(static_cast<Ui::BarDragons>(change.view.barDragons));
}

void ApplyLanguage(const Change& change)
{
    change.target.SetLanguage(change.view.language);
}

// Turned on over a renderer that cannot draw them, they wait for the next start, which opens one that can.
void ApplyModernGraphics(const Change& change)
{
    if (!change.target.SetModernGraphics(ModernGraphicsOf(change.view)))
        change.outcome.restartNeeded = true;
}

using Member = std::variant<int OptionsView::*, bool OptionsView::*, std::string OptionsView::*,
                            std::vector<std::string> OptionsView::*>;

struct Field
{
    std::string_view name;
    Member member;
    Rule rule = Rule::ReadOnly;
    int low = 0;
    int high = 0;
    // Its config keys; none for the options the server keeps.
    Effect save = nullptr;
    Effect apply = nullptr;
    // Rows that share a reach send it once (the screen, the 3D's scale, the experimental graphics).
    Reach reach = Reach::Own;
    // Its [Experimental] key, 0 or 1, in place of save.
    std::string_view experimentalKey = {};
};

constexpr Field ExperimentalRow(std::string_view name, bool OptionsView::*member, std::string_view key)
{
    return {.name = name,
            .member = member,
            .rule = Rule::Toggle,
            .apply = ApplyModernGraphics,
            .reach = Reach::ModernGraphics,
            .experimentalKey = key};
}

// OptionsView's fields in its order, which is the model's.
constexpr std::array<Field, 35> Fields{{
    {.name = TabField, .member = &OptionsView::tab},
    {.name = DropdownField, .member = &OptionsView::dropdown},
    {.name = ResolutionField,
     .member = &OptionsView::resolution,
     .rule = Rule::Size,
     .save = SaveResolution,
     .apply = ApplyScreen,
     .reach = Reach::Screen},
    {.name = "resolutions", .member = &OptionsView::resolutions},
    {.name = ResolutionsFirstField, .member = &OptionsView::resolutionsFirst},
    {.name = ResolutionsShownField, .member = &OptionsView::resolutionsShown},
    {.name = "displayMode",
     .member = &OptionsView::displayMode,
     .rule = Rule::Choice,
     .high = LastDisplayMode,
     .save = SaveDisplayMode,
     .apply = ApplyScreen,
     .reach = Reach::Screen},
    {.name = "interfaceSize",
     .member = &OptionsView::interfaceSize,
     .rule = Rule::Steps,
     .low = Render::MinInterfaceScalePercent,
     .high = Render::MaxInterfaceScalePercent,
     .save = SaveInterfaceSize,
     .apply = ApplyInterfaceSize},
    {.name = "screen", .member = &OptionsView::screen},
    {.name = "interfaceSizeTop", .member = &OptionsView::interfaceSizeTop},
    {.name = "vsync", .member = &OptionsView::vsync, .rule = Rule::Toggle, .save = SaveVSync, .apply = ApplyVSync},
    {.name = "fpsLimit",
     .member = &OptionsView::fpsLimit,
     .rule = Rule::Cap,
     .low = Kernel::MinFpsLimit,
     .high = Kernel::MaxFpsLimit,
     .save = SaveFpsLimit,
     .apply = ApplyFpsLimit},
    {.name = "renderScale",
     .member = &OptionsView::renderScale,
     .rule = Rule::Slider,
     .low = Render::MinRenderScalePercent,
     .high = Render::MaxRenderScalePercent,
     .save = SaveRenderScale,
     .apply = ApplySceneScale,
     .reach = Reach::SceneScale},
    {.name = "sharpness",
     .member = &OptionsView::sharpness,
     .rule = Rule::Slider,
     .low = Render::MinSharpnessPercent,
     .high = Render::MaxSharpnessPercent,
     .save = SaveSharpness,
     .apply = ApplySceneScale,
     .reach = Reach::SceneScale},
    {.name = "itemGlow",
     .member = &OptionsView::itemGlow,
     .rule = Rule::Slider,
     .high = GlowMax,
     .save = SaveItemGlow,
     .apply = ApplyItemGlow},
    {.name = "volume",
     .member = &OptionsView::volume,
     .rule = Rule::Slider,
     .high = VolumeMax,
     .save = SaveVolume,
     .apply = ApplyVolume},
    {.name = "sounds", .member = &OptionsView::sounds, .rule = Rule::Toggle, .save = SaveSounds, .apply = ApplySounds},
    {.name = "music", .member = &OptionsView::music, .rule = Rule::Toggle, .save = SaveMusic, .apply = ApplyMusic},
    {.name = "noticeSound", .member = &OptionsView::noticeSound, .rule = Rule::Toggle, .apply = ApplyNoticeSound},
    {.name = "autoAttack", .member = &OptionsView::autoAttack, .rule = Rule::Toggle, .apply = ApplyAutoAttack},
    {.name = "helpBar", .member = &OptionsView::helpBar, .rule = Rule::Toggle, .apply = ApplyHelpBar},
    {.name = "barDragons",
     .member = &OptionsView::barDragons,
     .rule = Rule::Choice,
     .high = LastBarDragons,
     .save = SaveBarDragons,
     .apply = ApplyBarDragons},
    {.name = "language",
     .member = &OptionsView::language,
     .rule = Rule::Choice,
     .high = LastLanguage,
     .save = SaveLanguage,
     .apply = ApplyLanguage},
    {.name = "languages", .member = &OptionsView::languages},
    ExperimentalRow("modernGraphics", &OptionsView::modernGraphics, "ModernGraphics"),
    ExperimentalRow("smoothEdges", &OptionsView::smoothEdges, "SmoothEdges"),
    ExperimentalRow("sharpTextures", &OptionsView::sharpTextures, "SharpTextures"),
    ExperimentalRow("lightGlow", &OptionsView::lightGlow, "LightGlow"),
    ExperimentalRow("realShadows", &OptionsView::realShadows, "RealShadows"),
    ExperimentalRow("detailedLight", &OptionsView::detailedLight, "DetailedLight"),
    ExperimentalRow("contactShadows", &OptionsView::contactShadows, "ContactShadows"),
    ExperimentalRow("softEffects", &OptionsView::softEffects, "SoftEffects"),
    ExperimentalRow("mapColors", &OptionsView::mapColors, "MapColors"),
    {.name = "modernGraphicsReady", .member = &OptionsView::modernGraphicsReady},
    {.name = RestartNeededField, .member = &OptionsView::restartNeeded},
}};

static_assert(std::ranges::all_of(Fields, [](const Field& field)
                                  { return field.rule == Rule::ReadOnly || field.apply != nullptr; }),
              "a field a document may set reaches the game");

const Field* SettableField(std::string_view name)
{
    const auto field = std::ranges::find(Fields, name, &Field::name);
    return field != Fields.end() && field->rule != Rule::ReadOnly ? &*field : nullptr;
}

// Whether a field a document may set holds another value in `view` than in `start`.
bool Differs(const Field& field, const OptionsView& start, const OptionsView& view)
{
    return field.rule != Rule::ReadOnly &&
           std::visit([&](auto member) { return start.*member != view.*member; }, field.member);
}

// The field shows its value in `start` again, and the documents read it.
void ShowTheStart(const Field& field, const OptionsView& start, OptionsView& view, Gui::GuiModel& model)
{
    std::visit([&](auto member) { view.*member = start.*member; }, field.member);
    model.Changed(field.name);
}

// Each changed row reaches the game once, in the table's order.
void ApplyChanged(const Change& change)
{
    std::vector<Reach> applied;
    for (const Field& field : Fields)
    {
        if (!Differs(field, change.start, change.view))
            continue;
        if (field.reach != Reach::Own && std::ranges::find(applied, field.reach) != applied.end())
            continue;
        field.apply(change);
        applied.push_back(field.reach);
    }
}

// Kept, a screen is saved whole, its size and its mode together whichever row changed: the next start opens what the
// player kept, and not a size the panel showed for another mode.
void HoldTheScreen(ScreenChange& screen)
{
    screen.saved = {{std::string(Video), "Width", std::to_string(screen.after.width)},
                    {std::string(Video), "Height", std::to_string(screen.after.height)},
                    {std::string(Video), "DisplayMode",
                     std::string(Platform::DisplayModeName(static_cast<Platform::DisplayMode>(screen.afterMode)))}};
}

// The screen the window took now keeps its keys until the player keeps it. One it refused no longer differs
// (OptionsPanel::DropTheRefusedScreen): the config keeps the screen the window has. One it took as it was saves its
// rows at once.
void SaveChanged(const Change& change)
{
    std::optional<ScreenChange>& screen = change.outcome.screen;
    for (const Field& field : Fields)
    {
        if (!Differs(field, change.start, change.view))
            continue;
        if (!field.experimentalKey.empty())
            Save(change, Experimental, field.experimentalKey,
                 Flag(change.view.*std::get<bool OptionsView::*>(field.member)));
        if (field.save == nullptr)
            continue;
        if (field.reach != Reach::Screen || !screen.has_value())
            field.save(change);
    }
    if (screen.has_value())
        HoldTheScreen(*screen);
}

// What the panel changed that the audio or the renderer cannot take now waits for the next start, as accept() would
// find.
bool SomethingWaits(const OptionsView& start, const OptionsView& view, const OptionsTarget& target)
{
    return (view.sounds != start.sounds && !target.TakesSoundsNow(view.sounds)) ||
           (view.music != start.music && !target.TakesMusicNow(view.music)) ||
           (view.modernGraphics != start.modernGraphics && !target.TakesModernGraphicsNow(view.modernGraphics));
}

std::optional<int> Within(int value, int low, int high)
{
    return value >= low && value <= high ? std::optional<int>(value) : std::nullopt;
}

int NearestStep(int percent)
{
    return (percent + InterfaceSizeStep / 2) / InterfaceSizeStep * InterfaceSizeStep;
}

// The value a whole number gives the field, or nothing when it is not one of the field's choices.
std::optional<int> Fitted(const Field& field, int value, std::size_t sizes)
{
    switch (field.rule)
    {
    case Rule::Slider:
        return std::clamp(value, field.low, field.high);
    case Rule::Steps:
        return NearestStep(std::clamp(value, field.low, field.high));
    case Rule::Cap:
        return value <= 0 ? 0 : std::clamp(value, field.low, field.high);
    case Rule::Choice:
        return Within(value, field.low, field.high);
    case Rule::Size:
        return Within(value, 0, static_cast<int>(sizes) - 1);
    case Rule::ReadOnly:
    case Rule::Toggle:
        break;
    }
    return std::nullopt;
}

// Gives the field a document's value, fitted to its range: whether that changed it, or why the value is refused.
Core::Expected<bool, std::string> Assign(OptionsView& view, const Field& field, const Gui::GuiValue& value,
                                         std::size_t sizes)
{
    if (field.rule == Rule::Toggle)
    {
        const bool* on = std::get_if<bool>(&value);
        if (on == nullptr)
            return Core::Unexpected<std::string>("takes true or false");
        return std::exchange(view.*std::get<bool OptionsView::*>(field.member), *on) != *on;
    }
    const int* number = std::get_if<int>(&value);
    if (number == nullptr)
        return Core::Unexpected<std::string>("takes a whole number");
    const std::optional<int> fitted = Fitted(field, *number, sizes);
    if (!fitted)
        return Core::Unexpected<std::string>("is not one of its choices");
    return std::exchange(view.*std::get<int OptionsView::*>(field.member), *fitted) != *fitted;
}

std::string Describe(const Gui::GuiValue& value)
{
    return std::visit([](const auto& held) { return std::format("{}", held); }, value);
}

int LastFirstResolution(std::size_t sizes, int shown)
{
    return std::max(0, static_cast<int>(sizes) - shown);
}

// The first resolution a list of `shown` rows shows so that the chosen one is among them, the list moved as little as
// can be.
int FirstShowing(int chosen, std::size_t sizes, int shown)
{
    return std::clamp(chosen - (shown - 1), 0, LastFirstResolution(sizes, shown));
}

// The rows a document's list has room for, or nothing when the value is not a whole number above 0.
std::optional<int> RowCount(const Gui::GuiValue& value)
{
    const int* rows = std::get_if<int>(&value);
    return rows != nullptr && *rows > 0 ? std::optional<int>(*rows) : std::nullopt;
}

// Rows to scroll, or nothing when the value is not a finite number.
std::optional<float> RowsOf(const Gui::GuiValue& value)
{
    if (const int* whole = std::get_if<int>(&value))
        return static_cast<float>(*whole);
    const float* part = std::get_if<float>(&value);
    return part != nullptr && std::isfinite(*part) ? std::optional<float>(*part) : std::nullopt;
}

std::vector<std::string> SizeNames(std::span<const Platform::Resolution> sizes)
{
    std::vector<std::string> names;
    names.reserve(sizes.size());
    for (const Platform::Resolution size : sizes)
    {
        names.push_back(ResolutionName(size));
    }
    return names;
}
} // namespace

std::string ResolutionName(Platform::Resolution size)
{
    return std::format("{} x {}", size.width, size.height);
}

int InterfaceSizeTop(int width, int height)
{
    const Core::PixelSize screen{.width = width, .height = height};
    int percent = Render::MinInterfaceScalePercent;
    for (; percent < Render::MaxInterfaceScalePercent; percent += InterfaceSizeStep)
    {
        const Render::ScreenLayout layout = Render::ScreenLayout::For(screen, percent);
        if (layout.HudScale() >= layout.FitScale())
            break;
    }
    return percent;
}

OptionsPanel::OptionsPanel(Gui::GuiModel& model, const OptionsView& start, const OptionsView& shown,
                           std::span<const Platform::Resolution> sizes, Core::PixelSize screen, OptionsTarget& target,
                           Core::Log& log)
    : m_model(model), m_start(start), m_view(shown), m_sizes(sizes.begin(), sizes.end()), m_target(target), m_log(log)
{
    m_view.resolutions = SizeNames(sizes);
    // Until a document opens the list with its rows, it shows them all.
    m_view.resolutionsFirst = 0;
    m_view.resolutionsShown = static_cast<int>(m_sizes.size());
    m_view.screen = ResolutionName({.width = screen.width, .height = screen.height});
    m_view.interfaceSizeTop = InterfaceSizeTop(screen.width, screen.height);
    m_view.languages.clear();
    for (const Language& language : Languages)
        m_view.languages.emplace_back(language.name);
    m_view.modernGraphicsReady = m_target.TakesModernGraphicsNow(true);
    m_view.restartNeeded = SomethingWaits(m_start, m_view, m_target);
    for (const Field& field : Fields)
    {
        std::visit([&](auto member) { m_model.Bind(std::string(field.name), &(m_view.*member)); }, field.member);
    }
    for (const ActionContract& action : OptionsActions)
    {
        m_model.Action(std::string(action.name));
    }
}

OptionsOutcome OptionsPanel::Step()
{
    OptionsOutcome outcome;
    for (const Gui::GuiAction& action : m_model.TakeActions())
    {
        // What follows an action that closed the panel is dropped: a cancel() must not be undone by an accept().
        if (outcome.closed)
            break;
        Take(action, outcome);
    }
    return outcome;
}

const OptionsView& OptionsPanel::View() const
{
    return m_view;
}

bool OptionsPanel::CloseList()
{
    const bool open = !m_view.dropdown.empty();
    CloseDropdown();
    return open;
}

void OptionsPanel::Take(const Gui::GuiAction& action, OptionsOutcome& outcome)
{
    const std::size_t count = action.arguments.size();
    if (action.name == AcceptAction && count == 0)
        Accept(outcome);
    else if (action.name == CancelAction && count == 0)
        Cancel(outcome);
    else if (action.name == TabAction && count == 1)
        ShowTab(action.arguments[0]);
    else if (action.name == DropdownAction && (count == 1 || count == 2))
        ShowDropdown(action.arguments[0], count == 2 ? &action.arguments[1] : nullptr);
    else if (action.name == ScrollAction && count == 1)
        Scroll(action.arguments[0]);
    else if (action.name == SetAction && count == 2)
        Set(action.arguments[0], action.arguments[1]);
    else
        m_log.Warning("{}: {} with {} arguments is none of its actions", m_model.Name(), action.name, count);
}

void OptionsPanel::ShowTab(const Gui::GuiValue& value)
{
    CloseDropdown();
    const int* tab = std::get_if<int>(&value);
    if (tab == nullptr || !Within(*tab, 0, TabCount - 1))
    {
        m_log.Warning("{}: tab({}) is none of its {} tabs", m_model.Name(), Describe(value), TabCount);
        return;
    }
    if (std::exchange(m_view.tab, *tab) != *tab)
        m_model.Changed(TabField);
}

void OptionsPanel::ShowDropdown(const Gui::GuiValue& value, const Gui::GuiValue* rows)
{
    const std::string* field = std::get_if<std::string>(&value);
    if (field == nullptr || (!field->empty() && SettableField(*field) == nullptr))
    {
        m_log.Warning("{}: dropdown({}) names no field a document may set", m_model.Name(), Describe(value));
        return;
    }
    if (std::exchange(m_view.dropdown, *field) != *field)
        m_model.Changed(DropdownField);
    if (*field == ResolutionField)
        ShowResolutions(rows);
}

void OptionsPanel::ShowResolutions(const Gui::GuiValue* rows)
{
    const auto all = static_cast<int>(m_sizes.size());
    const std::optional<int> given = rows != nullptr ? RowCount(*rows) : all;
    if (!given)
    {
        m_log.Warning("{}: dropdown({}, {}) takes a whole number of rows above 0: the list shows every resolution",
                      m_model.Name(), ResolutionField, Describe(*rows));
    }
    const int shown = given.value_or(all);
    if (std::exchange(m_view.resolutionsShown, shown) != shown)
        m_model.Changed(ResolutionsShownField);
    m_scrolled = 0.0f;
    ShowResolutionsFrom(FirstShowing(m_view.resolution, m_sizes.size(), shown));
}

void OptionsPanel::CloseDropdown()
{
    if (!m_view.dropdown.empty())
    {
        m_view.dropdown.clear();
        m_model.Changed(DropdownField);
    }
}

void OptionsPanel::Scroll(const Gui::GuiValue& rows)
{
    const std::optional<float> moved = RowsOf(rows);
    if (!moved)
    {
        m_log.Warning("{}: scroll({}) takes a number of rows", m_model.Name(), Describe(rows));
        return;
    }
    // Held within the list, so that it stays a whole number of rows an int can take.
    const auto limit = static_cast<float>(m_sizes.size());
    m_scrolled = std::clamp(m_scrolled + *moved, -limit, limit);
    const auto whole = static_cast<int>(m_scrolled);
    m_scrolled -= static_cast<float>(whole);
    ShowResolutionsFrom(m_view.resolutionsFirst + whole);
}

void OptionsPanel::ShowResolutionsFrom(int first)
{
    const int last = LastFirstResolution(m_sizes.size(), m_view.resolutionsShown);
    const int fitted = std::clamp(first, 0, last);
    // A wheel pushed past either end keeps none of it, or the first move back would only undo that.
    if (fitted == last)
        m_scrolled = std::min(m_scrolled, 0.0f);
    if (fitted == 0)
        m_scrolled = std::max(m_scrolled, 0.0f);
    if (std::exchange(m_view.resolutionsFirst, fitted) != fitted)
        m_model.Changed(ResolutionsFirstField);
}

void OptionsPanel::Set(const Gui::GuiValue& name, const Gui::GuiValue& value)
{
    CloseDropdown();
    const std::string* fieldName = std::get_if<std::string>(&name);
    const Field* field = fieldName != nullptr ? SettableField(*fieldName) : nullptr;
    if (field == nullptr)
    {
        m_log.Warning("{}: set({}, ...) names no field a document may set", m_model.Name(), Describe(name));
        return;
    }
    const Core::Expected<bool, std::string> changed = Assign(m_view, *field, value, m_sizes.size());
    if (!changed.HasValue())
    {
        m_log.Warning("{}: set({}, {}) is ignored: {} {}", m_model.Name(), field->name, Describe(value), field->name,
                      changed.Error());
        return;
    }
    if (changed.Value())
        m_model.Changed(field->name);
    ShowRestart();
}

// Each row that differs from the start reaches the game and is saved; what is applied then becomes the start, so a
// second accept() before the panel goes finds nothing new.
void OptionsPanel::Accept(OptionsOutcome& outcome)
{
    CloseDropdown();
    bool screenRefused = false;
    const Change change{.start = m_start,
                        .view = m_view,
                        .sizes = m_sizes,
                        .target = m_target,
                        .outcome = outcome,
                        .screenRefused = screenRefused};
    ApplyChanged(change);
    if (screenRefused)
        DropTheRefusedScreen();
    SaveChanged(change);
    m_start = m_view;
    ShowRestart();
    outcome.closed = true;
}

// The rows go back to the start so that the panel, kept for the next opening, shows what is in force; the tab stays.
void OptionsPanel::Cancel(OptionsOutcome& outcome)
{
    CloseDropdown();
    for (const Field& field : Fields)
    {
        if (Differs(field, m_start, m_view))
            ShowTheStart(field, m_start, m_view, m_model);
    }
    ShowRestart();
    outcome.closed = true;
}

// The panel shows the screen the window kept.
void OptionsPanel::DropTheRefusedScreen()
{
    for (const Field& field : Fields)
    {
        if (field.reach == Reach::Screen && Differs(field, m_start, m_view))
            ShowTheStart(field, m_start, m_view, m_model);
    }
}

// The line shows before Aceptar, for what would wait; once accepted, the log says so (OptionsPanelWindow).
void OptionsPanel::ShowRestart()
{
    const bool needed = SomethingWaits(m_start, m_view, m_target);
    if (std::exchange(m_view.restartNeeded, needed) != needed)
        m_model.Changed(RestartNeededField);
}
} // namespace Client::GameGui
