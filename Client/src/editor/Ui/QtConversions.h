#pragma once

#include <QImage>
#include <QPointF>
#include <QString>
#include <Qt>

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <filesystem>

namespace Client::Session
{
struct Modifiers;
}

namespace Client::Tools
{
enum class ToolError : std::uint8_t;
}

namespace Client::TopView
{
struct RgbaImage;
}

namespace Client::Ui
{
inline constexpr char ModelMimeType[] = "application/x-muworld-model";
inline constexpr char MonsterMimeType[] = "application/x-muworld-monster";

[[nodiscard]] QImage ToQImage(const TopView::RgbaImage& image);
[[nodiscard]] glm::vec2 ToGlm(QPointF point);
[[nodiscard]] QPointF ToQt(glm::vec2 point);
[[nodiscard]] QString ToQString(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path ToPath(const QString& text);
[[nodiscard]] Session::Modifiers ModifiersOf(Qt::KeyboardModifiers modifiers);
[[nodiscard]] QString ToolErrorText(Tools::ToolError error);
} // namespace Client::Ui
