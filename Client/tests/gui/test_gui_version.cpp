#include "Gui/GuiVersion.h"

#include <gtest/gtest.h>

namespace Client::Gui
{
TEST(GuiVersionTest, RmlUiIsTheBaselinesVersion)
{
    EXPECT_TRUE(RmlUiVersion().starts_with("6.3"));
}
} // namespace Client::Gui
