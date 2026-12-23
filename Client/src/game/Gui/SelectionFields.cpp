#include "Gui/SelectionFields.h"

#include "FrontEnd/SelectionViews.h"
#include "Gui/FrontEndFields.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace Client::GameGui
{
std::string_view KindOf(FrontEnd::BalloonNameKind kind)
{
    switch (kind)
    {
    case FrontEnd::BalloonNameKind::Ctl01:
        return "ctl01";
    case FrontEnd::BalloonNameKind::Ctl12:
        return "ctl12";
    case FrontEnd::BalloonNameKind::Ctl04:
        return "ctl04";
    case FrontEnd::BalloonNameKind::Ctl08Or20:
        return "ctl08-20";
    case FrontEnd::BalloonNameKind::Plain:
        return "normal";
    }
    return "normal";
}

SelectionBarFields FrontEndFields<FrontEnd::SelectionBarView>::Of(const FrontEnd::SelectionBarView& view)
{
    return SelectionBarFields{.left = view.left,
                              .top = view.top,
                              .width = view.width,
                              .create = FieldsOf(view.create),
                              .menu = FieldsOf(view.menu),
                              .connect = FieldsOf(view.connect),
                              .remove = FieldsOf(view.remove),
                              .serverNotice = view.serverNotice,
                              .rightText = view.rightText,
                              .blocked0 = view.blockedLines[0],
                              .blocked1 = view.blockedLines[1]};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::SelectionBarView>::Zones()
{
    static constexpr std::array<std::string_view, 5> Names{"bar", "create", "menu", "connect", "delete"};
    return Names;
}

CreateBaseFields FrontEndFields<FrontEnd::CreateBaseView>::Of(const FrontEnd::CreateBaseView& /*view*/)
{
    return {};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::CreateBaseView>::Zones()
{
    return {};
}

CreateFields FrontEndFields<FrontEnd::CreateView>::Of(const FrontEnd::CreateView& view)
{
    CreateFields fields;
    fields.left = view.left;
    fields.top = view.top;
    fields.attributesHeight = view.attributesHeight;
    for (std::size_t index = 0; index < view.classes.size(); ++index)
        fields.classes[index] = FieldsOf(view.classes[index]);
    fields.ok = FieldsOf(view.ok);
    fields.cancel = FieldsOf(view.cancel);
    int row = 0;
    for (const FrontEnd::CreateAttribute& attribute : view.attributes)
        fields.attributes.push_back({.value = attribute.value, .label = attribute.label, .row = row++});
    if (!view.description.empty())
        fields.description0 = view.description[0];
    if (view.description.size() > 1)
        fields.description1 = view.description[1];
    fields.name = view.name;
    fields.nameLeft = view.nameLeft;
    fields.nameTop = view.nameTop;
    fields.nameColumns = view.nameColumns;
    return fields;
}

std::span<const std::string_view> FrontEndFields<FrontEnd::CreateView>::Zones()
{
    static constexpr std::array<std::string_view, 4> Names{"class", "ok", "cancel", "vista"};
    return Names;
}

BalloonsFields FrontEndFields<FrontEnd::BalloonsView>::Of(const FrontEnd::BalloonsView& view)
{
    BalloonsFields fields;
    for (const FrontEnd::BalloonView& balloon : view.balloons)
    {
        if (!balloon.shown)
            continue;
        fields.balloons.push_back({.boxLeft = balloon.boxLeft,
                                   .boxTop = balloon.boxTop,
                                   .left = balloon.left,
                                   .top = balloon.top,
                                   .name = balloon.name,
                                   .nameKind = std::string(KindOf(balloon.nameKind)),
                                   .guild = balloon.guild,
                                   .classAndLevel = balloon.classAndLevel,
                                   .extraLines = balloon.extraLines,
                                   .extra0 = balloon.extra[0],
                                   .extra1 = balloon.extra[1],
                                   .extra2 = balloon.extra[2]});
    }
    return fields;
}

std::span<const std::string_view> FrontEndFields<FrontEnd::BalloonsView>::Zones()
{
    return {};
}
} // namespace Client::GameGui
