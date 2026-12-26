#pragma once

#include "CastleSiege/CastleWindowView.h"
#include "GameApi.h"
#include "Gui/CastleDocuments.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiModel.h"
#include "Gui/ListBarFields.h"
#include "Gui/OldWindowFields.h"

#include <array>
#include <string>
#include <vector>

// The model "castillo" of the castle windows' documents (CastleDocuments.h): what a document may read of a
// CastleRegistrationView, a CastleHuntView or a CastleSeniorView.
namespace Client::GameGui
{
struct CastleLineItem
{
    std::string text;
    std::string columns;
    std::string kind;
    std::string slot;
};

struct CastleTabItem
{
    std::string text;
    std::string columns;
    std::string kind;
    // Senior's: whether it is the page's, and its taller height.
    std::string open{};
    std::string tall{};
};

// A gate or a statue on Senior's plan.
struct CastleNpcItem
{
    bool shown = false;
    bool alive = false;
    std::string chosen{};
    std::string statue{};
    std::string mode{};
    float full = 0.0f;
    float life = 0.0f;
    float defense = 0.0f;
    float recovery = 0.0f;
};

struct CastleHeaderItem
{
    std::string text;
    int left = 0;
    int top = 0;
};

// A guild's row, with up to three columns after the name.
struct CastleRowItem
{
    int top = 0;
    std::string kind{};
    std::string color{};
    std::string name{};
    int nameLeft = 0;
    int bandLeft = 0;
    float bandWidth = 0.0f;
    std::string first{};
    int firstLeft = 0;
    std::string second{};
    int secondLeft = 0;
    std::string third{};
    int thirdLeft = 0;
};

// What the documents show: the registration fills from `page` to `rows` and the button, the hunting ground `mode`, the
// lines and the fields after `button`, Senior's window `page`, the title, the tabs, the lines and the fields from
// `dead`.
struct CastleFields
{
    std::string page;
    std::string mode;
    std::string title;
    std::string titleColumns;
    std::string master;
    std::string masterColumns;
    std::string guild;
    std::string guildColumns;
    std::vector<CastleTabItem> tabs;
    std::vector<CastleLineItem> lines;
    std::vector<CastleHeaderItem> headers;
    std::vector<CastleRowItem> rows;
    std::vector<ListBarFields> bar;
    std::vector<OldButtonFields> button;
    bool allowed = false;
    std::string fee;
    std::string edited;
    std::string unit;
    int editedLeft = 0;
    int unitLeft = 0;
    std::vector<OldButtonFields> commitButton;
    std::vector<OldButtonFields> plusButton;
    std::vector<OldButtonFields> minusButton;
    std::vector<OldButtonFields> enterButton;
    std::string closeMode{"alpha"};
    bool closeHelpShown = false;
    std::string closeHelpText;
    bool dead = false;
    std::vector<CastleNpcItem> npcs;
    std::vector<GridCellFields> cells;
    std::array<std::string, 4> arrows{"normal", "normal", "normal", "normal"};
    // By the button's number, from 1.
    std::array<std::vector<OldButtonFields>, 7> seniorButtons;
};

class GAME_API CastleModel
{
public:
    CastleModel();
    // The model keeps pointers to its own variables.
    CastleModel(const CastleModel&) = delete;
    CastleModel& operator=(const CastleModel&) = delete;
    CastleModel(CastleModel&&) = delete;
    CastleModel& operator=(CastleModel&&) = delete;
    ~CastleModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // Only the view's page or mode: enough to lay the document out.
    void Place(const CastleSiege::CastleViews& views);
    // The fields from the view, each that differs from what the documents show marked Changed.
    void Fill(const CastleSiege::CastleRegistrationView& view);
    void Fill(const CastleSiege::CastleHuntView& view);
    void Fill(const CastleSiege::CastleSeniorView& view);

private:
    void Take(const CastleFields& fields);

    Gui::GuiModel m_model{std::string(CastleModelName)};
    // What the documents show, and the records their lists read.
    CastleFields m_shown;
    std::array<std::vector<Gui::GuiRecord>, 19> m_records;
};
} // namespace Client::GameGui
