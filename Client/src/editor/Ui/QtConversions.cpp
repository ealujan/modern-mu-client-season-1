#include "Ui/QtConversions.h"

#include "Core/PathText.h"
#include "Session/ToolSettings.h"
#include "Tools/Brush.h"
#include "TopView/Image.h"

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QString>
#include <Qt>

#include <glm/ext/vector_float2.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace Client::Ui
{
QImage ToQImage(const TopView::RgbaImage& image)
{
    constexpr std::size_t Channels = 4;
    if (image.width <= 0 || image.height <= 0 ||
        image.pixels.size() / Channels / static_cast<std::size_t>(image.width) < static_cast<std::size_t>(image.height))
    {
        return {};
    }
    const QImage pixels(image.pixels.data(), image.width, image.height, QImage::Format_RGBA8888);
    return pixels.copy();
}

glm::vec2 ToGlm(QPointF point)
{
    return {static_cast<float>(point.x()), static_cast<float>(point.y())};
}

QPointF ToQt(glm::vec2 point)
{
    return {point.x, point.y};
}

QString ToQString(const std::filesystem::path& path)
{
    const std::string utf8 = Core::PathText(path);
    return QString::fromStdString(utf8);
}

std::filesystem::path ToPath(const QString& text)
{
    const QByteArray utf8 = text.toUtf8();
    return Core::PathFromUtf8(std::string_view(utf8.constData(), static_cast<std::size_t>(utf8.size())))
        .value_or(std::filesystem::path());
}

Session::Modifiers ModifiersOf(Qt::KeyboardModifiers modifiers)
{
    return {.shift = modifiers.testFlag(Qt::ShiftModifier), .ctrl = modifiers.testFlag(Qt::ControlModifier)};
}

QString ToolErrorText(Tools::ToolError error)
{
    using Tools::ToolError;
    switch (error)
    {
    case ToolError::LayerMissing:
        return QString::fromLatin1("The required layer is missing from this world.");
    case ToolError::InvalidBrush:
        return QString::fromLatin1("The brush settings are invalid.");
    case ToolError::IndexOutOfRange:
        return QString::fromLatin1("The selected item is no longer in the document.");
    case ToolError::OutsideTheGrid:
        return QString::fromLatin1("The position is outside the world.");
    case ToolError::NoFreeNumber:
        return QString::fromLatin1("All gate numbers are in use.");
    case ToolError::InvalidValue:
        return QString::fromLatin1("The settings are invalid for this world.");
    }
    return QString::fromLatin1("The tool could not complete the edit.");
}
} // namespace Client::Ui
