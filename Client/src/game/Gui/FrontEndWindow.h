#pragma once

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/ViewFields.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
// One front-end window: its document (the skin's, or season1's) on a model of its own that holds the fields of a View
// (FrontEndFields), filled at the point of the frame where the window is drawn. The model outlives the document. The
// document takes no input: the game keeps every press, and reads the window's places back from its zones (Zones).
template <typename View> class FrontEndWindow
{
public:
    // The document `document` opened on a model called `model` in `units`; `host` outlives the window.
    [[nodiscard]] static Core::Expected<std::unique_ptr<FrontEndWindow>, std::string>
    Open(Gui::GuiHost& host, std::string_view document, std::string_view model, Gui::GuiUnits units)
    {
        std::unique_ptr<FrontEndWindow> window(new FrontEndWindow(model));
        const std::array<std::string_view, 1> documents{document};
        auto layers = DocumentLayers::Open(host, window->m_model, documents, units);
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        window->m_layers = std::move(layers).Value();
        return window;
    }

    FrontEndWindow(const FrontEndWindow&) = delete;
    FrontEndWindow& operator=(const FrontEndWindow&) = delete;
    FrontEndWindow(FrontEndWindow&&) = delete;
    FrontEndWindow& operator=(FrontEndWindow&&) = delete;
    ~FrontEndWindow() = default;

    // The view's fields (Changed for what differs from what the document shows), the document laid out on `canvas` and
    // updated: its zones answer from now on.
    void Show(const View& view, const Render::CanvasTransform& canvas)
    {
        FieldFiller fill(m_model);
        const Fields fields = Traits::Of(view);
        Traits::Each(m_shown, fields, m_lists, fill);
        m_layers->Show(0, canvas);
        m_everShown = true;
    }

    // The document, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        m_layers->Draw(0, canvas, list);
    }

    // The zones as the last layout left them, each side truncated to whole pixels as the original's integers are; none
    // for a zone the document lacks or hides. The function reads this window: clear it from the window that holds it
    // before this one goes.
    [[nodiscard]] Ui::WindowZones Zones() const
    {
        return [this](std::string_view zone, int index) -> std::optional<Ui::Rect>
        {
            // A document never shown has no layout of the view's: the window keeps its original box.
            if (!m_everShown)
                return std::nullopt;
            const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(zone, index);
            if (!box.has_value())
                return std::nullopt;
            const int left = Math::Truncate(box->left);
            const int top = Math::Truncate(box->top);
            return Ui::Rect{.x = left,
                            .y = top,
                            .width = Math::Truncate(box->right) - left,
                            .height = Math::Truncate(box->bottom) - top};
        };
    }

    // The model, for the contracts.
    [[nodiscard]] const Gui::GuiModel& Model() const
    {
        return m_model;
    }

private:
    using Traits = FrontEndFields<View>;
    using Fields = typename Traits::Fields;

    explicit FrontEndWindow(std::string_view model) : m_model(std::string(model))
    {
        FieldBinder bind(m_model);
        Traits::Each(m_shown, m_shown, m_lists, bind);
        for (const std::string_view zone : Traits::Zones())
            m_model.Zone(std::string(zone));
    }

    // Before the layers, which read them.
    Gui::GuiModel m_model;
    Fields m_shown;
    typename Traits::Lists m_lists;
    std::unique_ptr<DocumentLayers> m_layers;
    bool m_everShown = false;
};
} // namespace Client::GameGui
