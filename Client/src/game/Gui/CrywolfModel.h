#pragma once

#include "Events/Crywolf/CrywolfView.h"
#include "GameApi.h"
#include "Gui/CrywolfWindows.h"
#include "Gui/GuiModel.h"

#include <array>
#include <string>
#include <vector>

// The model "crywolf" of Crywolf's documents (CrywolfWindows.h): what a document may read of their views.
namespace Client::GameGui
{
struct CrywolfPlaceItem
{
    int top = 0;
    std::string place;
    std::string name;
    std::string className;
    std::string points;
};

struct CrywolfFields
{
    bool resultsShown = false;
    std::array<std::string, 4> headers;
    std::vector<CrywolfPlaceItem> places;
    std::string result;
    std::array<std::string, 2> lines;
    std::string resultButton;
    bool noticeShown = false;
    std::string bannerArt;
    float bannerLeft = 0.0f;
    std::string bannerTint{"1 1 1 1"};
    int rankLeft = 0;
    bool rankArrived = false;
    std::string rankArt;
    std::vector<std::string> digitArts;
    std::string rankLetter;
    std::string experience;
    bool defense = false;
    float decorationTop = 0.0f;
    std::array<std::string, 5> altars;
    bool counted = false;
    int monsters = 0;
    std::string count;
    bool bossShown = false;
    std::string boss;
    float bossWidth = 0.0f;
    std::string bossUv{"0 0 0 0"};
    int minutes = 0;
    int seconds = 0;
    bool alarm = false;
    float lightWidth = 0.0f;
    std::string lightUv{"0 0 0 0"};
    std::vector<std::string> tips;
};

struct CrywolfContractFields
{
    bool contractShown = false;
    bool question = false;
    std::string firstButton{"normal"};
    std::string secondButton{"normal"};
    std::string first;
    std::string second;
    int contractText = 0;
    int firstTop = 0;
    int secondTop = 0;
    std::string contractTint{"1 1 1 1"};
    std::string contractBlend{"alpha"};
    std::string contractFont{"normal"};
};

class GAME_API CrywolfModel
{
public:
    CrywolfModel();
    // The model keeps pointers to its own variables.
    CrywolfModel(const CrywolfModel&) = delete;
    CrywolfModel& operator=(const CrywolfModel&) = delete;
    CrywolfModel(CrywolfModel&&) = delete;
    CrywolfModel& operator=(CrywolfModel&&) = delete;
    ~CrywolfModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from its view, each that differs from what the documents show marked Changed. False without
    // the layer's view.
    [[nodiscard]] bool Fill(Events::Crywolf::CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views);

private:
    Gui::GuiModel m_model{std::string(CrywolfModelName)};
    // What the documents show, and the records their list reads.
    CrywolfFields m_shown;
    CrywolfContractFields m_contract;
    std::vector<Gui::GuiRecord> m_records;
};
} // namespace Client::GameGui
