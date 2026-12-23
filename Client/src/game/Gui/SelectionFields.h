#pragma once

#include "FrontEnd/SelectionViews.h"
#include "GameApi.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// How the selection's views reach their documents (front end Task 6), as FrontEndFields.h does for the login's: each
// view's fields under the names the documents read, a button's state and a balloon's name as the words a skin colours.
// The Esc window and the notice of the selection are the login's views, with the login's fields.
namespace Client::GameGui
{
// ctl01, ctl12, ctl04, ctl08-20 or normal: 0x63cc60's test of the CtlCode that picked the name's colour.
[[nodiscard]] GAME_API std::string_view KindOf(FrontEnd::BalloonNameKind kind);

// ---- the selection's bar (seleccion): model "selection".
struct SelectionBarFields
{
    int left = 0;
    int top = 0;
    int width = 0;
    ButtonFields create, menu, connect, remove;
    std::string serverNotice, rightText;
    std::string blocked0, blocked1;
};

template <> struct FrontEndFields<FrontEnd::SelectionBarView>
{
    using Fields = SelectionBarFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::SelectionBarView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        static const ButtonNames create("create");
        static const ButtonNames menu("menu");
        static const ButtonNames connect("connect");
        static const ButtonNames remove("delete");
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        EachButtonField(create, shown.create, view.create, visit);
        EachButtonField(menu, shown.menu, view.menu, visit);
        EachButtonField(connect, shown.connect, view.connect, visit);
        EachButtonField(remove, shown.remove, view.remove, visit);
        visit("serverNotice", shown.serverNotice, view.serverNotice);
        visit("rightText", shown.rightText, view.rightText);
        visit("blocked0", shown.blocked0, view.blocked0);
        visit("blocked1", shown.blocked1, view.blocked1);
    }
};

// ---- the create window's base (crear-fondo): model "createBase". It has no fields.
struct CreateBaseFields
{
};

template <> struct FrontEndFields<FrontEnd::CreateBaseView>
{
    using Fields = CreateBaseFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::CreateBaseView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit>
    static void Each(Fields& /*shown*/, const Fields& /*view*/, Lists& /*lists*/, Visit& /*visit*/)
    {
    }
};

// ---- the create window (crear): model "create".
struct CreateAttributeItem
{
    std::string value;
    std::string label;
    int row = 0;
};

struct CreateFields
{
    int left = 0;
    int top = 0;
    int attributesHeight = 0;
    std::array<ButtonFields, FrontEnd::CreatableClassCount> classes;
    ButtonFields ok, cancel;
    std::vector<CreateAttributeItem> attributes;
    std::string description0, description1;
    std::string name;
    int nameLeft = 0;
    int nameTop = 0;
    int nameColumns = 0;
};

template <> struct FrontEndFields<FrontEnd::CreateView>
{
    using Fields = CreateFields;
    struct Lists
    {
        std::vector<Gui::GuiRecord> attributes;
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::CreateView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    struct EachAttribute
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("value", shown.value, view.value);
            visit("label", shown.label, view.label);
            visit("row", shown.row, view.row);
        }
    };

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& lists, Visit& visit)
    {
        static const std::array<ButtonNames, FrontEnd::CreatableClassCount> classes{
            ButtonNames("class0"), ButtonNames("class1"), ButtonNames("class2"), ButtonNames("class3"),
            ButtonNames("class4")};
        static const ButtonNames ok("ok");
        static const ButtonNames cancel("cancel");
        const FieldList<CreateAttributeItem, EachAttribute> attributes{
            .shown = shown.attributes, .records = lists.attributes, .each = {}};
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("attributesHeight", shown.attributesHeight, view.attributesHeight);
        for (std::size_t index = 0; index < classes.size(); ++index)
            EachButtonField(classes[index], shown.classes[index], view.classes[index], visit);
        EachButtonField(ok, shown.ok, view.ok, visit);
        EachButtonField(cancel, shown.cancel, view.cancel, visit);
        visit("attributes", attributes, view.attributes);
        visit("description0", shown.description0, view.description0);
        visit("description1", shown.description1, view.description1);
        visit("name", shown.name, view.name);
        visit("nameLeft", shown.nameLeft, view.nameLeft);
        visit("nameTop", shown.nameTop, view.nameTop);
        visit("nameColumns", shown.nameColumns, view.nameColumns);
    }
};

// ---- the balloons over the characters (globos-seleccion): model "balloons".
struct BalloonItem
{
    int boxLeft = 0;
    int boxTop = 0;
    int left = 0;
    int top = 0;
    std::string name;
    std::string nameKind = "normal";
    std::string guild;
    std::string classAndLevel;
    bool extraLines = false;
    std::string extra0, extra1, extra2;
};

struct BalloonsFields
{
    std::vector<BalloonItem> balloons;
};

template <> struct FrontEndFields<FrontEnd::BalloonsView>
{
    using Fields = BalloonsFields;
    struct Lists
    {
        std::vector<Gui::GuiRecord> balloons;
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::BalloonsView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    struct EachBalloon
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("boxLeft", shown.boxLeft, view.boxLeft);
            visit("boxTop", shown.boxTop, view.boxTop);
            visit("left", shown.left, view.left);
            visit("top", shown.top, view.top);
            visit("name", shown.name, view.name);
            visit("nameKind", shown.nameKind, view.nameKind);
            visit("guild", shown.guild, view.guild);
            visit("classAndLevel", shown.classAndLevel, view.classAndLevel);
            visit("extraLines", shown.extraLines, view.extraLines);
            visit("extra0", shown.extra0, view.extra0);
            visit("extra1", shown.extra1, view.extra1);
            visit("extra2", shown.extra2, view.extra2);
        }
    };

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& lists, Visit& visit)
    {
        const FieldList<BalloonItem, EachBalloon> balloons{
            .shown = shown.balloons, .records = lists.balloons, .each = {}};
        visit("balloons", balloons, view.balloons);
    }
};
} // namespace Client::GameGui
