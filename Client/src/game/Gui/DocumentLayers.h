#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::GameGui
{
// A family's documents bound to one model, each drawn at its own point of the frame, from one skin: a skin brings a
// family whole or not at all (GuiHost::OpenSet). The model outlives them. The bar's four documents, the inventory's two
// and the families after them use it: a layer is a document, in the order they are given.
class DocumentLayers;

// `documents` on `model`, to open into `layers`.
struct DocumentSet
{
    std::unique_ptr<DocumentLayers>& layers;
    Gui::GuiModel& model;
    std::span<const std::string_view> documents;
    Gui::GuiUnits units = Gui::GuiUnits::Reference;
};

class GAME_API DocumentLayers
{
public:
    // `documents` opened on `model` in `units` as one set that passes every press (GuiHost::OpenSet): the skin's when
    // it brings any of them, and then each one it lacks draws nothing and names no zone; season1's when it brings none
    // or when one of the skin's does not load. The error is that season1's do not open, and then none stays open.
    // `host` and `model` outlive the layers.
    [[nodiscard]] static Core::Expected<std::unique_ptr<DocumentLayers>, std::string>
    Open(Gui::GuiHost& host, Gui::GuiModel& model, std::span<const std::string_view> documents,
         Gui::GuiUnits units = Gui::GuiUnits::Reference, Gui::GuiDebugging debugging = Gui::GuiDebugging::Offered);
    // Each set opened, in order; the error is of the first that does not open.
    [[nodiscard]] static Core::Expected<void, std::string> OpenEach(Gui::GuiHost& host,
                                                                    std::initializer_list<DocumentSet> sets);
    // Closes them.
    ~DocumentLayers();
    DocumentLayers(const DocumentLayers&) = delete;
    DocumentLayers& operator=(const DocumentLayers&) = delete;
    DocumentLayers(DocumentLayers&&) = delete;
    DocumentLayers& operator=(DocumentLayers&&) = delete;

    // `layer`'s document laid out on `canvas` (GuiHost::Place) and updated (GuiHost::Update(window)): its zones answer
    // from now on. The others stay on the canvas they were last shown on: a family's documents may stand on several.
    void Show(std::size_t layer, const Render::CanvasTransform& canvas);
    // Each of them not on `canvas` laid out there, with what it last showed: their zones answer there from now on.
    void Place(const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(std::size_t layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // Any of them answers; a box is the first that has the zone (`index` -1 for a zone that is not one of a list, or
    // for any of its items).
    [[nodiscard]] bool InZone(std::string_view zone, int index = -1) const;
    [[nodiscard]] std::optional<Gui::GuiBox> ZoneBox(std::string_view zone, int index = -1) const;
    // The layer's own document's: windows that name the same zone (two windows' `close`) do not answer for each other.
    [[nodiscard]] std::optional<Gui::GuiBox> ZoneBox(std::size_t layer, std::string_view zone, int index = -1) const;

private:
    explicit DocumentLayers(Gui::GuiHost& host);

    Gui::GuiHost& m_host;
    std::vector<Gui::WindowId> m_windows;
};
} // namespace Client::GameGui
