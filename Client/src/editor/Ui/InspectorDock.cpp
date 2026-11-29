#include "Ui/InspectorDock.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "Project/WorldTiles.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Session/Subscription.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Tools/Brush.h"
#include "Tools/Edits.h"
#include "Tools/PaintAttributes.h"
#include "Tools/PaintTiles.h"
#include "Tools/Picking.h"
#include "Tools/Placement.h"
#include "Tools/Sculpt.h"
#include "Tools/WorldMaps.h"
#include "TopView/Image.h"
#include "TopView/TileColors.h"
#include "Ui/QtConversions.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QIcon>
#include <QLabel>
#include <QObject>
#include <QPixmap>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Ui
{
namespace
{
using Data::Terrain::TerrainObject;
using ServerData::MonsterSpawn;
using Session::EventKind;
using Session::ToolKind;
using Session::ToolSettings;

constexpr int ByteMax = std::numeric_limits<std::uint8_t>::max();
constexpr int MonsterTypeMax = std::numeric_limits<std::uint16_t>::max();
constexpr int ModelTypeMin = std::numeric_limits<std::int16_t>::min();
constexpr int ModelTypeMax = std::numeric_limits<std::int16_t>::max();
constexpr int MapDefault = -1;
constexpr int RandomDirection = -1;
constexpr int SpawnCountMax = 0x1FFF;
constexpr double LongestBrushRadius = 25'600.0;
constexpr double SmallestBrushRadius = 0.01;
constexpr double LargestObjectValue = std::numeric_limits<float>::max();
constexpr int SpinDecimals = 4;
constexpr int SwatchSize = 16;
constexpr char LastFieldValue[] = "inspectorLastFieldValue";

template <typename Spin, typename Number>
Spin* AddNumber(QFormLayout& form, const QString& label, const QString& name, Number minimum, Number maximum)
{
    auto* spin = new Spin;
    spin->setObjectName(name);
    spin->setKeyboardTracking(false);
    if constexpr (std::is_same_v<Spin, QDoubleSpinBox>)
    {
        spin->setDecimals(SpinDecimals);
    }
    spin->setRange(minimum, maximum);
    form.addRow(label, spin);
    return spin;
}

template <typename Spin, typename Number, typename Changed>
Spin* SettingNumber(QFormLayout& form, const QString& label, const QString& name, Number minimum, Number maximum,
                    Number value, Changed changed)
{
    auto* spin = AddNumber<Spin>(form, label, name, minimum, maximum);
    spin->setValue(value);
    QObject::connect(spin, &Spin::valueChanged, spin, std::move(changed));
    return spin;
}

QComboBox* AddChoice(QFormLayout& form, const QString& label, const QString& name)
{
    auto* choice = new QComboBox;
    choice->setObjectName(name);
    form.addRow(label, choice);
    return choice;
}

template <typename Changed> void Choose(QComboBox& choice, int index, Changed changed)
{
    choice.setCurrentIndex(index);
    QObject::connect(&choice, &QComboBox::currentIndexChanged, &choice, std::move(changed));
}

template <typename Group, typename Field>
auto Setting(Session::ToolInput& input, Group ToolSettings::*group, Field Group::*field)
{
    return [&input, group, field](auto value)
    {
        ToolSettings settings = input.Settings();
        (settings.*group).*field = static_cast<Field>(value);
        input.SetSettings(settings);
    };
}

template <typename Field> auto Setting(Session::ToolInput& input, Field ToolSettings::*field)
{
    return [&input, field](auto value)
    {
        ToolSettings settings = input.Settings();
        settings.*field = static_cast<Field>(value);
        input.SetSettings(settings);
    };
}

double SculptStrengthMax(Tools::SculptMode mode)
{
    return mode == Tools::SculptMode::Raise || mode == Tools::SculptMode::Lower ? ByteMax : 1.0;
}

QIcon Swatch(TopView::Rgb color)
{
    QPixmap pixels(SwatchSize, SwatchSize);
    pixels.fill(QColor(color.r, color.g, color.b));
    return QIcon(pixels);
}

void ClearRows(QFormLayout& form)
{
    while (form.rowCount() > 0)
    {
        form.removeRow(0);
    }
}

template <typename Number> Number DisplayedValue(Number value)
{
    if constexpr (std::is_floating_point_v<Number>)
    {
        return std::isfinite(value) ? value : Number{};
    }
    else
    {
        return value;
    }
}

template <typename Spin, typename Number, typename Read, typename Write, typename Field>
void RecordNumber(QFormLayout& form, std::vector<std::function<void()>>& refresh, const QString& label,
                  const QString& name, Number minimum, Number maximum, Read read, Write write, Field field)
{
    auto* spin = AddNumber<Spin>(form, label, name, minimum, maximum);
    const auto sync = [spin, read, field]
    {
        if (auto record = read())
        {
            const QSignalBlocker block(spin);
            spin->setValue(DisplayedValue(static_cast<Number>(std::invoke(field, *record))));
            spin->setProperty(LastFieldValue, spin->value());
        }
    };
    sync();
    refresh.push_back(sync);
    QObject::connect(spin, &Spin::editingFinished, spin,
                     [spin, read, write, field]
                     {
                         const Number value = spin->value();
                         if (value == spin->property(LastFieldValue).template value<Number>())
                         {
                             return;
                         }
                         if (auto record = read())
                         {
                             auto& edited = std::invoke(field, *record);
                             edited = static_cast<std::remove_reference_t<decltype(edited)>>(value);
                             write(std::move(*record));
                         }
                     });
}

template <typename Record, typename Read, typename Write>
void GateFields(QFormLayout& form, std::vector<std::function<void()>>& refresh, const QString& prefix, Read read,
                Write write)
{
    const auto add = [&](const QString& label, auto field)
    { RecordNumber<QSpinBox>(form, refresh, label, prefix + label, 0, ByteMax, read, write, field); };
    add(QStringLiteral("Flag"), &Record::flag);
    add(QStringLiteral("Map"), &Record::map);
    add(QStringLiteral("X1"), &Record::x1);
    add(QStringLiteral("Y1"), &Record::y1);
    add(QStringLiteral("X2"), &Record::x2);
    add(QStringLiteral("Y2"), &Record::y2);
    add(QStringLiteral("Target"), &Record::target);
    add(QStringLiteral("Direction"), &Record::direction);
    add(QStringLiteral("Level"), &Record::level);
}
} // namespace

InspectorDock::InspectorDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent)
    : QDockWidget(QStringLiteral("Inspector"), parent), m_session(session), m_input(input)
{
    setObjectName(QStringLiteral("inspectorDock"));
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    setWidget(scroll);
    auto* contents = new QWidget;
    auto* panels = new QVBoxLayout(contents);
    auto* options = new QGroupBox(QStringLiteral("Tool settings"), contents);
    m_options = new QFormLayout(options);
    panels->addWidget(options);
    auto* selection = new QGroupBox(QStringLiteral("Selection"), contents);
    m_selectionLayout = new QVBoxLayout(selection);
    panels->addWidget(selection);
    panels->addStretch();
    scroll->setWidget(contents);

    m_subscription = m_session.Subscribe(
        [this](const Session::Event& event)
        {
            if (event.kind == EventKind::World)
            {
                RefreshTool();
            }
            if (event.kind != EventKind::Saved)
            {
                RefreshSelection();
            }
        });
    RefreshTool();
    RefreshSelection();
}

void InspectorDock::RefreshTool()
{
    ClearRows(*m_options);
    switch (m_input.Tool())
    {
    case ToolKind::Select:
        SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Pick reach"), QStringLiteral("pickReach"), 0.0,
                                      LongestBrushRadius, static_cast<double>(m_input.Settings().pickReach),
                                      Setting(m_input, &ToolSettings::pickReach));
        ShowSnapOptions();
        break;
    case ToolKind::Sculpt:
        ShowSculptOptions();
        break;
    case ToolKind::PaintTiles:
        ShowTileOptions();
        break;
    case ToolKind::PaintAttributes:
        ShowAttributeOptions();
        break;
    case ToolKind::Objects:
        ShowObjectOptions();
        break;
    case ToolKind::Spawns:
        ShowSpawnOptions();
        break;
    case ToolKind::Gates:
        ShowGateOptions();
        break;
    }
}

void InspectorDock::ShowSculptOptions()
{
    const Tools::SculptBrush brush = m_input.Settings().sculpt;
    auto* mode = AddChoice(*m_options, QStringLiteral("Mode"), QStringLiteral("sculptMode"));
    mode->addItems({QStringLiteral("Raise"), QStringLiteral("Lower"), QStringLiteral("Smooth"),
                    QStringLiteral("Flatten"), QStringLiteral("Set")});
    SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Radius"), QStringLiteral("brushRadius"),
                                  SmallestBrushRadius, LongestBrushRadius, static_cast<double>(brush.radius),
                                  Setting(m_input, &ToolSettings::sculpt, &Tools::SculptBrush::radius));
    auto* strength = SettingNumber<QDoubleSpinBox>(
        *m_options, QStringLiteral("Strength"), QStringLiteral("brushStrength"), 0.0, SculptStrengthMax(brush.mode),
        static_cast<double>(brush.strength), Setting(m_input, &ToolSettings::sculpt, &Tools::SculptBrush::strength));
    auto* target = SettingNumber<QSpinBox>(*m_options, QStringLiteral("Target height"), QStringLiteral("sculptTarget"),
                                           0, ByteMax, static_cast<int>(brush.target),
                                           Setting(m_input, &ToolSettings::sculpt, &Tools::SculptBrush::target));
    target->setEnabled(brush.mode == Tools::SculptMode::Set);
    Choose(*mode, static_cast<int>(brush.mode),
           [this, strength, target](int index)
           {
               ToolSettings settings = m_input.Settings();
               settings.sculpt.mode = static_cast<Tools::SculptMode>(index);
               const QSignalBlocker block(strength);
               strength->setMaximum(SculptStrengthMax(settings.sculpt.mode));
               settings.sculpt.strength = static_cast<float>(strength->value());
               target->setEnabled(settings.sculpt.mode == Tools::SculptMode::Set);
               m_input.SetSettings(settings);
           });
}

void InspectorDock::ShowTileOptions()
{
    const Tools::TileBrush brush = m_input.Settings().tiles;
    auto* layer = AddChoice(*m_options, QStringLiteral("Layer"), QStringLiteral("tileLayer"));
    layer->addItems({QStringLiteral("Base"), QStringLiteral("Overlay")});
    Choose(*layer, static_cast<int>(brush.layer), Setting(m_input, &ToolSettings::tiles, &Tools::TileBrush::layer));

    const Project::WorldTiles& tiles = m_session.Tiles(m_session.ShownWorld());
    const auto colors = TopView::TileColors(tiles.textures);
    auto* tile = AddChoice(*m_options, QStringLiteral("Tile"), QStringLiteral("tileValue"));
    for (std::size_t index = 0; index < colors.size(); ++index)
    {
        const QString value = QString::number(static_cast<int>(index));
        const QString text = index < tiles.paths.size() && !tiles.paths[index].empty()
                                 ? QStringLiteral("%1 · %2").arg(value, QString::fromStdString(tiles.paths[index]))
                                 : value;
        tile->addItem(Swatch(colors[index]), text);
    }
    Choose(*tile, brush.tile, Setting(m_input, &ToolSettings::tiles, &Tools::TileBrush::tile));
    SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Radius"), QStringLiteral("brushRadius"),
                                  SmallestBrushRadius, LongestBrushRadius, static_cast<double>(brush.radius),
                                  Setting(m_input, &ToolSettings::tiles, &Tools::TileBrush::radius));
    SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Overlay strength"), QStringLiteral("brushStrength"), -1.0,
                                  1.0, static_cast<double>(brush.strength),
                                  Setting(m_input, &ToolSettings::tiles, &Tools::TileBrush::strength));
}

void InspectorDock::ShowAttributeOptions()
{
    const Tools::AttributeBrush brush = m_input.Settings().attributes;
    SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Radius"), QStringLiteral("brushRadius"),
                                  SmallestBrushRadius, LongestBrushRadius, static_cast<double>(brush.radius),
                                  Setting(m_input, &ToolSettings::attributes, &Tools::AttributeBrush::radius));
    auto* sides = AddChoice(*m_options, QStringLiteral("Sides"), QStringLiteral("attributeSides"));
    sides->addItems({QStringLiteral("Both"), QStringLiteral("Client"), QStringLiteral("Server")});
    Choose(*sides, static_cast<int>(brush.sides),
           Setting(m_input, &ToolSettings::attributes, &Tools::AttributeBrush::sides));

    struct Attribute
    {
        std::uint8_t bit;
        const char* label;
    };
    constexpr std::array attributes{Attribute{0x01, "Safe zone (0x01)"}, Attribute{0x04, "Blocked (0x04)"},
                                    Attribute{0x08, "Hidden (0x08)"}, Attribute{0x40, "Attribute 0x40"}};
    for (const auto& [bit, label] : attributes)
    {
        auto* choice = AddChoice(*m_options, QString::fromLatin1(label),
                                 QStringLiteral("attributeBit%1").arg(static_cast<int>(bit)));
        choice->addItems({QStringLiteral("Keep"), QStringLiteral("Set"), QStringLiteral("Clear")});
        Choose(*choice,
               (brush.set & bit) != 0     ? 1
               : (brush.clear & bit) != 0 ? 2
                                          : 0,
               [this, bit](int index)
               {
                   ToolSettings settings = m_input.Settings();
                   auto& changed = settings.attributes;
                   changed.set = static_cast<std::uint8_t>((changed.set & ~bit) | (index == 1 ? bit : 0));
                   changed.clear = static_cast<std::uint8_t>((changed.clear & ~bit) | (index == 2 ? bit : 0));
                   m_input.SetSettings(settings);
               });
    }
}

void InspectorDock::ShowSnapOptions()
{
    const Tools::Snap snap = m_input.Settings().snap;
    auto* ground = new QCheckBox;
    ground->setObjectName(QStringLiteral("snapGround"));
    ground->setChecked(snap.ground);
    m_options->addRow(QStringLiteral("Snap to ground"), ground);
    connect(ground, &QCheckBox::toggled, ground, Setting(m_input, &ToolSettings::snap, &Tools::Snap::ground));
    SettingNumber<QDoubleSpinBox>(*m_options, QStringLiteral("Grid step (0 = off)"), QStringLiteral("snapGrid"), 0.0,
                                  LongestBrushRadius, static_cast<double>(snap.grid),
                                  Setting(m_input, &ToolSettings::snap, &Tools::Snap::grid));
}

void InspectorDock::ShowObjectOptions()
{
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Model type"), QStringLiteral("modelType"), ModelTypeMin,
                            ModelTypeMax, static_cast<int>(m_input.Settings().objectType),
                            Setting(m_input, &ToolSettings::objectType));
    ShowSnapOptions();
}

void InspectorDock::ShowSpawnOptions()
{
    const Session::SpawnSettings spawn = m_input.Settings().spawn;
    auto* sections = AddChoice(*m_options, QStringLiteral("Section"), QStringLiteral("spawnSection"));
    const auto& rows = m_session.State().spawns.Sections();
    for (std::size_t index = 0; index < rows.size(); ++index)
    {
        sections->addItem(QStringLiteral("%1 (arrangement %2)")
                              .arg(static_cast<unsigned long long>(index))
                              .arg(rows[index].arrangement));
    }
    Choose(*sections, static_cast<int>(spawn.section),
           Setting(m_input, &ToolSettings::spawn, &Session::SpawnSettings::section));

    auto* maps = AddChoice(*m_options, QStringLiteral("Map"), QStringLiteral("spawnMap"));
    maps->addItem(QStringLiteral("Default"), MapDefault);
    for (const int map : Tools::ServerMapsOfWorld(m_session.ShownWorld()))
    {
        maps->addItem(QString::number(map), map);
    }
    Choose(*maps, std::max(0, maps->findData(spawn.map.value_or(MapDefault))),
           [this, maps](int index)
           {
               const int map = maps->itemData(index).toInt();
               ToolSettings settings = m_input.Settings();
               settings.spawn.map = map == MapDefault ? std::nullopt : std::optional{map};
               m_input.SetSettings(settings);
           });

    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Monster type"), QStringLiteral("spawnType"), 0, MonsterTypeMax,
                            spawn.type, Setting(m_input, &ToolSettings::spawn, &Session::SpawnSettings::type));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Count"), QStringLiteral("spawnCount"), 1, SpawnCountMax,
                            spawn.count, Setting(m_input, &ToolSettings::spawn, &Session::SpawnSettings::count));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Distance"), QStringLiteral("spawnDistance"), 0, ByteMax,
                            spawn.distance, Setting(m_input, &ToolSettings::spawn, &Session::SpawnSettings::distance));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Direction"), QStringLiteral("spawnDirection"), RandomDirection,
                            ByteMax, spawn.direction,
                            Setting(m_input, &ToolSettings::spawn, &Session::SpawnSettings::direction));
}

void InspectorDock::ShowGateOptions()
{
    const Session::GateSettings gate = m_input.Settings().gate;
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Flag"), QStringLiteral("gateFlag"), 0, ByteMax, gate.flag,
                            Setting(m_input, &ToolSettings::gate, &Session::GateSettings::flag));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Target"), QStringLiteral("gateTarget"), 0, ByteMax, gate.target,
                            Setting(m_input, &ToolSettings::gate, &Session::GateSettings::target));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Direction"), QStringLiteral("gateDirection"), 0, ByteMax,
                            gate.direction, Setting(m_input, &ToolSettings::gate, &Session::GateSettings::direction));
    SettingNumber<QSpinBox>(*m_options, QStringLiteral("Level"), QStringLiteral("gateLevel"), 0, ByteMax, gate.level,
                            Setting(m_input, &ToolSettings::gate, &Session::GateSettings::level));
}

InspectorDock::Inspected InspectorDock::Inspecting() const
{
    Inspected inspected;
    inspected.world = m_session.ShownWorld();
    const Session::Selection& selected = m_session.GetSelection();
    if (selected.size() == 1)
    {
        inspected.pick = selected.front();
    }
    if (const auto* gate = std::get_if<Tools::PickedGate>(&inspected.pick))
    {
        const Document::GateSides sides = Document::GateOf(m_session.State(), gate->number);
        inspected.serverGate = sides.server.has_value();
        inspected.clientGate = sides.client.has_value();
    }
    return inspected;
}

void InspectorDock::RefreshSelection()
{
    const Inspected inspected = Inspecting();
    if (m_selectionPanel != nullptr && inspected == m_inspected)
    {
        for (const auto& sync : m_syncSelection)
        {
            sync();
        }
        return;
    }

    if (QWidget* old = std::exchange(m_selectionPanel, nullptr))
    {
        m_selectionLayout->removeWidget(old);
        old->hide();
        for (QWidget* field : old->findChildren<QWidget*>())
        {
            field->setObjectName({});
        }
        old->deleteLater();
    }
    m_inspected = inspected;
    m_syncSelection.clear();
    m_selectionPanel = new QWidget;
    m_selectionLayout->addWidget(m_selectionPanel);
    auto* fields = new QFormLayout(m_selectionPanel);
    fields->setContentsMargins(0, 0, 0, 0);
    if (const auto* object = std::get_if<Tools::PickedObject>(&inspected.pick))
    {
        InspectObject(*fields, *object);
    }
    else if (const auto* spawn = std::get_if<Tools::PickedSpawn>(&inspected.pick))
    {
        InspectSpawn(*fields, *spawn);
    }
    else if (const auto* gate = std::get_if<Tools::PickedGate>(&inspected.pick))
    {
        InspectGate(*fields, *gate);
    }
    else
    {
        fields->addRow(new QLabel(QStringLiteral("Select one item to edit")));
    }
}

void InspectorDock::InspectObject(QFormLayout& form, Tools::PickedObject pick)
{
    const std::uint8_t world = m_session.ShownWorld();
    const QWidget* panel = m_selectionPanel;
    const auto read = [this, world, pick, panel]() -> std::optional<TerrainObject>
    {
        if (m_selectionPanel != panel)
        {
            return std::nullopt;
        }
        const Document::World& current = m_session.State().worlds.at(world);
        if (!current.objects || pick.index >= current.objects->objects.size())
        {
            return std::nullopt;
        }
        return current.objects->objects[pick.index];
    };
    const auto write = [this, world, pick](TerrainObject object)
    { ApplyEdit(Tools::EditObject(m_session.State().worlds.at(world), pick.index, object)); };

    RecordNumber<QSpinBox>(form, m_syncSelection, QStringLiteral("Type"), QStringLiteral("objectType"), ModelTypeMin,
                           ModelTypeMax, read, write, &TerrainObject::type);
    const auto add = [&](const QString& label, const QString& name, auto field)
    {
        RecordNumber<QDoubleSpinBox>(form, m_syncSelection, label, name, -LargestObjectValue, LargestObjectValue, read,
                                     write, field);
    };
    const std::array axes{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
    for (std::size_t axis = 0; axis < axes.size(); ++axis)
    {
        add(axes[axis], QStringLiteral("object") + axes[axis],
            [axis](TerrainObject& object) -> float& { return object.position[axis]; });
        add(QStringLiteral("Angle ") + axes[axis], QStringLiteral("objectAngle") + axes[axis],
            [axis](TerrainObject& object) -> float& { return object.angle[axis]; });
    }
    add(QStringLiteral("Scale"), QStringLiteral("objectScale"), &TerrainObject::scale);
}

void InspectorDock::InspectSpawn(QFormLayout& form, Tools::PickedSpawn pick)
{
    const QWidget* panel = m_selectionPanel;
    const auto read = [this, pick, panel]() -> std::optional<MonsterSpawn>
    {
        const auto& sections = m_session.State().spawns.Sections();
        if (m_selectionPanel != panel || pick.section >= sections.size() ||
            pick.index >= sections[pick.section].spawns.size())
        {
            return std::nullopt;
        }
        return sections[pick.section].spawns[pick.index];
    };
    const auto write = [this, pick](MonsterSpawn spawn)
    { ApplyEdit(Tools::EditSpawn(m_session.State(), pick, spawn)); };
    const auto add = [&](const QString& label, const QString& name, int minimum, int maximum, auto field)
    { RecordNumber<QSpinBox>(form, m_syncSelection, label, name, minimum, maximum, read, write, field); };
    const auto& section = m_session.State().spawns.Sections()[pick.section];
    form.addRow(QStringLiteral("Section"), new QLabel(QString::number(static_cast<unsigned long long>(pick.section))));
    add(QStringLiteral("Monster type"), QStringLiteral("selectedSpawnType"), 0, MonsterTypeMax, &MonsterSpawn::type);
    add(QStringLiteral("Map"), QStringLiteral("selectedSpawnMap"), 0, ByteMax, &MonsterSpawn::map);
    add(QStringLiteral("X"), QStringLiteral("selectedSpawnX"), 0, ByteMax, &MonsterSpawn::x);
    add(QStringLiteral("Y"), QStringLiteral("selectedSpawnY"), 0, ByteMax, &MonsterSpawn::y);
    add(QStringLiteral("Distance"), QStringLiteral("selectedSpawnDistance"), 0, ByteMax, &MonsterSpawn::distance);
    add(QStringLiteral("Direction"), QStringLiteral("selectedSpawnDirection"), RandomDirection, ByteMax,
        &MonsterSpawn::direction);
    if (ServerData::HasArea(section.arrangement))
    {
        add(QStringLiteral("X2"), QStringLiteral("selectedSpawnX2"), 0, ByteMax, &MonsterSpawn::x2);
        add(QStringLiteral("Y2"), QStringLiteral("selectedSpawnY2"), 0, ByteMax, &MonsterSpawn::y2);
        add(QStringLiteral("Count"), QStringLiteral("selectedSpawnCount"), 1, SpawnCountMax, &MonsterSpawn::count);
    }
}

void InspectorDock::InspectGate(QFormLayout& form, Tools::PickedGate pick)
{
    const QWidget* panel = m_selectionPanel;
    const auto addSide = [&]<typename Record>(const QString& label, const QString& prefix,
                                              std::optional<Record> Document::GateSides::*side)
    {
        const auto read = [this, pick, panel, side]() -> std::optional<Record>
        {
            if (m_selectionPanel != panel)
            {
                return std::nullopt;
            }
            return Document::GateOf(m_session.State(), pick.number).*side;
        };
        const auto write = [this, pick, side](Record record)
        {
            Document::GateSides sides = Document::GateOf(m_session.State(), pick.number);
            sides.*side = record;
            ApplyEdit(Tools::EditGate(m_session.State(), pick.number, std::move(sides)));
        };
        form.addRow(new QLabel(label));
        GateFields<Record>(form, m_syncSelection, prefix, read, write);
    };

    form.addRow(QStringLiteral("Gate number"), new QLabel(QString::number(pick.number)));
    if (m_inspected.serverGate)
    {
        addSide(QStringLiteral("Server"), QStringLiteral("serverGate"), &Document::GateSides::server);
    }
    if (m_inspected.clientGate)
    {
        addSide(QStringLiteral("Client"), QStringLiteral("clientGate"), &Document::GateSides::client);
    }
}

void InspectorDock::ApplyEdit(Tools::ToolResult edit)
{
    const auto result = m_session.Apply(std::move(edit), m_session.GetSelection());
    setToolTip(result.HasValue() ? QString{} : ToolErrorText(result.Error()));
}
} // namespace Client::Ui
