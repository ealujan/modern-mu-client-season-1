#pragma once

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoadingViews.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/SelectionViews.h"
#include "Combat/DamageView.h"
#include "Gui/CastleDocuments.h"
#include "Gui/DamageWindow.h" // IWYU pragma: keep (FrontEndFields<Combat::DamageView>)
#include "Gui/SiegeDocuments.h"
#include "Gui/CrywolfWindows.h"
#include "Gui/EventNotices.h"
#include "Gui/BarWindows.h"
#include "Gui/BubbleWindows.h"
#include "Gui/CharacterWindows.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/ChatWindows.h"
#include "Gui/CommandsWindows.h"
#include "Gui/CursorWindow.h" // IWYU pragma: keep (its view's field list)
#include "Gui/DialogPanelFields.h"
#include "Gui/DialogWindows.h"
#include "Gui/DuelWindows.h"
#include "Gui/EventWindows.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GridNumbersWindows.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/GuildWindows.h"
#include "Gui/HeroNoticeWindows.h"
#include "Gui/InventoryWindows.h"
#include "Gui/KeepScreen.h"
#include "Gui/KeypadWindows.h"
#include "Gui/MapBannerWindow.h" // IWYU pragma: keep (its view's field list)
#include "Gui/MessageWindows.h"
#include "Gui/MoveFields.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/VaultWindows.h"
#include "Gui/AgreementWindows.h"
#include "Gui/PersonalShopWindows.h"
#include "Gui/TradeWindows.h"
#include "Gui/OldWindowDocuments.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Gui/PartyWindows.h"
#include "Gui/WorldLabelWindows.h"
#include "Gui/PetWindows.h"
#include "Gui/QuestWindows.h"
#include "Gui/SelectionFields.h" // IWYU pragma: keep (the selection views' field lists)
#include "Gui/TooltipWindows.h"
#include "Gui/TrainerWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/CastleModel.h"
#include "Gui/SiegeModel.h"
#include "Gui/CrywolfModel.h"
#include "Hud/MapBannerView.h"
#include "Platform/Resolution.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextBox.h"
#include "Ui/BarDragons.h"
#include "Ui/CursorView.h"
#include "Ui/DialogView.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "support/GoldenDir.h"
#include "support/LetterCount.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the tests of season1's options and of every skin share: the windows' models as their documents bind them, the
// letters that write down what they are asked to draw, and a target that counts what reaches the game.
namespace Client::GameGui
{
inline constexpr Core::PixelSize FullHd{1920, 1080};
inline constexpr std::array<Platform::Resolution, 3> Sizes{{{1280, 720}, {1600, 900}, {1920, 1080}}};
inline constexpr int FullHdSize = 2;
inline constexpr std::string_view OptionsWindow = "opciones";
inline constexpr std::string_view KeepWindow = "mantener";
inline constexpr int NormalLetter = 6;

inline OptionsView FullHdView()
{
    OptionsView view;
    view.resolution = FullHdSize;
    return view;
}

// 1920 x 1080 accepted as 1600 x 900, in the same mode.
inline ScreenChange ToSixteenByNine()
{
    return {.before = {1920, 1080}, .after = {1600, 900}, .beforeMode = 0, .afterMode = 0, .saved = {}};
}

inline std::filesystem::path InterfaceRoot()
{
    return Tests::RepoDataDir().parent_path() / "Interface";
}

// Normal letters 6 columns wide and the cell as tall as the layout's font. Writes down each text it rasterizes, which
// the host's cache asks for once, the first time a document draws it: the texts drawn, in the document's order.
class RecordingFont final : public Render::Text::IGlyphRasterizer
{
public:
    RecordingFont(const Render::ScreenLayout& layout, std::vector<std::string>& texts)
        : m_layout(layout), m_texts(texts)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return {Tests::LetterCount(text) * NormalLetter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask /*ink*/) const override
    {
        m_texts.emplace_back(text);
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<std::string>& m_texts;
};

inline Render::Frame::RasterizerFactory RecordingFonts(std::vector<std::string>& texts)
{
    return [&texts](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<RecordingFont>(layout, texts)); };
}

// The fonts a skin's mu-letter-size asks for, one column a letter so that each text is one tile of its mask: like
// RecordingFont, it writes down each text the first time a mu-text draws it, and in `ems` the em it was drawn at.
class RecordingLetters final : public Render::Text::IGlyphRasterizer
{
public:
    static constexpr std::uint8_t Inked = 0xff;

    RecordingLetters(int pixelsPerEm, std::vector<std::string>& texts, std::map<std::string, int>& ems)
        : m_pixelsPerEm(pixelsPerEm), m_texts(texts), m_ems(ems)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        return {Tests::LetterCount(text), m_pixelsPerEm};
    }

    // Every pixel inked, so that a text's texture is all its color.
    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask ink) const override
    {
        m_texts.emplace_back(text);
        m_ems[std::string(text)] = m_pixelsPerEm;
        std::ranges::fill(ink, Inked);
    }

private:
    int m_pixelsPerEm;
    std::vector<std::string>& m_texts;
    std::map<std::string, int>& m_ems;
};

inline Render::Text::SizedRasterizerFactory RecordingSizedFonts(std::vector<std::string>& texts,
                                                                std::map<std::string, int>& ems)
{
    return
        [&texts, &ems](int pixelsPerEm) -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(
            std::make_unique<RecordingLetters>(pixelsPerEm, texts, ems));
    };
}

// Counts what reaches the game.
class CountingTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& /*event*/) override
    {
        ++calls;
    }
    void SetBarDragons(Ui::BarDragons /*dragons*/) override
    {
        ++calls;
    }
    void SetVSync(bool /*on*/) override
    {
        ++calls;
    }
    void SetFpsLimit(int /*fps*/) override
    {
        ++calls;
    }
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override
    {
        ++calls;
    }
    bool SetModernGraphics(const ModernGraphics& /*graphics*/) override
    {
        ++calls;
        return graphicsLive;
    }
    bool SetSounds(bool /*on*/) override
    {
        ++calls;
        return audioLive;
    }
    bool SetMusic(bool /*on*/) override
    {
        ++calls;
        return audioLive;
    }
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return graphicsLive;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return audioLive;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return audioLive;
    }
    ScreenAnswer SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        ++calls;
        return ScreenAnswer::Changed;
    }
    void SetInterfaceSize(int /*percent*/) override
    {
        ++calls;
    }
    void SetLanguage(int /*language*/) override
    {
        ++calls;
    }

    int calls = 0;
    // What the sounds and the music answer: false when the audio started without them.
    bool audioLive = true;
    // What the experimental graphics answer: false over OpenGL.
    bool graphicsLive = true;
};

inline bool IsProblem(Core::LogLevel level)
{
    return level == Core::LogLevel::Warning || level == Core::LogLevel::Error;
}

inline std::string FileText(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

// The actions a document calls in its data-event attributes, and the statements that are not a call.
struct DocumentEvents
{
    std::vector<std::string> actions;
    std::vector<std::string> notCalls;
};

inline DocumentEvents EventsOf(const std::string& rml)
{
    static const std::regex Event(R"(data-event-[a-z]+="([^"]*)\")");
    static const std::regex Call(R"(^\s*([A-Za-z_]\w*)\s*\()");
    DocumentEvents events;
    for (auto match = std::sregex_iterator(rml.begin(), rml.end(), Event); match != std::sregex_iterator(); ++match)
    {
        std::istringstream statements((*match)[1].str());
        for (std::string statement; std::getline(statements, statement, ';');)
        {
            std::smatch call;
            if (std::regex_search(statement, call, Call))
                events.actions.push_back(call[1].str());
            else
                events.notCalls.push_back(statement);
        }
    }
    return events;
}

// A window's model as its documents bind it. A window with a document adds its row to ModelFor.
struct WindowModel
{
    explicit WindowModel(std::string name) : model(std::move(name)) {}

    // The model the window's documents bind: the bar's own, or `model`.
    Gui::GuiModel& Bound()
    {
        if (inventory.has_value())
            return inventory->Model();
        if (gridNumbers.has_value())
            return gridNumbers->Model();
        if (npcShop.has_value())
            return npcShop->Model();
        if (vault.has_value())
            return vault->Model();
        if (agreement.has_value())
            return agreement->Model();
        if (trade.has_value())
            return trade->Model();
        if (personalShop.has_value())
            return personalShop->Model();
        if (worldLabels.has_value())
            return worldLabels->Model();
        if (chaosBox.has_value())
            return chaosBox->Model();
        if (keypad.has_value())
            return keypad->Model();
        if (trainer.has_value())
            return trainer->Model();
        if (trainerBox.has_value())
            return trainerBox->Model();
        if (party.has_value())
            return party->Model();
        if (commands.has_value())
            return commands->Model();
        if (duel.has_value())
            return duel->Model();
        if (guild.has_value())
            return guild->Model();
        if (character.has_value())
            return character->Model();
        if (pet.has_value())
            return pet->Model();
        if (quest.has_value())
            return quest->Model();
        if (castle.has_value())
            return castle->Model();
        if (siege.has_value())
            return siege->Model();
        if (notices.has_value())
            return notices->Model();
        if (crywolf.has_value())
            return crywolf->Model();
        if (events.has_value())
            return events->Model();
        if (oldWindows.has_value())
            return oldWindows->Model();
        if (chatLog.has_value())
            return chatLog->Model();
        if (chatInput.has_value())
            return chatInput->Model();
        if (messages.has_value())
            return messages->Model();
        if (heroNotices.has_value())
            return heroNotices->Model();
        if (slides.has_value())
            return slides->Model();
        if (bubbles.has_value())
            return bubbles->Model();
        if (shopSigns.has_value())
            return shopSigns->Model();
        if (dialogs.has_value())
            return dialogs->Model();
        if (panels.has_value())
            return panels->Model();
        if (move.has_value())
            return move->Model();
        if (tooltip.has_value())
            return tooltip->Model();
        return bar.has_value() ? bar->Model() : model;
    }

    // The front end's window models hold their fields and lists here, which the model points into.
    std::shared_ptr<void> fields;

    Gui::GuiModel model;
    std::optional<OptionsPanel> options;
    std::optional<KeepScreen> keep;
    std::optional<BarModel> bar;
    std::optional<InventoryModel> inventory;
    std::optional<GridNumbersModel> gridNumbers;
    std::optional<NpcShopModel> npcShop;
    std::optional<VaultModel> vault;
    std::optional<AgreementModel> agreement;
    std::optional<TradeModel> trade;
    std::optional<PersonalShopModel> personalShop;
    std::optional<ChaosBoxModel> chaosBox;
    std::optional<KeypadModel> keypad;
    std::optional<TrainerModel> trainer;
    std::optional<TrainerBoxModel> trainerBox;
    std::optional<CharacterModel> character;
    std::optional<PetModel> pet;
    std::optional<QuestModel> quest;
    std::optional<PartyModel> party;
    std::optional<WorldLabelsModel> worldLabels;
    std::optional<CommandsModel> commands;
    std::optional<DuelModel> duel;
    std::optional<GuildModel> guild;
    std::optional<EventModel> events;
    std::optional<CastleModel> castle;
    std::optional<SiegeModel> siege;
    std::optional<EventNoticeModel> notices;
    std::optional<CrywolfModel> crywolf;
    std::optional<OldWindowsModel> oldWindows;
    std::optional<ChatLogModel> chatLog;
    std::optional<ChatInputModel> chatInput;
    std::optional<MessagesModel> messages;
    std::optional<HeroNoticesModel> heroNotices;
    std::optional<SlidesModel> slides;
    std::optional<BubblesModel> bubbles;
    std::optional<ShopSignsModel> shopSigns;
    std::optional<DialogModel> dialogs;
    std::optional<PanelDialogModel> panels;
    std::optional<MoveModel> move;
    std::optional<TooltipModel> tooltip;
};

// The model of a front-end window (front end Task 4): the fields of its view and the zones its document names, as
// FrontEndWindow binds them.
template <typename View, typename Fill = void (*)(typename GameGui::FrontEndFields<View>::Fields&)>
std::unique_ptr<WindowModel> FrontEndModel(std::string_view name, Fill fill = [](auto&) {})
{
    using Traits = GameGui::FrontEndFields<View>;
    struct Held
    {
        typename Traits::Fields shown;
        typename Traits::Lists lists;
    };
    auto opened = std::make_unique<WindowModel>(std::string(name));
    auto held = std::make_shared<Held>();
    GameGui::FieldBinder bind(opened->model);
    Traits::Each(held->shown, held->shown, held->lists, bind);
    for (const std::string_view zone : Traits::Zones())
        opened->model.Zone(std::string(zone));
    // A window with a size of its view the document sets a zone to (a zone of no size warns).
    fill(held->shown);
    opened->fields = std::move(held);
    return opened;
}

inline std::unique_ptr<WindowModel> ModelFor(std::string_view window, OptionsTarget& target, Core::Log& log)
{
    if (window == "entrada")
        return FrontEndModel<FrontEnd::LoginView>("login");
    if (window == "servidores")
        return FrontEndModel<FrontEnd::ServerListView>("servers");
    if (window == "barra-entrada")
        return FrontEndModel<Ui::MenuBarView>("loginBar", [](auto& fields) { fields.width = 100; });
    if (window == "creditos")
        return FrontEndModel<FrontEnd::CreditsView>("credits");
    if (window == "menu")
        return FrontEndModel<FrontEnd::EscapeView>("menu", [](auto& fields) { fields.height = 100; });
    if (window == "aviso")
        return FrontEndModel<Ui::NoticeView>("notice");
    if (window == "entrada-textos")
        return FrontEndModel<FrontEnd::LoginTextsView>("loginTexts");
    if (window == "seleccion")
        return FrontEndModel<FrontEnd::SelectionBarView>("selection", [](auto& fields) { fields.width = 100; });
    if (window == "crear-fondo")
        return FrontEndModel<FrontEnd::CreateBaseView>("createBase");
    if (window == "crear")
        return FrontEndModel<FrontEnd::CreateView>("create");
    if (window == "globos-seleccion")
        return FrontEndModel<FrontEnd::BalloonsView>("balloons");
    if (window == "cargando")
        return FrontEndModel<FrontEnd::LoadingView>("loading");
    if (window == "cargando-mundo")
        return FrontEndModel<FrontEnd::WorldLoadingView>("worldLoading");
    if (window == "danio")
        // A digit and a miss, so that a skin's element draws each of its two rectangles.
        return FrontEndModel<Combat::DamageView>(
            "damage",
            [](auto& fields)
            {
                const Render::Color white{1.0f, 1.0f, 1.0f, 1.0f};
                fields = GameGui::FrontEndFields<Combat::DamageView>::Of(
                    {.glyphs = {{.left = 10, .top = 10, .width = 16, .height = 16, .digit = 1, .tint = white},
                                {.left = 30,
                                 .top = 10,
                                 .width = 32,
                                 .height = 15,
                                 .digit = Combat::MissGlyph,
                                 .tint = white}}});
            });
    if (window == "cursor")
        return FrontEndModel<Ui::CursorView>("cursor");
    if (window == "cartel-del-mapa")
        return FrontEndModel<Hud::MapBannerView>("mapBanner");
    if (window == OptionsWindow)
    {
        auto opened = std::make_unique<WindowModel>(std::string(OptionsModelName));
        opened->options.emplace(opened->model, FullHdView(), FullHdView(), Sizes, FullHd, target, log);
        return opened;
    }
    if (window == KeepWindow)
    {
        auto opened = std::make_unique<WindowModel>(std::string(KeepScreenModelName));
        opened->keep.emplace(opened->model, ToSixteenByNine(), target, log);
        return opened;
    }
    if (std::ranges::find(BarDocuments, window) != BarDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(BarModelName));
        opened->bar.emplace();
        return opened;
    }
    if (std::ranges::find(InventoryDocuments, window) != InventoryDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(InventoryModelName));
        opened->inventory.emplace();
        return opened;
    }
    if (std::ranges::find(GridNumbersDocuments, window) != GridNumbersDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(GridNumbersModelName));
        opened->gridNumbers.emplace();
        return opened;
    }
    if (std::ranges::find(NpcShopDocuments, window) != NpcShopDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(NpcShopModelName));
        opened->npcShop.emplace();
        return opened;
    }
    if (std::ranges::find(VaultDocuments, window) != VaultDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(VaultModelName));
        opened->vault.emplace();
        return opened;
    }
    if (std::ranges::find(AgreementDocuments, window) != AgreementDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(AgreementModelName));
        opened->agreement.emplace();
        return opened;
    }
    if (std::ranges::find(TradeDocuments, window) != TradeDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(TradeModelName));
        opened->trade.emplace();
        return opened;
    }
    if (std::ranges::find(PersonalShopDocuments, window) != PersonalShopDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(PersonalShopModelName));
        opened->personalShop.emplace();
        return opened;
    }
    if (std::ranges::find(ChaosBoxDocuments, window) != ChaosBoxDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(ChaosBoxModelName));
        opened->chaosBox.emplace();
        return opened;
    }
    if (std::ranges::find(KeypadDocuments, window) != KeypadDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(KeypadModelName));
        opened->keypad.emplace();
        return opened;
    }
    if (std::ranges::find(TrainerDocuments, window) != TrainerDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(TrainerModelName));
        opened->trainer.emplace();
        return opened;
    }
    if (std::ranges::find(TrainerBoxDocuments, window) != TrainerBoxDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(TrainerBoxModelName));
        opened->trainerBox.emplace();
        return opened;
    }
    if (std::ranges::find(CharacterDocuments, window) != CharacterDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(CharacterModelName));
        opened->character.emplace();
        return opened;
    }
    if (std::ranges::find(PetDocuments, window) != PetDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(PetModelName));
        opened->pet.emplace();
        return opened;
    }
    if (std::ranges::find(QuestDocuments, window) != QuestDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(QuestModelName));
        opened->quest.emplace();
        return opened;
    }
    if (window == "chat")
    {
        auto opened = std::make_unique<WindowModel>(std::string(ChatLogModelName));
        opened->chatLog.emplace();
        return opened;
    }
    if (window == "chat-entrada")
    {
        auto opened = std::make_unique<WindowModel>(std::string(ChatInputModelName));
        opened->chatInput.emplace();
        return opened;
    }
    if (std::ranges::find(MessageDocuments, window) != MessageDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(MessagesModelName));
        opened->messages.emplace();
        return opened;
    }
    if (std::ranges::find(HeroNoticeDocuments, window) != HeroNoticeDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(HeroNoticesModelName));
        opened->heroNotices.emplace();
        return opened;
    }
    if (std::ranges::find(SlidesDocuments, window) != SlidesDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(SlidesModelName));
        opened->slides.emplace();
        return opened;
    }
    if (std::ranges::find(BubblesDocuments, window) != BubblesDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(BubblesModelName));
        opened->bubbles.emplace();
        return opened;
    }
    if (std::ranges::find(ShopSignsDocuments, window) != ShopSignsDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(ShopSignsModelName));
        opened->shopSigns.emplace();
        return opened;
    }
    if (std::ranges::find(PartyDocuments, window) != PartyDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(PartyModelName));
        opened->party.emplace();
        return opened;
    }
    if (std::ranges::find(WorldLabelDocuments, window) != WorldLabelDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(WorldLabelsModelName));
        opened->worldLabels.emplace();
        return opened;
    }
    if (std::ranges::find(CommandsDocuments, window) != CommandsDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(CommandsModelName));
        opened->commands.emplace();
        return opened;
    }
    if (std::ranges::find(DuelDocuments, window) != DuelDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(DuelModelName));
        opened->duel.emplace();
        return opened;
    }
    if (std::ranges::find(GuildDocuments, window) != GuildDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(GuildModelName));
        opened->guild.emplace();
        return opened;
    }
    if (std::ranges::find(EventDocuments, window) != EventDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(EventModelName));
        opened->events.emplace();
        return opened;
    }
    if (std::ranges::find(CastleDocumentNames, window) != CastleDocumentNames.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(CastleModelName));
        opened->castle.emplace();
        return opened;
    }
    if (std::ranges::find(SiegeRightDocuments, window) != SiegeRightDocuments.end() ||
        std::ranges::find(SiegeHudDocuments, window) != SiegeHudDocuments.end() ||
        std::ranges::find(SiegeLeftDocuments, window) != SiegeLeftDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(SiegeModelName));
        opened->siege.emplace();
        return opened;
    }
    if (std::ranges::find(EventNoticeLeftDocuments, window) != EventNoticeLeftDocuments.end() ||
        std::ranges::find(EventNoticeHudDocuments, window) != EventNoticeHudDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(EventNoticeModelName));
        opened->notices.emplace();
        return opened;
    }
    if (std::ranges::find(CrywolfDocumentNames, window) != CrywolfDocumentNames.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(CrywolfModelName));
        opened->crywolf.emplace();
        return opened;
    }
    if (std::ranges::find(OldWindowDocumentNames, window) != OldWindowDocumentNames.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(OldWindowsModelName));
        opened->oldWindows.emplace();
        return opened;
    }
    if (window == DialogDocumentNames[static_cast<std::size_t>(Ui::DialogLayer::Panels)])
    {
        auto opened = std::make_unique<WindowModel>(std::string(PanelDialogModelName));
        opened->panels.emplace();
        return opened;
    }
    if (window == MoveDocumentName)
    {
        auto opened = std::make_unique<WindowModel>(std::string(MoveModelName));
        opened->move.emplace();
        return opened;
    }
    if (const auto at = std::ranges::find(TooltipDocuments, window); at != TooltipDocuments.end())
    {
        const auto document = static_cast<std::size_t>(at - TooltipDocuments.begin());
        auto opened = std::make_unique<WindowModel>(std::string(TooltipModelNames.at(document)));
        opened->tooltip.emplace(static_cast<TooltipDocument>(document));
        return opened;
    }
    if (std::ranges::find(DialogDocumentNames, window) != DialogDocumentNames.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(DialogModelName));
        opened->dialogs.emplace();
        return opened;
    }
    return nullptr;
}

// The documents the game opens together, and how: the options and the question take the mouse (GuiHost::Open), a
// family's documents are one set that passes it (DocumentLayers::Open).
struct WindowSet
{
    std::vector<std::string_view> documents;
    Gui::GuiInput input = Gui::GuiInput::Passes;
    Gui::GuiUnits units = Gui::GuiUnits::Reference;
};

// Every window of the game with a document, from the windows' own lists.
inline std::vector<WindowSet> WindowSets()
{
    std::vector<WindowSet> sets{{.documents = {OptionsWindow}, .input = Gui::GuiInput::Takes},
                                {.documents = {KeepWindow}, .input = Gui::GuiInput::Takes}};
    const auto family = [&sets](std::span<const std::string_view> documents)
    { sets.push_back({.documents = {documents.begin(), documents.end()}}); };
    family(BarDocuments);
    family(InventoryDocuments);
    family(GridNumbersDocuments);
    family(NpcShopDocuments);
    family(VaultDocuments);
    family(AgreementDocuments);
    family(TradeDocuments);
    family(PersonalShopDocuments);
    family(ChaosBoxDocuments);
    family(KeypadDocuments);
    family(TrainerDocuments);
    family(TrainerBoxDocuments);
    family(CharacterDocuments);
    family(PetDocuments);
    family(QuestDocuments);
    family(PartyDocuments);
    family(WorldLabelDocuments);
    family(CommandsDocuments);
    family(DuelDocuments);
    family(GuildDocuments);
    family(EventDocuments);
    family(CastleDocumentNames);
    family(SiegeRightDocuments);
    family(SiegeHudDocuments);
    family(SiegeLeftDocuments);
    family(EventNoticeLeftDocuments);
    family(EventNoticeHudDocuments);
    family(CrywolfDocumentNames);
    family(OldWindowDocumentNames);
    family(ChatLogDocuments);
    family(ChatInputDocuments);
    // The messages' two, each a set of its own.
    for (std::size_t at = 0; at < MessageDocuments.size(); ++at)
        family(std::span(MessageDocuments).subspan(at, 1));
    family(HeroNoticeDocuments);
    family(SlidesDocuments);
    // The bubbles and the shop signs stand over the heads, in the area's pixels.
    sets.push_back({.documents = {BubblesDocuments.front()}, .units = Gui::GuiUnits::AreaPixels});
    sets.push_back({.documents = {ShopSignsDocuments.front()}, .units = Gui::GuiUnits::AreaPixels});
    // The damage numbers, over the world in the area's pixels (OpenTheDamageWindow).
    sets.push_back({.documents = {"danio"}, .units = Gui::GuiUnits::AreaPixels});
    // The HUD's dialogs are one set; the panels' dialog and the /move window open apart (DialogWindows::Open).
    constexpr auto PanelDocument = static_cast<std::size_t>(Ui::DialogLayer::Panels);
    family(std::span(DialogDocumentNames).first(PanelDocument));
    family(std::span(DialogDocumentNames).subspan(PanelDocument, 1));
    sets.push_back({.documents = {MoveDocumentName}});
    // The tooltips' and the helps', each document with its own model.
    for (std::size_t at = 0; at < TooltipDocuments.size(); ++at)
        family(std::span(TooltipDocuments).subspan(at, 1));
    // The front end's: one document a window (LoginWindows, SelectionWindows, LoadingWindows).
    for (const std::string_view document : {"entrada", "servidores", "barra-entrada", "creditos", "menu", "aviso",
                                            "seleccion", "crear-fondo", "crear", "globos-seleccion"})
        sets.push_back({.documents = {document}, .units = Gui::GuiUnits::AreaPixels});
    for (const std::string_view document : {"entrada-textos", "cargando", "cargando-mundo"})
        sets.push_back({.documents = {document}});
    // The cursor's and the map banner's (CursorWindow, MapBannerWindow).
    sets.push_back({.documents = {"cursor"}});
    sets.push_back({.documents = {"cartel-del-mapa"}, .units = Gui::GuiUnits::AreaPixels});
    return sets;
}

// A file of templates (`s1-boton`, `s1-caja`, `s1-barra-lista`) is not a window: a document links it. A mould names its
// template; a document that uses one gives only its `src`.
inline bool DefinesTemplates(const std::filesystem::path& rml)
{
    static const std::regex Named(R"(<template\s[^>]*\bname\s*=)");
    return std::regex_search(FileText(rml), Named);
}
} // namespace Client::GameGui
