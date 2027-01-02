#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ModelDocuments.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"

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
class GAME_API GridNumbersModel : public FieldsModel
{
public:
    GridNumbersModel();

    // The list from `view`, marked Changed if it differs from what the document shows.
    void Fill(const Hud::GridNumbersView& view);

private:
    // What the document shows.
    std::vector<Hud::GridNumber> m_shown;
    std::vector<Gui::GuiRecord> m_numbers;
};

class GAME_API GridNumbersWindows : public OneDocument<GridNumbersModel>
{
public:
    // The document of one skin (DocumentLayers::Open) bound to the model. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<GridNumbersWindows>, std::string> Open(Gui::GuiHost& host);

    // `view` shown, the document laid out on `canvas`.
    void Show(const Hud::GridNumbersView& view, const Render::CanvasTransform& canvas);

private:
    GridNumbersWindows() = default;
};
} // namespace Client::GameGui
