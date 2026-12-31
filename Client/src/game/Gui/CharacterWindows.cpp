#include "Gui/CharacterWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Hud::CharacterView;

// The places the game asks about: the window's corner and size, the stat buttons and the close button.
constexpr std::string_view WindowZone = "personaje";
constexpr std::string_view PointZone = "punto";
constexpr std::string_view CloseZone = "cerrar";
constexpr std::array<std::string_view, 3> CharacterZones{WindowZone, PointZone, CloseZone};

constexpr std::size_t Stats = 5;

// The name, the class and the server, the level and the points line.
template <typename Visit> void EachHeaderField(CharacterFields& shown, const CharacterFields& view, Visit& visit)
{
    visit("pkLevel", shown.pkLevel, view.pkLevel);
    visit("name", shown.name, view.name);
    visit("className", shown.className, view.className);
    visit("server", shown.server, view.server);
    visit("classAlpha", shown.classAlpha, view.classAlpha);
    visit("serverAlpha", shown.serverAlpha, view.serverAlpha);
    visit("darkLord", shown.darkLord, view.darkLord);
    visit("level", shown.level, view.level);
    visit("experience", shown.experience, view.experience);
    visit("pointsLine", shown.pointsLine, view.pointsLine);
    visit("letters", shown.letters, view.letters);
}

// The stats and the lines under them.
template <typename Visit> void EachStatField(CharacterFields& shown, const CharacterFields& view, Visit& visit)
{
    static const auto statNames = ArrayFieldNames<Stats>("stat");
    static const std::array<std::string, Stats> kindNames{"stat0Kind", "stat1Kind", "stat2Kind", "stat3Kind",
                                                          "stat4Kind"};
    EachArrayField(statNames, shown.stats, view.stats, visit);
    EachArrayField(kindNames, shown.statKinds, view.statKinds, visit);
    visit("damage", shown.damage, view.damage);
    visit("damageKind", shown.damageKind, view.damageKind);
    visit("defense", shown.defense, view.defense);
    visit("speed", shown.speed, view.speed);
    visit("life", shown.life, view.life);
    visit("mana", shown.mana, view.mana);
    visit("magic", shown.magic, view.magic);
    visit("skillDamage", shown.skillDamage, view.skillDamage);
    visit("skillDamageLower", shown.skillDamageLower, view.skillDamageLower);
}

// The points to distribute, their buttons and the close button's help.
template <typename Visit> void EachButtonField(CharacterFields& shown, const CharacterFields& view, Visit& visit)
{
    visit("pointsShown", shown.pointsShown, view.pointsShown);
    visit("points", shown.points, view.points);
    visit("pointsLeft", shown.pointsLeft, view.pointsLeft);
    static const auto pressedNames = ArrayFieldNames<Stats>("pressed");
    EachArrayField(pressedNames, shown.pressed, view.pressed, visit);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
}

template <typename Visit> void EachField(CharacterFields& shown, const CharacterFields& view, Visit& visit)
{
    EachHeaderField(shown, view, visit);
    EachStatField(shown, view, visit);
    EachButtonField(shown, view, visit);
}

// The PK level's kind as the game takes it (0x555a70): 0 to 5, and any other.
std::string PkKind(std::uint8_t level)
{
    constexpr std::uint8_t Levels = 6;
    return level < Levels ? "nivel-" + std::to_string(level) : std::string("nivel-otro");
}

CharacterFields FieldsOf(const CharacterView& view)
{
    CharacterFields fields;
    fields.pkLevel = PkKind(view.pkLevel);
    fields.name = view.name;
    fields.className = view.className;
    fields.server = view.server;
    fields.classAlpha = view.classAlpha;
    fields.serverAlpha = view.serverAlpha;
    fields.darkLord = view.darkLord;
    fields.level = view.level;
    fields.experience = view.experience;
    fields.pointsLine = view.pointsLine;
    fields.letters = view.letters;
    for (std::size_t stat = 0; stat < Stats; ++stat)
    {
        fields.stats[stat] = view.stats[stat].text;
        fields.statKinds[stat] = view.stats[stat].kind == Hud::StatKind::Added ? "sumado" : "base";
        fields.pressed[stat] = view.pressed[stat] ? "apretado" : "normal";
    }
    fields.damage = view.damage;
    fields.damageKind = view.damageHighlighted ? "resaltado" : "normal";
    fields.defense = view.defense;
    fields.speed = view.speed;
    fields.life = view.life;
    fields.mana = view.mana;
    fields.magic = view.magic;
    fields.skillDamage = view.skillDamage;
    fields.skillDamageLower = view.skillDamageLower;
    fields.pointsShown = view.pointsShown;
    fields.points = view.points;
    fields.pointsLeft = view.pointsLeft;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    return fields;
}
} // namespace

CharacterModel::CharacterModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, bind);
    for (const std::string_view zone : CharacterZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& CharacterModel::Model()
{
    return m_model;
}

void CharacterModel::Fill(const CharacterView& view)
{
    FieldFiller fill(m_model);
    EachField(m_shown, FieldsOf(view), fill);
}

Core::Expected<std::unique_ptr<CharacterWindows>, std::string> CharacterWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<CharacterWindows> windows(new CharacterWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), CharacterDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

CharacterWindows::CharacterWindows() = default;

CharacterWindows::~CharacterWindows() = default;

std::optional<Kernel::CharacterLayout> CharacterWindows::Show(const CharacterView& view,
                                                              const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(WindowZone);
    if (!window.has_value())
        return std::nullopt;
    Kernel::CharacterLayout layout;
    layout.window = LayoutBoxOf(*window, 0, 0);
    const auto read = [this, &layout](std::string_view zone, int index, Kernel::LayoutBox& box)
    {
        if (const std::optional<Gui::GuiBox> found = m_layers->ZoneBox(zone, index))
            box = LayoutBoxOf(*found, layout.window.left, layout.window.top);
    };
    for (std::size_t button = 0; button < layout.points.size(); ++button)
        read(PointZone, static_cast<int>(button), layout.points[button]);
    read(CloseZone, -1, layout.close);
    return layout;
}

void CharacterWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
