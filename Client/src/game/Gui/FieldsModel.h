#pragma once

#include "GameApi.h"
#include "Gui/GuiModel.h"

#include <string_view>

namespace Client::GameGui
{
// A family's model, bound to the fields its own class keeps: it points at them, so it never moves.
class GAME_API FieldsModel
{
public:
    FieldsModel(const FieldsModel&) = delete;
    FieldsModel& operator=(const FieldsModel&) = delete;
    FieldsModel(FieldsModel&&) = delete;
    FieldsModel& operator=(FieldsModel&&) = delete;

    [[nodiscard]] Gui::GuiModel& Model();
    [[nodiscard]] const Gui::GuiModel& Model() const;

protected:
    explicit FieldsModel(std::string_view name);
    ~FieldsModel() = default;

    Gui::GuiModel m_model;
};
} // namespace Client::GameGui
