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
    // the layer's view and for the minimap's layer, which has no document.
    [[nodiscard]] bool Fill(CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views);

private:
    void Take(const SiegeFields& fields);

    Gui::GuiModel m_model{std::string(SiegeModelName)};
    // What the documents show, and the records their list reads.
    SiegeFields m_shown;
    std::vector<Gui::GuiRecord> m_records;
};
} // namespace Client::GameGui
