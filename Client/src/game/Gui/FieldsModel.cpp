#include "Gui/FieldsModel.h"

#include "Gui/GuiModel.h"

#include <string>
#include <string_view>

namespace Client::GameGui
{
FieldsModel::FieldsModel(std::string_view name) : m_model(std::string(name)) {}

Gui::GuiModel& FieldsModel::Model()
{
    return m_model;
}

const Gui::GuiModel& FieldsModel::Model() const
{
    return m_model;
}
} // namespace Client::GameGui
