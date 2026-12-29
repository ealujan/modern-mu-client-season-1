#include "Gui/CrywolfWindows.h"
#include "Gui/CrywolfModel.h"

#include "Assets/TextureSets.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/Crywolf/CrywolfFill.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "Ui/ZenText.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Events::Crywolf::CrywolfLayer;

// The banners' art counts from 0x6b6 and the ranks' letters from 0x6d2, in the game's texture slots.
constexpr std::int32_t BannerSlot = 0x6b6;
constexpr std::int32_t RankSlot = 0x6d2;
constexpr std::int32_t DigitSlot = 0x6d7;

// The art of a slot of Crywolf's set, or none.
std::string ArtOfSlot(std::int32_t slot)
{
    const auto found =
        std::ranges::find_if(Assets::CrywolfTextureSet, [slot](const auto& entry) { return entry.slot == slot; });
    if (found == Assets::CrywolfTextureSet.end())
        return {};
    std::string path = "Data/" + std::string(found->path);
    std::ranges::replace(path, '\\', '/');
    return path;
}

std::string ArtOfAltar(std::string_view kind)
{
    if (kind == "altar-1")
        return ArtOfSlot(0x6bd);
    if (kind == "altar-2")
        return ArtOfSlot(0x6be);
    if (kind == "contratado-1")
        return ArtOfSlot(0x6cd);
    if (kind == "contratado-2")
        return ArtOfSlot(0x6ce);
    return kind == "contratado" ? ArtOfSlot(0x6cf) : std::string();
}

// The ranks' letters as text, in their art's order.
std::string LetterOfRank(std::int32_t rank)
{
    constexpr std::string_view Letters = "DCBAS";
    if (rank < 0 || static_cast<std::size_t>(rank) >= Letters.size())
        return {};
    return std::string(1, Letters[static_cast<std::size_t>(rank)]);
}

// The nine digits, the lowest first, as one number.
std::string ExperienceText(const std::array<std::int32_t, 9>& digits)
{
    std::uint32_t value = 0;
    for (const std::int32_t digit : std::views::reverse(digits))
        value = value * 10 + static_cast<std::uint32_t>(digit);
    return Ui::FormatZen(value);
}

constexpr auto EachPlace = [](auto& item, const CrywolfPlaceItem& other, auto& visit)
{
    visit("top", item.top, other.top);
    visit("place", item.place, other.place);
    visit("name", item.name, other.name);
    visit("className", item.className, other.className);
    visit("points", item.points, other.points);
};

template <typename Visit>
void EachResultField(CrywolfFields& shown, const CrywolfFields& view, std::vector<Gui::GuiRecord>& records,
                     Visit& visit)
{
    visit("resultsShown", shown.resultsShown, view.resultsShown);
    visit("header0", shown.headers[0], view.headers[0]);
    visit("header1", shown.headers[1], view.headers[1]);
    visit("header2", shown.headers[2], view.headers[2]);
    visit("header3", shown.headers[3], view.headers[3]);
    visit("places", FieldList<CrywolfPlaceItem, decltype(EachPlace)>{shown.places, records, EachPlace}, view.places);
    visit("result", shown.result, view.result);
    visit("line0", shown.lines[0], view.lines[0]);
    visit("line1", shown.lines[1], view.lines[1]);
    visit("resultButton", shown.resultButton, view.resultButton);
}

template <typename Visit> void EachNoticeField(CrywolfFields& shown, const CrywolfFields& view, Visit& visit)
{
    visit("noticeShown", shown.noticeShown, view.noticeShown);
    visit("bannerArt", shown.bannerArt, view.bannerArt);
    visit("bannerLeft", shown.bannerLeft, view.bannerLeft);
    visit("bannerTint", shown.bannerTint, view.bannerTint);
    visit("rankLeft", shown.rankLeft, view.rankLeft);
    visit("rankArrived", shown.rankArrived, view.rankArrived);
    visit("rankArt", shown.rankArt, view.rankArt);
    visit("digitArts", shown.digitArts, view.digitArts);
    visit("rankLetter", shown.rankLetter, view.rankLetter);
    visit("experience", shown.experience, view.experience);
}

template <typename Visit> void EachDefenseField(CrywolfFields& shown, const CrywolfFields& view, Visit& visit)
{
    visit("defense", shown.defense, view.defense);
    visit("decorationTop", shown.decorationTop, view.decorationTop);
    visit("altar0", shown.altars[0], view.altars[0]);
    visit("altar1", shown.altars[1], view.altars[1]);
    visit("altar2", shown.altars[2], view.altars[2]);
    visit("altar3", shown.altars[3], view.altars[3]);
    visit("altar4", shown.altars[4], view.altars[4]);
    visit("counted", shown.counted, view.counted);
    visit("monsters", shown.monsters, view.monsters);
    visit("count", shown.count, view.count);
    visit("bossShown", shown.bossShown, view.bossShown);
    visit("boss", shown.boss, view.boss);
    visit("bossWidth", shown.bossWidth, view.bossWidth);
    visit("bossUv", shown.bossUv, view.bossUv);
    visit("minutes", shown.minutes, view.minutes);
    visit("seconds", shown.seconds, view.seconds);
    visit("alarm", shown.alarm, view.alarm);
    visit("lightWidth", shown.lightWidth, view.lightWidth);
    visit("lightUv", shown.lightUv, view.lightUv);
    visit("tips", shown.tips, view.tips);
}

template <typename Visit>
void EachStateField(CrywolfFields& shown, const CrywolfFields& view, std::vector<Gui::GuiRecord>& records, Visit& visit)
{
    EachResultField(shown, view, records, visit);
    EachNoticeField(shown, view, visit);
    EachDefenseField(shown, view, visit);
}

template <typename Visit>
void EachContractField(CrywolfContractFields& shown, const CrywolfContractFields& view, Visit& visit)
{
    visit("contractShown", shown.contractShown, view.contractShown);
    visit("question", shown.question, view.question);
    visit("firstButton", shown.firstButton, view.firstButton);
    visit("secondButton", shown.secondButton, view.secondButton);
    visit("first", shown.first, view.first);
    visit("second", shown.second, view.second);
    visit("contractText", shown.contractText, view.contractText);
    visit("firstTop", shown.firstTop, view.firstTop);
    visit("secondTop", shown.secondTop, view.secondTop);
    visit("contractTint", shown.contractTint, view.contractTint);
    visit("contractBlend", shown.contractBlend, view.contractBlend);
    visit("contractFont", shown.contractFont, view.contractFont);
}

void TakeTheResults(CrywolfFields& fields, const Events::Crywolf::CrywolfView& view)
{
    fields.resultsShown = view.resultsShown;
    fields.headers = view.headers;
    for (const Events::Crywolf::CrywolfPlaceView& place : view.places)
        fields.places.push_back({.top = place.top,
                                 .place = place.place,
                                 .name = place.name,
                                 .className = place.className,
                                 .points = place.points});
    fields.result = view.result;
    fields.lines = view.lines;
    fields.resultButton = view.resultButton;
}

void TakeTheNotice(CrywolfFields& fields, const Events::Crywolf::CrywolfView& view)
{
    fields.noticeShown = view.noticeShown;
    if (!view.noticeShown)
        return;
    fields.bannerArt = ArtOfSlot(BannerSlot + view.banner);
    fields.bannerLeft = view.bannerLeft;
    fields.bannerTint = std::format("1 1 1 {}", view.bannerAlpha);
    fields.rankLeft = view.rankLeft;
    fields.rankArrived = view.rankArrived;
    if (!view.rankArrived)
        return;
    fields.rankArt = ArtOfSlot(RankSlot + view.rank);
    for (const std::int32_t digit : view.digits)
        fields.digitArts.push_back(ArtOfSlot(DigitSlot + digit));
    fields.rankLetter = LetterOfRank(view.rank);
    fields.experience = ExperienceText(view.digits);
}

void TakeTheDefense(CrywolfFields& fields, const Events::Crywolf::CrywolfView& view)
{
    fields.defense = view.defense;
    fields.decorationTop = view.decorationTop;
    for (std::size_t altar = 0; altar < fields.altars.size(); ++altar)
        fields.altars[altar] = ArtOfAltar(view.altars[altar]);
    fields.counted = view.counted;
    fields.monsters = view.monsters;
    fields.count = view.count;
    fields.bossShown = view.bossShown;
    fields.boss = view.boss;
    fields.bossWidth = view.bossWidth;
    fields.bossUv = std::format("0 0 {} 1", view.bossDu);
    fields.minutes = view.minutes;
    fields.seconds = view.seconds;
    fields.alarm = view.alarm;
    fields.lightWidth = view.lightWidth;
    fields.lightUv = std::format("0 0 {} 0.9375", view.lightDu);
    fields.tips = view.tips;
}

CrywolfContractFields FieldsOf(const Events::Crywolf::CrywolfContractView& view)
{
    return {.contractShown = true,
            .question = view.kind == "pregunta",
            .firstButton = view.buttons[0],
            .secondButton = view.buttons[1],
            .first = view.lines[0],
            .second = view.lines[1],
            .contractText = view.textNumber,
            .firstTop = view.lineTops[0],
            .secondTop = view.lineTops[1],
            .contractTint = view.tint,
            .contractBlend = view.blend,
            .contractFont = std::string(FontNameOf(view.font))};
}
} // namespace

CrywolfModel::CrywolfModel()
{
    FieldBinder bind(m_model);
    EachStateField(m_shown, m_shown, m_records, bind);
    EachContractField(m_contract, m_contract, bind);
    m_model.Zone(std::string(Events::Crywolf::ConfirmZone));
    m_model.Zone(std::string(Events::Crywolf::RefuseZone));
    m_model.Zone(std::string(Events::Crywolf::AcceptZone));
}

Gui::GuiModel& CrywolfModel::Model()
{
    return m_model;
}

bool CrywolfModel::Fill(CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views)
{
    FieldFiller fill(m_model);
    if (layer == CrywolfLayer::Contract)
    {
        if (views.contract == nullptr)
            return false;
        EachContractField(m_contract, FieldsOf(*views.contract), fill);
        return true;
    }
    if (views.state == nullptr)
        return false;
    CrywolfFields fields;
    TakeTheResults(fields, *views.state);
    TakeTheNotice(fields, *views.state);
    TakeTheDefense(fields, *views.state);
    EachStateField(m_shown, fields, m_records, fill);
    return true;
}

CrywolfWindows::CrywolfWindows() : m_model(std::make_unique<CrywolfModel>()) {}

CrywolfWindows::~CrywolfWindows() = default;

Core::Expected<std::unique_ptr<CrywolfWindows>, std::string> CrywolfWindows::Open(Gui::GuiHost& host, Core::Log& log)
{
    std::unique_ptr<CrywolfWindows> windows(new CrywolfWindows());
    windows->m_log = &log;
    auto layers = DocumentLayers::Open(host, windows->m_model->Model(), CrywolfDocumentNames);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

bool CrywolfWindows::Show(CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views,
                          const Render::CanvasTransform& canvas)
{
    if (!m_model->Fill(layer, views))
    {
        m_log->Warning("the Crywolf documents have no view for layer {}", static_cast<int>(layer));
        return false;
    }
    m_layers->Show(static_cast<std::size_t>(layer), canvas);
    return true;
}

void CrywolfWindows::Draw(CrywolfLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(layer), canvas, list);
}

std::optional<Ui::Rect> CrywolfWindows::Zone(CrywolfLayer layer, std::string_view zone, int index) const
{
    const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(static_cast<std::size_t>(layer), zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace Client::GameGui
