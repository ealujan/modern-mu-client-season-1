#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/WorldLabelsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Tooltips/FloorItemNames.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The season1 documents of the labels over the world (interface step 6, family 10): textos-del-mundo.rml (the 2D pass's
// stage 1), nombres.rml (stage 2) and barras-de-vida.rml (the HUD's stage 5), on the Projected canvas, bound to one
// model "worldLabels". The documents take no input.
namespace Client::GameGui
{
enum class WorldLabelLayer : std::uint8_t
{
    Texts,
    Names,
    LifeBars,
};

inline constexpr std::string_view WorldLabelsModelName = "worldLabels";
// The documents, one for each WorldLabelLayer in its order.
inline constexpr std::array<std::string_view, 3> WorldLabelDocuments{"textos-del-mundo", "nombres", "barras-de-vida"};

// The word a skin knows a floor name's kind by.
[[nodiscard]] GAME_API std::string_view KindOf(Tooltips::FloorNameKind kind);

// What the documents show of a queued text, a floor name and a life bar.
struct WorldTextFields
{
    std::string text;
    int x = 0;
    int y = 0;

    friend bool operator==(const WorldTextFields&, const WorldTextFields&) = default;
};

struct LifeBarFields
{
    float left = 0.0f;
    float top = 0.0f;
    int fill = 0;

    friend bool operator==(const LifeBarFields&, const LifeBarFields&) = default;
};

struct WorldLabelFields
{
    std::vector<WorldTextFields> texts;
    bool monsterShown = false;
    std::string monsterText;
    int monsterCenter = 0;
    std::string monsterFont = "normal";
    // The list as <mu-labels> reads it (engine's MuLabels.h): one element draws them all, since an element each costs
    // too much with the floor full.
    std::string floorNames;
    std::vector<LifeBarFields> lifeBars;
};

// The skin contract's words for the model's kinds.
inline constexpr std::string_view WorldLabelContractNotes =
    "- `texts` and `lifeBars` are lists: a document reads each item one element below its `data-for`.\n"
    "- `floorNames` is the list a `<mu-labels>` or a `<mu-names>` draws: a line a name, in the order they are drawn, "
    "with its kind, font, left, top and text apart by tabs. Each kind's colors are the rules of the element's child "
    "with that `kind`.\n"
    "- Every place is in reference units of the Projected canvas; `monsterCenter` is drawn on the `hud-top` canvas, "
    "10 units from the screen's top edge.\n"
    "- `kind` is one of `blanco`, `dorado`, `arcangel`, `excelente`, `nivel-0`, `nivel-bajo`, `nivel-medio`, "
    "`nivel-alto` or `conjunto`; `font` and `monsterFont` are `normal` or `bold`.\n"
    "- A bar's `left` and `top` are its frame's corner; `fill` is the lit width, of the bar's 50.\n"
    "- A `mu-text` or `mu-labels` with `cache=\"labels\"` keeps its letters apart from the other documents' texts: "
    "up to 256 different ones.";

// The model "worldLabels" and the fields the documents show.
class GAME_API WorldLabelsModel
{
public:
    WorldLabelsModel();
    // The model keeps pointers to the fields: it stays where it was made.
    WorldLabelsModel(const WorldLabelsModel&) = delete;
    WorldLabelsModel& operator=(const WorldLabelsModel&) = delete;
    WorldLabelsModel(WorldLabelsModel&&) = delete;
    WorldLabelsModel& operator=(WorldLabelsModel&&) = delete;
    ~WorldLabelsModel() = default;

    // Each fills its own fields and marks those that changed.
    void Fill(const Hud::WorldTextsView& view);
    void Fill(const Hud::WorldNamesView& view);
    void Fill(const Hud::LifeBarsView& view);
    [[nodiscard]] Gui::GuiModel& Model();
    [[nodiscard]] const Gui::GuiModel& Model() const;

private:
    Gui::GuiModel m_model{std::string(WorldLabelsModelName)};
    WorldLabelFields m_shown;
    std::vector<Gui::GuiRecord> m_texts;
    std::vector<Gui::GuiRecord> m_lifeBars;
};

class GAME_API WorldLabelWindows
{
public:
    // The three documents (the skin's, or season1's); `host` outlives the windows.
    [[nodiscard]] static Core::Expected<std::unique_ptr<WorldLabelWindows>, std::string> Open(Gui::GuiHost& host);

    WorldLabelWindows(const WorldLabelWindows&) = delete;
    WorldLabelWindows& operator=(const WorldLabelWindows&) = delete;
    WorldLabelWindows(WorldLabelWindows&&) = delete;
    WorldLabelWindows& operator=(WorldLabelWindows&&) = delete;
    ~WorldLabelWindows() = default;

    // Each fills the model and lays its document out on `projected`.
    void ShowTheTexts(const Hud::WorldTextsView& view, const Render::CanvasTransform& projected);
    void ShowTheNames(const Hud::WorldNamesView& view, const Render::CanvasTransform& projected);
    void ShowTheLifeBars(const Hud::LifeBarsView& view, const Render::CanvasTransform& projected);
    // The layer's document, as last shown, into `list`.
    void Draw(WorldLabelLayer layer, const Render::CanvasTransform& projected, Render::GuiDrawList& list);
    [[nodiscard]] const Gui::GuiModel& Model() const;

private:
    WorldLabelWindows() = default;

    // Before the layers, which read it.
    WorldLabelsModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
