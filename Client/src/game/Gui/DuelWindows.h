#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/ModelDocuments.h"
#include "Render/CanvasTransform.h"
#include "Social/DuelView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>

// The duel's season1 documents (interface step 6, family 4a): duelo-marcador.rml (stage 14, the score on the Hud's top)
// and duelo.rml (the request), bound to one model "duel" that holds a Social::DuelView. The documents take no input:
// the game keeps every press, and asks the request's zones (InZone) where its step once compared the mouse with a
// rectangle.
namespace Client::GameGui
{
inline constexpr std::string_view DuelModelName = "duel";
// The duel's documents, one for each Social::DuelLayer in its order.
inline constexpr std::array<std::string_view, 2> DuelDocuments{"duelo-marcador", "duelo"};

// What the documents show of the duel: the fields as they read them.
struct DuelFields
{
    bool scoreShown = false;
    float scoreCenter = 0.0f;
    std::string heroName;
    std::string rivalName;
    std::string heroPoints;
    std::string rivalPoints;
    bool requestShown = false;
    std::string requestName;
    std::string requestLine0;
    std::string requestLine1;
    bool yesHovered = false;
    bool noHovered = false;
};

// The model "duel": each field of a Social::DuelView under its name (score.center is scoreCenter, request.lines[i] is
// requestLine<i>), the scores as text. Its zones are the request's places the game asks about (contracts.md).
class GAME_API DuelModel : public FieldsModel
{
public:
    DuelModel();

    // The layer's fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(Social::DuelLayer layer, const Social::DuelView& view);

private:
    // What the documents show.
    DuelFields m_shown;
};

class GAME_API DuelWindows : public LayeredDocuments<DuelModel, Social::DuelLayer>
{
public:
    // The two duel documents of one skin (DocumentLayers::Open) bound to one model "duel". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<DuelWindows>, std::string> Open(Gui::GuiHost& host);

    // The layer's fields from `view` (Changed for what differs), the layer's document laid out on `canvas` and
    // updated: its zones answer from now on.
    void Show(Social::DuelLayer layer, const Social::DuelView& view, const Render::CanvasTransform& canvas);
    // Both documents laid out on `canvas`, with what they last showed.
    void Place(const Render::CanvasTransform& canvas);
    // Whether the mouse is in the request's zone: `duelo`, `si` or `no`.
    [[nodiscard]] bool InZone(std::string_view zone) const;

private:
    DuelWindows() = default;
};
} // namespace Client::GameGui
