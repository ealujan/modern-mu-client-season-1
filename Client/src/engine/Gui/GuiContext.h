#pragma once

#include "Gui/GuiUnits.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ContextInstancer.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/TextInputHandler.h>
#include <RmlUi/Core/Types.h>

// The host's RmlUi contexts, one per window. Each also knows the canvas its window stands on and the host's season1
// services, which the season1 elements read when they draw: they reach them through their document's context.
namespace Client::Gui
{
class GuiContext final : public Rml::Context
{
public:
    GuiContext(const Rml::String& contextName, Rml::RenderManager* render, Rml::TextInputHandler* textInput,
               Season1Services& season1);

    [[nodiscard]] const Render::CanvasTransform& Canvas() const;
    void SetCanvas(const Render::CanvasTransform& canvas);
    [[nodiscard]] Season1Services& Season1() const;
    // What one dp of its window's document is (GuiHost::Open's units).
    [[nodiscard]] GuiUnits Units() const;
    void SetUnits(GuiUnits units);

private:
    Render::CanvasTransform m_canvas;
    GuiUnits m_units = GuiUnits::Reference;
    Season1Services& m_season1;
};

// The host's context of `element`'s document; none for an element outside one.
[[nodiscard]] GuiContext* GuiContextOf(const Rml::Element& element);

// Rml::Factory's maker of the host's contexts. The host owns it and keeps it until after Rml::Shutdown.
class GuiContextInstancer final : public Rml::ContextInstancer
{
public:
    explicit GuiContextInstancer(Season1Services& season1);

    Rml::ContextPtr InstanceContext(const Rml::String& name, Rml::RenderManager* render,
                                    Rml::TextInputHandler* textInput) override;
    void ReleaseContext(Rml::Context* context) override;
    // RmlUi's call to an instancer it owns: the host owns this one.
    void Release() override;

private:
    Season1Services& m_season1;
};
} // namespace Client::Gui
