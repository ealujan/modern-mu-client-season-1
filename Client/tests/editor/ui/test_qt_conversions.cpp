#include "Ui/QtConversions.h"

#include "Session/ToolSettings.h"
#include "TopView/Image.h"

#include <QColor>
#include <QImage>
#include <QString>
#include <Qt>
#include <gtest/gtest.h>

#include <filesystem>

namespace
{
TEST(QtConversionsTest, AnImageKeepsItsPixels)
{
    auto source = Client::TopView::RgbaImage{2, 2, {255, 1, 2, 3, 4, 255, 6, 7, 8, 9, 255, 11, 12, 13, 14, 255}};
    const QImage image = Client::Ui::ToQImage(source);
    source.pixels[0] = 0;

    ASSERT_EQ(image.width(), 2);
    ASSERT_EQ(image.height(), 2);
    EXPECT_EQ(image.pixelColor(0, 0), QColor(255, 1, 2, 3));
    EXPECT_EQ(image.pixelColor(1, 0), QColor(4, 255, 6, 7));
    EXPECT_EQ(image.pixelColor(0, 1), QColor(8, 9, 255, 11));
    EXPECT_EQ(image.pixelColor(1, 1), QColor(12, 13, 14, 255));
}

TEST(QtConversionsTest, APathSurvivesANonAsciiName)
{
    const auto path = std::filesystem::path(u8"\u00f1and\u00fa");
    const QString text = Client::Ui::ToQString(path);

    EXPECT_EQ(text, QString::fromStdU16String(u"\u00f1and\u00fa"));
    EXPECT_EQ(Client::Ui::ToPath(text), path);
}

TEST(QtConversionsTest, ShiftAndControlMap)
{
    const auto shift = Client::Ui::ModifiersOf(Qt::ShiftModifier | Qt::AltModifier);
    EXPECT_TRUE(shift.shift);
    EXPECT_FALSE(shift.ctrl);

    const auto control = Client::Ui::ModifiersOf(Qt::ControlModifier | Qt::ShiftModifier);
    EXPECT_TRUE(control.shift);
    EXPECT_TRUE(control.ctrl);
}
} // namespace
