#include "Gui/GuiContext.h"

#include "Gui/GuiUnits.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/TextInputHandler.h>
#include <RmlUi/Core/Types.h>

namespace Client::Gui
{
GuiContext::GuiContext(const Rml::String& contextName, Rml::RenderManager* render, Rml::TextInputHandler* textInput,
                       Season1Services& season1)
    : Rml::Context(contextName, render, textInput), m_season1(season1)
{
}

const Render::CanvasTransform& GuiContext::Canvas() const
{
    return m_canvas;
}

void GuiContext::SetCanvas(const Render::CanvasTransform& canvas)
{
    m_canvas = canvas;
}

Season1Services& GuiContext::Season1() const
{
    return m_season1;
}

GuiUnits GuiContext::Units() const
{
    return m_units;
}

void GuiContext::SetUnits(GuiUnits units)
{
    m_units = units;
}

GuiContext* GuiContextOf(const Rml::Element& element)
{
    return dynamic_cast<GuiContext*>(element.GetContext());
}

GuiContextInstancer::GuiContextInstancer(Season1Services& season1) : m_season1(season1) {}

Rml::ContextPtr GuiContextInstancer::InstanceContext(const Rml::String& name, Rml::RenderManager* render,
                                                     Rml::TextInputHandler* textInput)
{
    // RmlUi's ownership: ReleaseContext deletes it.
    return Rml::ContextPtr(new GuiContext(name, render, textInput, m_season1));
}

void GuiContextInstancer::ReleaseContext(Rml::Context* context)
{
    delete context;
}

void GuiContextInstancer::Release() {}
} // namespace Client::Gui
