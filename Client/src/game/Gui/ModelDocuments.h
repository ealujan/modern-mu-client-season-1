#pragma once

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
// A family's documents, of one skin, bound to its one model and closed with it. `Model` is a FieldsModel.
template <typename Model> class ModelDocuments
{
public:
    ModelDocuments(const ModelDocuments&) = delete;
    ModelDocuments& operator=(const ModelDocuments&) = delete;
    ModelDocuments(ModelDocuments&&) = delete;
    ModelDocuments& operator=(ModelDocuments&&) = delete;

protected:
    ModelDocuments() = default;
    ~ModelDocuments() = default;

    // `family` with its documents open (DocumentLayers::Open). `host` outlives it.
    template <typename Family>
    [[nodiscard]] static Core::Expected<std::unique_ptr<Family>, std::string>
    Opened(std::unique_ptr<Family> family, Gui::GuiHost& host, std::span<const std::string_view> documents)
    {
        auto layers = DocumentLayers::Open(host, family->m_model.Model(), documents);
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        family->m_layers = std::move(layers).Value();
        return family;
    }

    // Before the layers, which read it.
    Model m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};

// The family of one document.
template <typename Model> class OneDocument : public ModelDocuments<Model>
{
public:
    // The document, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        this->m_layers->Draw(0, canvas, list);
    }

protected:
    OneDocument() = default;
    ~OneDocument() = default;

    // The model filled with `view` and the document laid out on `canvas`: its zones answer from now on.
    template <typename View> void Lay(const View& view, const Render::CanvasTransform& canvas)
    {
        this->m_model.Fill(view);
        this->m_layers->Show(0, canvas);
    }
};

// The family whose documents are the values of `Layer`, in their order.
template <typename Model, typename Layer> class LayeredDocuments : public ModelDocuments<Model>
{
public:
    // The layer's document, as last shown, into `list`.
    void Draw(Layer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        this->m_layers->Draw(IndexOf(layer), canvas, list);
    }

protected:
    LayeredDocuments() = default;
    ~LayeredDocuments() = default;

    [[nodiscard]] static constexpr std::size_t IndexOf(Layer layer)
    {
        return static_cast<std::size_t>(layer);
    }

    // The model's `layer` filled with `view` and its document laid out on `canvas`: its zones answer from now on.
    template <typename View> void Lay(Layer layer, const View& view, const Render::CanvasTransform& canvas)
    {
        this->m_model.Fill(layer, view);
        this->m_layers->Show(IndexOf(layer), canvas);
    }
};
} // namespace Client::GameGui
