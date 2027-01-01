#include "Gui/ViewFields.h"

#include "Render/Text/FontSet.h"

#include <string_view>

namespace Client::GameGui
{
std::string_view FontNameOf(Render::Text::FontKind font)
{
    switch (font)
    {
    case Render::Text::FontKind::Normal:
        return "normal";
    case Render::Text::FontKind::Bold:
        return "bold";
    case Render::Text::FontKind::BigBold:
        return "bigbold";
    case Render::Text::FontKind::OtherFace12:
        return "other12";
    case Render::Text::FontKind::Credits:
        return "credits";
    }
    return "normal";
}
} // namespace Client::GameGui
