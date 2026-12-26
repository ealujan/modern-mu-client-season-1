#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// season1's document for the numbers of every grid but the inventory's (interface step 6): grillas-numeros.rml (stage
// 28), bound to a model "gridNumbers" that holds a Hud::GridNumbersView. It takes no input and names no zone: the view
// gives each number its place, so a moved grid moves its numbers with no rule in the document.
namespace Client::GameGui
{
inline constexpr std::string_view GridNumbersModelName = "gridNumbers";
inline constexpr std::array<std::string_view, 1> GridNumbersDocuments{"grillas-numeros"};

// The model "gridNumbers": the list `numbers` (item.left, item.top, item.value, item.bundle).
class GAME_API GridNumbersModel
{
public:
    GridNumbersModel();
    // The model keeps pointers to its own variables.
    GridNumbersModel(const GridNumbersModel&) = delete;
    GridNumbersModel& operator=(const GridNumbersModel&) = delete;
    GridNumbersModel(GridNumbersModel&&) = delete;
    GridNumbersModel& operator=(GridNumbersModel&&) = delete;
    ~GridNumbersModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The list from `view`, marked Changed if it differs from what the document shows.
    void Fill(const Hud::GridNumbersView& view);

private:
    Gui::GuiModel m_model{std::string(GridNumbersModelName)};
    // What the document shows.
    std::vector<Hud::GridNumber> m_shown;
    std::vector<Gui::GuiRecord> m_numbers;
};

class GAME_API GridNumbersWindows
{
public:
    // The document of one skin (DocumentLayers::Open) bound to the model. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GridNumbersWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~GridNumbersWindows();
    GridNumbersWindows(const GridNumbersWindows&) = delete;
    GridNumbersWindows& operator=(const GridNumbersWindows&) = delete;
    GridNumbersWindows(GridNumbersWindows&&) = delete;
    GridNumbersWindows& operator=(GridNumbersWindows&&) = delete;

    // `view` shown, the document laid out on `canvas`.
    void Show(const Hud::GridNumbersView& view, const Render::CanvasTransform& canvas);
    // The document, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    GridNumbersWindows();

    GridNumbersModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
