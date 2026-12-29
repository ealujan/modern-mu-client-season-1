#pragma once

#include "CastleSiege/SiegeView.h"
#include "GameApi.h"
#include "Gui/GuiModel.h"
#include "Gui/SiegeDocuments.h"

#include <array>
#include <string>
#include <vector>

// The model "asedio" of the castle battle's documents (SiegeDocuments.h): what a document may read of their views.
namespace Client::GameGui
{
struct SiegeChoiceItem
{
    std::string text;
    std::string kind;
};

// What the documents show: the weapon's window fills from `mode` to `background`, the gate's the `gate` fields, the
// skill's bar and its help the `skill` and `help` ones, then the clock and the holders.
struct SiegeFields
{
    int mode = 0;
    std::string title;
    std::array<std::string, 3> notes;
    std::vector<SiegeChoiceItem> choices;
    std::string action;
    bool actionOn = false;
    std::string font{"normal"};
    std::string textColor{"ffffffff"};
    std::string background{"00000000"};
    std::string blend{"opaque"};
    bool closeHelpShown = false;
    std::string closeHelpText;
    bool gateShown = false;
    std::string gateTitle;
    std::array<std::string, 3> gateNotes;
    bool opened = false;
    bool lit = false;
    std::string gateAction;
    bool gateHelpShown = false;
    std::string gateHelpText;
    bool skillShown = false;
    bool enough = false;
    std::string iconUv{"0 0 0 0"};
    int iconCell = 0;
    int points = 0;
    int cost = 0;
    std::string up;
    std::string down;
    bool helpShown = false;
    std::string helpText;
    bool clockShown = false;
    bool dot = false;
    int clockX = 0;
    int clockY = 0;
    int hours = 0;
    int minutes = 0;
    bool firstShown = false;
    std::string first;
    bool secondShown = false;
    std::string second;
};

struct SiegeMarkItem
{
    int left = 0;
    int top = 0;
    int number = 0;
    std::string art;
    int width = 0;
    int height = 0;
    std::string uv{"0 0 0 0"};
    std::string tint{"1 1 1 1"};
    std::string digits{"8 8"};
};

struct SiegeRowItem
{
    int number = 0;
    bool chosen = false;
    int width = 0;
    int height = 0;
    std::string uv{"0 0 0 0"};
};

// What the minimap's document shows, apart from the rest: its lists are long and only its own show fills them. The dots
// are mu-dots' points, each "left top colour alpha" from the map's corner.
struct SiegePanelFields
{
    bool panelShown = false;
    int x = 0;
    int y = 0;
    int zoom = 1;
    std::string panelTint{"1 1 1 1"};
    std::string rowTint{"1 0.6 0.3 1"};
    std::string mapMode{"alpha"};
    std::string mapUv{"0 0 0 0"};
    int percent = 100;
    std::string dotPoints;
    int heroLeft = 0;
    int heroTop = 0;
    int heroTurn = 0;
    std::string memberPoints;
    std::vector<SiegeMarkItem> hands;
    std::vector<SiegeMarkItem> marks;
    bool commander = false;
    std::vector<SiegeRowItem> rows;
    bool menuShown = false;
    int menuTop = 0;
    std::array<bool, 3> menuLit{};
};

// The records the minimap's lists are read from.
struct SiegePanelRecords
{
    std::vector<Gui::GuiRecord> hands;
    std::vector<Gui::GuiRecord> marks;
    std::vector<Gui::GuiRecord> rows;
};

class GAME_API SiegeModel
{
public:
    SiegeModel();
    // The model keeps pointers to its own variables.
    SiegeModel(const SiegeModel&) = delete;
    SiegeModel& operator=(const SiegeModel&) = delete;
    SiegeModel(SiegeModel&&) = delete;
    SiegeModel& operator=(SiegeModel&&) = delete;
    ~SiegeModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from its view, each that differs from what the documents show marked Changed. False without
    // the layer's view. A minimap that is not shown only says so: its lists stay.
    [[nodiscard]] bool Fill(CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views);

private:
    void Take(const SiegeFields& fields);

    Gui::GuiModel m_model{std::string(SiegeModelName)};
    // What the documents show, and the records their list reads.
    SiegeFields m_shown;
    std::vector<Gui::GuiRecord> m_records;
    SiegePanelFields m_panel;
    SiegePanelRecords m_panelRecords;
};
} // namespace Client::GameGui
