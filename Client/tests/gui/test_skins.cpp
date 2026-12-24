#include "gui/support/SkinWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Hud/BarView.h"
#include "Main/EmbeddedSkins.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Every skin of the repository (skins Task 4): each window opened as the game opens it, a family as one set, from the
// folder and from an executable that carries the example.
namespace Client::GameGui
{
namespace
{
enum class Source : std::uint8_t
{
    Folder,
    Executable,
};

std::vector<std::string> SkinNames()
{
    std::vector<std::string> names;
    for (const std::filesystem::directory_entry& skin : std::filesystem::directory_iterator(InterfaceRoot() / "skins"))
    {
        names.push_back(skin.path().filename().string());
    }
    std::ranges::sort(names);
    return names;
}

// The windows' documents of a skin's folder.
std::vector<std::filesystem::path> DocumentsIn(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> documents;
    for (const std::filesystem::directory_entry& file : std::filesystem::directory_iterator(folder))
    {
        if (file.path().extension() == ".rml" && !DefinesTemplates(file.path()))
            documents.push_back(file.path());
    }
    return documents;
}

std::vector<std::filesystem::path> DocumentsOf(const std::string& skin)
{
    return DocumentsIn(InterfaceRoot() / "skins" / skin);
}

// The documents of `folder` that no window opens.
std::vector<std::string> DocumentsNoWindowOpens(const std::filesystem::path& folder)
{
    const std::vector<WindowSet> sets = WindowSets();
    std::vector<std::string> unknown;
    for (const std::filesystem::path& rml : DocumentsIn(folder))
    {
        const std::string window = rml.stem().string();
        const bool known =
            std::ranges::any_of(sets, [&window](const WindowSet& set)
                                { return std::ranges::find(set.documents, window) != set.documents.end(); });
        if (!known)
            unknown.push_back(rml.filename().string());
    }
    return unknown;
}

// A bar with everything its documents can show: the skill, a list and a raven's order, the counts and every help.
Hud::BarView EverythingShown()
{
    Hud::BarView view;
    view.experienceShown = true;
    view.experienceFraction = 0.5f;
    view.life = {.value = 30, .maximum = 100, .missing = 0.7f, .help = {.shown = true, .text = "Vida"}};
    view.mana = view.life;
    for (Hud::BarHelp* help : {&view.experienceHelp, &view.agHelp, &view.partyHelp, &view.characterHelp,
                               &view.inventoryHelp, &view.commandsHelp, &view.guildHelp})
        *help = {.shown = true, .text = "Ayuda"};
    view.partyOpen = view.characterOpen = view.inventoryOpen = view.commandsOpen = view.guildOpen = true;
    view.skillShown = true;
    view.skill = {.art = std::string(Hud::SkillArt), .chosen = true, .numbered = true};
    view.skillListOpen = true;
    view.skillListWidth = 1;
    view.skillList = {view.skill};
    view.ravenOrders = {{.art = std::string(Hud::Skill2Art)}};
    view.quickSlotCounts = {1, 2, 3};
    return view;
}

// Every window of `skin` opened as the game opens it (WindowSets), shown and drawn on the Hud canvas: the bar with
// everything its documents can show, the others as their models start.
class SkinsWindows
{
public:
    SkinsWindows(const std::string& skin, const Gui::ISkinFiles& skins)
    {
        auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_store,
                                                             .clock = m_clock,
                                                             .log = m_log,
                                                             .dataRoot = Tests::RepoDataDir(),
                                                             .skins = skins,
                                                             .skin = skin,
                                                             .fonts = RecordingFonts(m_texts),
                                                             .letters = RecordingSizedFonts(m_texts, m_ems)},
                                            FullHd);
        if (!created.HasValue())
        {
            ADD_FAILURE() << created.Error();
            return;
        }
        m_host = std::move(created).Value();
        Open();
    }

    [[nodiscard]] std::vector<Gui::GuiWindowFiles> Files() const
    {
        return m_host ? m_host->OpenFiles() : std::vector<Gui::GuiWindowFiles>{};
    }

    void ExpectNoProblem(std::string_view what) const
    {
        for (std::size_t line = 0; line < m_sink.lines.size(); ++line)
            EXPECT_FALSE(IsProblem(m_sink.levels[line])) << what << ": " << m_sink.lines[line];
    }

private:
    void Open()
    {
        const Render::CanvasTransform hud = Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Hud);
        for (const WindowSet& set : WindowSets())
        {
            if (std::ranges::equal(set.documents, BarDocuments))
                continue;
            m_models.push_back(ModelFor(set.documents.front(), m_target, m_log));
            ASSERT_NE(m_models.back(), nullptr) << set.documents.front();
            const auto windows = m_host->OpenSet(set.documents, m_models.back()->Bound(), set.input, set.units);
            ASSERT_TRUE(windows.HasValue()) << set.documents.front() << ": " << windows.Error();
            m_host->Update();
            for (const Gui::WindowId window : windows.Value())
                m_host->Render(window, hud, m_list);
        }
        auto bar = BarWindows::Open(*m_host);
        ASSERT_TRUE(bar.HasValue()) << bar.Error();
        m_bar = std::move(bar).Value();
        const Hud::BarView view = EverythingShown();
        for (const Hud::BarLayer layer :
             {Hud::BarLayer::Fondo, Hud::BarLayer::Medidores, Hud::BarLayer::Barra, Hud::BarLayer::Frente})
        {
            m_bar->Show(layer, view, hud);
            m_bar->Draw(layer, hud, m_list);
        }
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    std::vector<std::string> m_texts;
    std::map<std::string, int> m_ems;
    CountingTarget m_target;
    std::vector<std::unique_ptr<WindowModel>> m_models;
    // Before the host, which releases its meshes from it.
    Render::GuiDrawList m_list;
    std::unique_ptr<Gui::GuiHost> m_host;
    // Last, so it goes first: its windows are the host's.
    std::unique_ptr<BarWindows> m_bar;
};

// The document calls only actions its window's model has, and writes no field.
void ExpectCallsItsModel(const std::filesystem::path& rml)
{
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    CountingTarget target;
    const std::unique_ptr<WindowModel> model = ModelFor(rml.stem().string(), target, log);
    ASSERT_NE(model, nullptr) << rml << ": no model for the window";
    const DocumentEvents events = EventsOf(FileText(rml));
    const std::vector<std::string> actions = model->Bound().Actions();
    for (const std::string& action : events.actions)
    {
        EXPECT_NE(std::ranges::find(actions, action), actions.end())
            << rml << " calls " << action << ", which its model does not have";
    }
    EXPECT_TRUE(events.notCalls.empty()) << rml << " writes a field: " << events.notCalls.front();
}

std::size_t DocumentCount()
{
    std::size_t documents = 0;
    for (const WindowSet& set : WindowSets())
        documents += set.documents.size();
    return documents;
}

struct SkinCase
{
    int percent = 100;
    Source source = Source::Folder;
};

void PrintTo(const SkinCase& skins, std::ostream* out)
{
    *out << skins.percent << (skins.source == Source::Folder ? " from the folder" : " from the executable");
}

class EverySkin : public ::testing::TestWithParam<SkinCase>
{
};

TEST_P(EverySkin, EveryWindowOfEverySkinOpensAsTheGameOpensIt)
{
    const Tests::ScopedInterfaceScale scale(GetParam().percent);
    const Gui::FolderSkinFiles folder{InterfaceRoot()};
    const Gui::EmbeddedSkinFiles executable{Main::EmbeddedSkins()};
    const bool embedded = GetParam().source == Source::Executable;
    const Gui::ISkinFiles& skins = embedded ? static_cast<const Gui::ISkinFiles&>(executable) : folder;
    ASSERT_TRUE(Gui::HasSkin(skins, "season1"));
    ASSERT_TRUE(Gui::HasSkin(skins, "ejemplo"));
    for (const std::string& skin : SkinNames())
    {
        if (!Gui::HasSkin(skins, skin))
            continue;
        SCOPED_TRACE(skin);
        const SkinsWindows windows(skin, skins);
        EXPECT_EQ(windows.Files().size(), DocumentCount());
        for (const Gui::GuiWindowFiles& window : windows.Files())
            EXPECT_FALSE(window.fellBack);
        windows.ExpectNoProblem(skin);
        for (const std::filesystem::path& rml : DocumentsOf(skin))
            ExpectCallsItsModel(rml);
    }
}

INSTANTIATE_TEST_SUITE_P(Skins, EverySkin,
                         ::testing::Values(SkinCase{75, Source::Folder}, SkinCase{100, Source::Folder},
                                           SkinCase{150, Source::Folder}, SkinCase{75, Source::Executable},
                                           SkinCase{100, Source::Executable}, SkinCase{150, Source::Executable}),
                         [](const ::testing::TestParamInfo<SkinCase>& skins) {
                             return std::format("At{}{}", skins.param.percent,
                                                skins.param.source == Source::Folder ? "Folder" : "Executable");
                         });

TEST(Skins, EveryDocumentIsAWindowsDocument)
{
    for (const std::string& skin : SkinNames())
    {
        for (const std::string& document : DocumentsNoWindowOpens(InterfaceRoot() / "skins" / skin))
            ADD_FAILURE() << skin << "/" << document << " is no window's document: the game would never open it";
    }
}

TEST(Skins, AMisnamedDocumentThatUsesATemplateIsNotTakenForAMould)
{
    const Tests::TemporaryFolder skin("skins-misnamed");
    const auto write = [&skin](const char* name, std::string_view rml)
    { std::ofstream(skin.Path() / name, std::ios::binary) << rml; };
    write("marco.rml", "<rml><head>\n<template name=\"marco\" content=\"dentro\"></head></rml>");
    write("charlas.rml", "<rml><body><template src=\"marco\"></template></body></rml>");

    EXPECT_EQ(DocumentsNoWindowOpens(skin.Path()), std::vector<std::string>{"charlas.rml"});
}

// A player's copy of a skin ("mia"), built into the executable, reads nothing that is not inside it.
TEST(Skins, ASkinReadsOnlyItsFolderSeason1AndData)
{
    const Gui::FolderSkinFiles folder{InterfaceRoot()};
    for (const std::string& skin : SkinNames())
    {
        const SkinsWindows windows(skin, folder);
        const std::string own = std::format("skins/{}/", skin);
        for (const Gui::GuiWindowFiles& window : windows.Files())
        {
            for (const std::string& file : window.skinFiles)
                EXPECT_TRUE(file.starts_with(own) || file.starts_with("skins/season1/")) << skin << ": " << file;
            for (const std::string& art : window.art)
            {
                EXPECT_TRUE(art.starts_with("Data/") || art.starts_with("straight:Data/") || art.starts_with("game:") ||
                            art.starts_with("straight:game:") || art.starts_with(own))
                    << skin << ": " << art;
            }
        }
    }
}
} // namespace
} // namespace Client::GameGui
