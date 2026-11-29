#pragma once

#include "Core/Expected.h"
#include "Session/Subscription.h"
#include "Session/ToolSettings.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Client::Session
{
class EditorSession;

[[nodiscard]] std::string_view ToolHint(ToolKind tool);

struct Preview
{
    enum class Kind : std::uint8_t
    {
        None,
        Brush,
        Rectangle,
    };

    Kind kind = Kind::None;
    glm::vec2 a{};
    glm::vec2 b{};
    float radius = 0.0f;
};

class ToolInput
{
public:
    explicit ToolInput(EditorSession& session);
    ~ToolInput();

    [[nodiscard]] ToolKind Tool() const;
    void SetTool(ToolKind tool);
    [[nodiscard]] const ToolSettings& Settings() const;
    void SetSettings(ToolSettings settings);

    Core::Expected<void, Tools::ToolError> Press(glm::vec2 point, Modifiers modifiers);
    Core::Expected<void, Tools::ToolError> Move(glm::vec2 point, Modifiers modifiers);
    Core::Expected<void, Tools::ToolError> Release(glm::vec2 point, Modifiers modifiers);
    // End an interrupted gesture without applying a release action.
    void FinishGesture();
    Core::Expected<void, Tools::ToolError> DropModel(std::int16_t type, glm::vec2 point);
    Core::Expected<void, Tools::ToolError> DropMonster(int type, glm::vec2 point);
    Core::Expected<void, Tools::ToolError> DeleteSelection();
    Core::Expected<void, Tools::ToolError> DuplicateSelection();

    [[nodiscard]] Preview PreviewAt(glm::vec2 point) const;
    [[nodiscard]] std::string_view Hint() const;

private:
    struct Gesture
    {
        glm::vec2 start{};
        Modifiers modifiers;
        Tools::Pick pick{};
        bool rectangle = false;
    };

    Tools::Pick SelectAt(glm::vec2 point, Modifiers modifiers);
    Core::Expected<void, Tools::ToolError> ReleaseSelect(const Gesture& gesture, glm::vec2 point);
    Core::Expected<void, Tools::ToolError> AppendDab(glm::vec2 point);
    Core::Expected<void, Tools::ToolError> PlaceObject(std::int16_t type, glm::vec2 point);
    Core::Expected<void, Tools::ToolError> PlaceSpawn(int type, glm::vec2 start, glm::vec2 end);
    Core::Expected<void, Tools::ToolError> PlaceGate(glm::vec2 start, glm::vec2 end);

    EditorSession& m_session;
    ToolKind m_tool = ToolKind::Select;
    ToolSettings m_settings;
    std::optional<Gesture> m_gesture;
    std::vector<glm::vec2> m_path;
    Subscription m_subscription;
};
} // namespace Client::Session
