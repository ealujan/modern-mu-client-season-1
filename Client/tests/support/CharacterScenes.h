#pragma once

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/Windows1252BestFit.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/GameCharacterHud.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PetStats.h"
#include "Kernel/WorldState.h"
#include "Kernel/ActorSpirit.h"
#include "Pets/GamePetWindow.h"
#include "Pets/In/PetOrders.h"
#include "Pets/PetView.h"
#include "Pets/PetWindowState.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Party/Party.h"
#include "Protocol/Pets/PetOrders.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Quests/QuestWindow.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Session/RuntimeStates.h"
#include "Social/In/SocialReplies.h"
#include "Tables/DialogTable.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"
#include "Tables/NpcNames.h"
#include "Tables/QuestTable.h"
#include "Tables/TablesState.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/FrontEndScenes.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/WindowPanels.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The character window, the pet window with the raven's label and the quest window in a HUD frame's world (interface
// step 6, character family Task 2): the states the three windows' drawings are recorded in (data/character/, pet/ and
// quest/), and the same states drawn again after the windows move to documents.
namespace Client::Tests
{
enum class FamilyWindow : std::uint8_t
{
    Character,
    Pet,
    Quest,
};

inline std::string_view WindowName(FamilyWindow window)
{
    switch (window)
    {
    case FamilyWindow::Character:
        return "character";
    case FamilyWindow::Pet:
        return "pet";
    case FamilyWindow::Quest:
        return "quest";
    }
    return "?";
}

// The bytes of a text as hex pairs (the fake letters draw every byte as one block, so the quads name only its length).
inline std::string HexOf(std::string_view text)
{
    std::string hex;
    for (const char letter : text)
        hex += std::format("{:02x}", static_cast<unsigned>(static_cast<unsigned char>(letter)));
    return hex;
}

// A text drawer that notes each text it is given, in draw order, and passes it on (ruling R5: the recording holds
// every drawn text's bytes).
class NotingTextDrawer final : public Render::Frame::ITextDrawer
{
public:
    explicit NotingTextDrawer(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        Note(text, style);
        m_inner.Draw(x, y, text, style);
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        Note(text, style);
        m_inner.DrawClippedAtLeft(x, y, text, style);
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        Note(text, style);
        m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        Note(text, style);
        m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        Note(text, style);
        m_inner.DrawBoxed(x, y, text, style, box, clampY);
    }

    // A text a document draws, noted as a draw of it: the view's UTF-8 as the game's bytes.
    void NoteTheDocumentsText(std::string_view utf8)
    {
        Note(Core::EncodeWindows1252Xp(utf8).value_or(std::string()), Render::Text::TextStyle{});
    }

    // The colour the last draw of `text` had; none if it was not drawn.
    [[nodiscard]] std::optional<Render::PackedColor> ColorOf(std::string_view text) const
    {
        const std::string hex = HexOf(text);
        for (std::size_t at = m_drawn.size(); at > 0; --at)
        {
            if (m_drawn[at - 1] == hex)
                return m_colors[at - 1];
        }
        return std::nullopt;
    }

    // The drawn texts, as hex joined by "|" in draw order ("-" with none).
    [[nodiscard]] std::string Drawn() const
    {
        std::string joined;
        for (const std::string& text : m_drawn)
            joined += text + "|";
        return joined.empty() ? "-" : joined;
    }

private:
    void Note(std::string_view text, const Render::Text::TextStyle& style)
    {
        m_drawn.push_back(HexOf(text));
        m_colors.push_back(style.colors.text);
    }

    Render::Frame::ITextDrawer& m_inner;
    std::vector<std::string> m_drawn;
    std::vector<Render::PackedColor> m_colors;
};

// A HUD frame's world, its rand() and its 2D, fresh for each state, with the texts drawn into the batch by the fake
// letters (so that a text is a textured quad, named by its pixels).
struct CharacterScene
{
    static constexpr std::uint32_t Seed = 0x2b4d6f81u;

    explicit CharacterScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer cacheText{cache, sprites, log};
    NotingTextDrawer text{cacheText};
    Ui::Point mouse{};
    bool leftDown = false;
    float worldClock = 0.0f;
    // The server the hero chose: group 0 and number 2, with PvP.
    std::optional<std::uint16_t> chosenServer = std::uint16_t{1};
    const Tables::GameData& data;
    // Another Text.bmd than the golden one.
    std::optional<Tables::TextTable> ownTexts;
};

// The HUD's context over a scene, as the windows' tests build it.
inline Ui::GameHudContext CharacterContextOf(CharacterScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = scene.ownTexts ? &*scene.ownTexts : &*scene.data.text;
    context.items = &scene.data.items->table;
    context.skills = &*scene.data.skills;
    context.worldClock = scene.worldClock;
    context.mouse = scene.mouse;
    context.leftDown = scene.leftDown;
    context.chosenServer = scene.chosenServer;
    return context;
}

using SceneSetUp = std::function<void(CharacterScene&)>;

// A state of one of the windows: its name, what it sets on the scene's world and the interface size it is drawn at.
struct FamilyState
{
    std::string name;
    FamilyWindow window = FamilyWindow::Character;
    SceneSetUp setUp;
    int interfacePercent = 100;
};

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> FamilyScreens{{{1024, 768}, {1920, 1080}}};

// ------------------------------------------------------------------------------------------------------------------
// The character

inline constexpr std::uint8_t WizardClass = 0;
inline constexpr std::uint8_t KnightClass = 1;
inline constexpr std::uint8_t ElfClass = 2;
inline constexpr std::uint8_t GladiatorClass = 3;
inline constexpr std::uint8_t DarkLordClass = 4;

inline void PutOwnName(Kernel::OwnCharacterRecord& own, std::string_view name)
{
    own.name = {};
    for (std::size_t at = 0; at < name.size() && at + 1 < own.name.size(); ++at)
        own.name[at] = static_cast<std::byte>(name[at]);
}

// The raven's order as the A7 puts it (Pets::In::ApplyPetOrder), on the hero's raven.
inline void TheRavenOrder(Kernel::WorldState& world, std::uint8_t order)
{
    Pets::In::ApplyPetOrder(Protocol::Pets::PetOrder{.order = order, .key = 0}, world);
}

// A party of `count` members as the GS's 42 leaves it (Social::In::ApplyPartyList): hud.partyCount and the slots.
inline void TheParty(CharacterScene& scene, std::size_t count)
{
    Protocol::Party::PartyList list;
    list.members.resize(count);
    Social::In::ApplyPartyList(list, scene.world, scene.log);
}

// The own record's agility as the select result brings it (OwnCharacterRecord::ApplyStats): every other stat the
// result carries is given back as it is.
inline void TheAgility(CharacterScene& scene, std::uint16_t agility)
{
    const Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    const Protocol::FrontEnd::CharacterSelectResult reply{.experience = own.experience,
                                                          .nextExperience = own.nextExperience,
                                                          .levelUpPoints = own.levelUpPoints,
                                                          .strength = own.strength,
                                                          .agility = agility,
                                                          .vitality = own.vitality,
                                                          .energy = own.energy,
                                                          .life = own.life,
                                                          .maxLife = own.maxLife,
                                                          .mana = own.mana,
                                                          .maxMana = own.maxMana,
                                                          .bp = own.bp,
                                                          .maxBp = own.maxBp,
                                                          .zen = own.zen,
                                                          .addedPoints = own.addedPoints,
                                                          .maxAddedPoints = own.maxAddedPoints,
                                                          .leadership = own.leadership};
    scene.world.OwnCharacter().ApplyStats(reply, scene.log);
}

// The hero of class `characterClass` at level 50 with the character window open, as a world entry and an F3 10 with
// no items leave it.
inline void TheCharacter(Kernel::WorldState& world, std::uint8_t characterClass = KnightClass)
{
    Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.ClearEquipmentForEntry();
    PutOwnName(own, "Probador");
    own.characterClass = characterClass;
    world.Hero().characterClass = characterClass;
    world.Hero().pk = 3;
    own.level = 50;
    own.experience = 1234;
    own.nextExperience = 5678;
    own.strength = 28;
    own.agility = 20;
    own.vitality = 25;
    own.energy = 10;
    own.leadership = 0;
    own.life = 90;
    own.maxLife = 110;
    own.mana = 20;
    own.maxMana = 30;
    own.attackSpeed = 7;
    own.magicSpeed = 9;
    own.word50 = 20;
    own.word52 = 30;
    own.word54 = 12;
    own.word56 = 18;
    own.word5a = 12;
    own.word5c = 30;
    own.word62 = 40;
    // The magic's skill: byte +0x6d is skill 9, the hero's skill place 1.
    own.words6c[0] = 0x0000'0900u;
    world.Hero().skillIndex = 1;
    world.Inventory().ClearForInventoryReply();
    world.Panels().character = 1;
}

// A set of five armor pieces worn: the helm and four more of the same type % 512, each with durability.
inline void WearTheFullSet(CharacterScene& scene)
{
    constexpr std::array<std::uint16_t, 5> Pieces{0x0e0f, 0x100f, 0x120f, 0x140f, 0x160f};
    for (std::size_t piece = 0; piece < Pieces.size(); ++piece)
    {
        Kernel::ItemState& worn = scene.world.OwnCharacter().equipment[2 + piece];
        worn.id = Pieces[piece];
        worn.durability = 10;
    }
}

inline void AddedStats(CharacterScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.word2a = 5;
    own.word2c = 6;
    own.word2e = 7;
    own.word30 = 8;
    own.word36 = 9;
}

// The first button of the stats, at (x + 125, y + 115), pressed with the mouse over it and the left button down.
inline void PressButton(CharacterScene& scene, int button)
{
    scene.world.OwnCharacter().levelUpPoints = 5;
    scene.mouse = Ui::Point{577, 118 + 60 * button};
    scene.leftDown = true;
}

// The texts of Text.bmd that are wide: the server line (460 and 461) and the experience line, with a made-up long one.
inline void WideTexts(CharacterScene& scene)
{
    const std::string wide = "un texto ancho para pasar la caja de ciento cuarenta y cinco unidades %s %d";
    scene.ownTexts = TextsWith(scene.data, {{460, wide}, {461, wide}, {Tables::Texts::ExperienceText, wide + " %d"}});
}

inline void AccentedTexts(CharacterScene& scene)
{
    // Windows-1252, as Text.bmd keeps them: an e acute, an o acute and an enye.
    scene.ownTexts = TextsWith(scene.data, {{21, "Caballero Oscuro \xe9\xf3\xf1"}});
    PutOwnName(scene.world.OwnCharacter(), "Ra\xfa\x6c\xf1");
}

inline std::vector<FamilyState> CharacterStates()
{
    std::vector<FamilyState> states;
    const auto add = [&states](std::string name, SceneSetUp setUp)
    { states.push_back({std::move(name), FamilyWindow::Character, std::move(setUp), 100}); };
    constexpr std::array<std::pair<std::string_view, std::uint8_t>, 5> Classes{{{"mago", WizardClass},
                                                                                {"caballero", KnightClass},
                                                                                {"elfa", ElfClass},
                                                                                {"gladiador", GladiatorClass},
                                                                                {"senor", DarkLordClass}}};
    for (const auto& [name, characterClass] : Classes)
        add(std::format("clase-{}", name),
            [characterClass](CharacterScene& scene) { TheCharacter(scene.world, characterClass); });
    for (const auto& [name, characterClass] : Classes)
    {
        add(std::format("sumado-{}", name),
            [characterClass](CharacterScene& scene)
            {
                TheCharacter(scene.world, characterClass);
                AddedStats(scene);
            });
    }
    add("danio-resaltado",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world, KnightClass);
            scene.world.OwnCharacter().equipment[0].id = 0x0001;
            scene.world.OwnCharacter().equipment[1].id = 0x0001;
        });
    // The agility bonus of the damage line: word4e + agility, and with a party of 3 or more (party − 2) · 0.01f ·
    // agility more, truncated. With agility 200 the bonus is 207 alone and with a party of 2, and 208 and 212 with
    // a party of 3 and 5 (the term is 1.99999995, as 0.01f is a little below 0.01, and so on).
    const auto agile = [&add](std::string name, std::size_t party)
    {
        add(std::move(name),
            [party](CharacterScene& scene)
            {
                TheCharacter(scene.world);
                TheAgility(scene, 200);
                scene.world.Hero().flags78 = 0x400;
                TheParty(scene, party);
                scene.world.OwnCharacter().word4e = 7;
            });
    };
    agile("danio-agilidad-sin-grupo", 0);
    agile("danio-agilidad-grupo-2", 2);
    agile("danio-agilidad-con-grupo", 3);
    agile("danio-agilidad-grupo-5", 5);
    add("danio-nivel",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            scene.world.Hero().flags78 = 0x2000000;
        });
    for (const bool fullSet : {true, false})
    {
        for (const bool rate : {true, false})
        {
            add(std::format("{}-{}", fullSet ? "conjunto" : "sin-conjunto", rate ? "con-tasa" : "sin-tasa"),
                [fullSet, rate](CharacterScene& scene)
                {
                    TheCharacter(scene.world);
                    if (fullSet)
                        WearTheFullSet(scene);
                    scene.world.OwnCharacter().word60 = rate ? 5 : 0;
                });
        }
    }
    add("conjunto-nivel",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            WearTheFullSet(scene);
            scene.world.OwnCharacter().word60 = 5;
            scene.world.Hero().flags78 = 0x2000000;
        });
    add("baston",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world, WizardClass);
            Kernel::ItemState& staff = scene.world.OwnCharacter().equipment[0];
            staff.id = 0x0a05;
            staff.magicPower = 50;
            staff.durability = 40;
        });
    add("nivel-9",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            scene.world.OwnCharacter().level = 9;
        });
    // The letters of the two bars: 100 · +0x44 / +0x46 by 10, 30 and 50; the second is always 40 past 10 (Q-C670).
    struct Letters
    {
        std::string_view name;
        std::uint16_t added;
        std::uint16_t maxAdded;
        std::uint16_t taken;
    };
    for (const Letters& letters : {Letters{"70", 11, 200, 0}, Letters{"60", 11, 50, 0}, Letters{"50", 20, 50, 0},
                                   Letters{"40", 40, 50, 0}, Letters{"40-segunda", 5, 50, 12}})
    {
        add(std::format("letras-{}", letters.name),
            [letters](CharacterScene& scene)
            {
                TheCharacter(scene.world);
                Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
                own.addedPoints = letters.added;
                own.maxAddedPoints = letters.maxAdded;
                own.word48 = letters.taken;
                own.word4a = 20;
            });
    }
    add("puntos",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            scene.world.OwnCharacter().levelUpPoints = 5;
        });
    add("puntos-senor",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world, DarkLordClass);
            scene.world.OwnCharacter().levelUpPoints = 5;
        });
    for (int button = 0; button < 4; ++button)
    {
        add(std::format("boton-{}", button),
            [button](CharacterScene& scene)
            {
                TheCharacter(scene.world);
                PressButton(scene, button);
            });
    }
    add("boton-4-senor",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world, DarkLordClass);
            PressButton(scene, 4);
        });
    add("boton-0-sin-apretar",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            PressButton(scene, 0);
            scene.leftDown = false;
        });
    for (std::uint8_t pk = 0; pk <= 6; ++pk)
    {
        add(std::format("pk-{}", pk),
            [pk](CharacterScene& scene)
            {
                TheCharacter(scene.world);
                scene.world.Hero().pk = pk;
            });
    }
    // sin(T · 0.001) + 1 is below 1 at T = 4000, exactly 1 at 0 and above 1 at 1000.
    constexpr std::array<float, 3> Clocks{4000.0f, 0.0f, 1000.0f};
    for (std::size_t fade = 0; fade < Clocks.size(); ++fade)
    {
        add(std::format("fundido-{}", fade),
            [clock = Clocks[fade]](CharacterScene& scene)
            {
                TheCharacter(scene.world);
                scene.worldClock = clock;
            });
    }
    add("textos-anchos",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            WideTexts(scene);
            scene.world.OwnCharacter().experience = 4000000000u;
            scene.world.OwnCharacter().nextExperience = 4000000000u;
        });
    add("cierre-ayuda",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            scene.mouse = Ui::Point{480, 400};
        });
    add("cierre-ayuda-borde",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            scene.mouse = Ui::Point{475, 395};
        });
    add("acentos",
        [](CharacterScene& scene)
        {
            TheCharacter(scene.world);
            AccentedTexts(scene);
        });
    return states;
}

// ------------------------------------------------------------------------------------------------------------------
// The pet and the raven's label

inline constexpr std::uint16_t FirstPetModelWord = 0x1c12;

// The pet window open beside the character, on the horse tab with the Dark Horse out (the A9 wrote its numbers).
inline void ThePetWindow(Kernel::WorldState& world)
{
    TheCharacter(world, DarkLordClass);
    world.Panels().delegated.pet = 2;
    world.States().petWindow.tab = 0;
    world.Hero().pet.model = Tables::Word(Tables::ItemModels::DarkHorse);
    world.OwnCharacter().leadership = 400;
    Kernel::PetStats& horse = world.PetStats()[Kernel::DarkHorsePetStats];
    horse = Kernel::PetStats{.experience = 1500,
                             .nextExperience = 9000,
                             .level = 10,
                             .durability = 128,
                             .word0c = 30,
                             .word0e = 40,
                             .word10 = 20,
                             .word12 = 5};
}

// The raven out, with its numbers.
inline void TheRaven(Kernel::WorldState& world)
{
    Kernel::DarkSpirit& raven = world.Hero().darkSpirit.emplace();
    raven.experience = 800;
    raven.nextExperience = 7000;
    raven.level = 12;
    raven.durability = 100;
    raven.word454 = 25;
    raven.word456 = 35;
    raven.word458 = 18;
    raven.word45a = 4;
    world.OwnCharacter().equipment[1].durability = 102;
}

inline void TheRavenTab(Kernel::WorldState& world)
{
    ThePetWindow(world);
    TheRaven(world);
    world.States().petWindow.tab = 1;
}

// The raven's order icon's left in units: _ftol(width − 20 − offset − 65), with the offset 60 for a pet out and 50 more
// with a party.
inline int RavenIconX(int worldWidth, bool party)
{
    return worldWidth - 20 - 60 - (party ? 50 : 0) - 65;
}

inline std::vector<FamilyState> PetStates()
{
    std::vector<FamilyState> states;
    const auto add = [&states](std::string name, SceneSetUp setUp, int percent = 100)
    { states.push_back({std::move(name), FamilyWindow::Pet, std::move(setUp), percent}); };
    add("personaje-cerrado",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.Panels().character = 0;
        });
    add("boton-cerrado",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.Panels().delegated.pet = 1;
        });
    add("boton-cerrado-ayuda",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.Panels().delegated.pet = 1;
            scene.mouse = Ui::Point{540, 400};
        });
    add("boton-abierto", [](CharacterScene& scene) { ThePetWindow(scene.world); });
    add("boton-abierto-ayuda",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.mouse = Ui::Point{540, 400};
        });
    add("caballo-sin-cetro", [](CharacterScene& scene) { ThePetWindow(scene.world); });
    add("caballo-con-cetro",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            Kernel::ItemState& scepter = scene.world.OwnCharacter().equipment[0];
            scepter.id = 0x0405;
            scepter.magicPower = 30;
        });
    add("caballo-liderazgo-falta",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.OwnCharacter().leadership = 100;
        });
    add("caballo-liderazgo-justo",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            // 10 · 15 + 0xb9 = 335.
            scene.world.OwnCharacter().leadership = 300;
            scene.world.OwnCharacter().word36 = 35;
        });
    for (const std::uint16_t durability : std::array<std::uint16_t, 4>{0, 128, 255, 300})
    {
        add(std::format("caballo-durabilidad-{}", durability),
            [durability](CharacterScene& scene)
            {
                ThePetWindow(scene.world);
                scene.world.PetStats()[Kernel::DarkHorsePetStats].durability = durability;
            });
    }
    add("caballo-ausente",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.Hero().pet.model = 0xffff;
        });
    add("cuervo", [](CharacterScene& scene) { TheRavenTab(scene.world); });
    add("cuervo-sin-cuervo",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.world.States().petWindow.tab = 1;
        });
    add("cuervo-liderazgo-falta",
        [](CharacterScene& scene)
        {
            TheRavenTab(scene.world);
            scene.world.OwnCharacter().leadership = 10;
        });
    for (int command = 0; command < 4; ++command)
    {
        add(std::format("cuervo-ayuda-{}", command),
            [command](CharacterScene& scene)
            {
                TheRavenTab(scene.world);
                // The icon k is at (x + 24, 260 + 28 k), 22 by 26, with the window beside the character at 260.
                scene.mouse = Ui::Point{290, 270 + 28 * command};
            });
    }
    add("cuervo-ayuda-borde-arriba",
        [](CharacterScene& scene)
        {
            TheRavenTab(scene.world);
            scene.mouse = Ui::Point{284, 260};
        });
    add("cuervo-ayuda-borde-abajo",
        [](CharacterScene& scene)
        {
            TheRavenTab(scene.world);
            scene.mouse = Ui::Point{306, 286};
        });
    add("caballo-cierre-ayuda",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            scene.mouse = Ui::Point{290, 400};
        });
    add("cuervo-cierre-ayuda",
        [](CharacterScene& scene)
        {
            TheRavenTab(scene.world);
            scene.mouse = Ui::Point{290, 400};
        });
    // The raven's label, with no window: the character closed (640 wide), open (450) and with the window (260).
    const auto label = [&add](std::string name, std::uint8_t panels, const SceneSetUp& more)
    {
        add(std::move(name),
            [panels, more](CharacterScene& scene)
            {
                ThePetWindow(scene.world);
                TheRaven(scene.world);
                scene.world.Panels().delegated.pet = panels == 0 ? 0 : (panels == 1 ? 1 : 2);
                scene.world.Panels().character = panels == 0 ? 0 : 1;
                if (more)
                    more(scene);
            });
    };
    label("etiqueta-640", 0, {});
    label("etiqueta-450", 1, {});
    label("etiqueta-260", 2, {});
    label("etiqueta-con-grupo", 0, [](CharacterScene& scene) { TheParty(scene, 2); });
    for (int pet = 0; pet < 5; ++pet)
    {
        label(std::format("etiqueta-mascota-{:x}", FirstPetModelWord + pet), 0, [pet](CharacterScene& scene)
              { scene.world.Hero().pet.model = static_cast<std::uint16_t>(FirstPetModelWord + pet); });
    }
    label("etiqueta-mascota-1c11", 0, [](CharacterScene& scene) { scene.world.Hero().pet.model = 0x1c11; });
    label("etiqueta-mascota-1c17", 0, [](CharacterScene& scene) { scene.world.Hero().pet.model = 0x1c17; });
    label("etiqueta-sin-mascota", 0, [](CharacterScene& scene) { scene.world.Hero().pet.model = 0xffff; });
    label("etiqueta-fenrir", 0,
          [](CharacterScene& scene) { scene.world.Hero().pet.model = Tables::Word(Tables::ItemModels::HornOfDoom); });
    label("etiqueta-fenrir-con-grupo", 0,
          [](CharacterScene& scene)
          {
              scene.world.Hero().pet.model = Tables::Word(Tables::ItemModels::HornOfDoom);
              TheParty(scene, 2);
          });
    for (const std::uint8_t gauge : std::array<std::uint8_t, 3>{0, 102, 255})
    {
        label(std::format("etiqueta-barra-{}", gauge), 0,
              [gauge](CharacterScene& scene) { scene.world.OwnCharacter().equipment[1].durability = gauge; });
    }
    // The order's icon is at (width − 20 − offset − 65, 5), 12 wide: the mouse hovers it from its x to x + 12 and from
    // y 5 to 25, all included (GamePetWindow.cpp's DrawTheRavenHud). Every label state has the Dark Horse out (offset
    // 60, a party 50 more), so the icon is at 495 with the world 640 wide, 305 at 450 and 115 at 260.
    for (int order = 0; order < 8; ++order)
    {
        label(std::format("etiqueta-orden-{}", order), 0,
              [order](CharacterScene& scene)
              {
                  TheRavenOrder(scene.world, static_cast<std::uint8_t>(order));
                  scene.mouse = Ui::Point{RavenIconX(640, false) + 3, 12};
              });
    }
    for (int order = 0; order < 8; ++order)
    {
        label(std::format("etiqueta-orden-{}-sin-ayuda", order), 0,
              [order](CharacterScene& scene) { TheRavenOrder(scene.world, static_cast<std::uint8_t>(order)); });
    }
    struct IconEdge
    {
        std::string_view name;
        int dx;
        int y;
    };
    for (const IconEdge& edge :
         {IconEdge{"izquierda-dentro", 0, 12}, IconEdge{"izquierda-fuera", -1, 12}, IconEdge{"derecha-dentro", 12, 12},
          IconEdge{"derecha-fuera", 13, 12}, IconEdge{"arriba-dentro", 3, 5}, IconEdge{"arriba-fuera", 3, 4},
          IconEdge{"abajo-dentro", 3, 25}, IconEdge{"abajo-fuera", 3, 26}})
    {
        label(std::format("etiqueta-orden-3-{}", edge.name), 0,
              [edge](CharacterScene& scene)
              {
                  TheRavenOrder(scene.world, 3);
                  scene.mouse = Ui::Point{RavenIconX(640, false) + edge.dx, edge.y};
              });
    }
    label("etiqueta-450-orden-5", 1,
          [](CharacterScene& scene)
          {
              TheRavenOrder(scene.world, 5);
              scene.mouse = Ui::Point{RavenIconX(450, false) + 3, 12};
          });
    label("etiqueta-450-orden-5-sin-ayuda", 1, [](CharacterScene& scene) { TheRavenOrder(scene.world, 5); });
    label("etiqueta-260-orden-6", 2,
          [](CharacterScene& scene)
          {
              TheRavenOrder(scene.world, 6);
              scene.mouse = Ui::Point{RavenIconX(260, false) + 3, 12};
          });
    label("etiqueta-orden-con-grupo", 0,
          [](CharacterScene& scene)
          {
              TheParty(scene, 2);
              TheRavenOrder(scene.world, 2);
              scene.mouse = Ui::Point{RavenIconX(640, true) + 3, 12};
          });
    label("etiqueta-orden-fenrir", 0,
          [](CharacterScene& scene)
          {
              scene.world.Hero().pet.model = Tables::Word(Tables::ItemModels::HornOfDoom);
              TheRavenOrder(scene.world, 4);
              scene.mouse = Ui::Point{RavenIconX(640, false) + 3, 12};
          });
    // At an interface size of 75 % the label stays on the screen's top.
    add(
        "etiqueta-75",
        [](CharacterScene& scene)
        {
            ThePetWindow(scene.world);
            TheRaven(scene.world);
            scene.world.Panels().character = 0;
            scene.world.Panels().delegated.pet = 0;
        },
        75);
    add(
        "etiqueta-75-con-ventana",
        [](CharacterScene& scene)
        {
            TheRavenTab(scene.world);
            TheRavenOrder(scene.world, 2);
        },
        75);
    return states;
}

// ------------------------------------------------------------------------------------------------------------------
// The quests

inline constexpr std::int32_t QuestAlone = 0x1c2;
inline constexpr std::int32_t QuestBeside = 0x104;
inline constexpr std::int32_t DialogOfTheQuests = 30;

inline void PutQuestText(std::span<char> to, std::string_view value)
{
    std::ranges::copy(value, to.begin());
}

// A text of `lines` rows: each one a word of 30 letters, which the 38-byte rows of the dialog do not join.
inline std::string TextOfLines(int lines)
{
    std::string text;
    for (int line = 0; line < lines; ++line)
    {
        text.append(30, static_cast<char>('a' + line));
        text.push_back(' ');
    }
    text.pop_back();
    return text;
}

// The dialog `index` with `lines` rows of text and `answers` answers (check and accept, close, accept, check).
inline void PutADialog(Tables::DialogTable& dialogs, std::size_t index, int lines, int answers)
{
    Tables::DialogRecord& dialog = dialogs[index];
    dialog = Tables::DialogRecord{};
    PutQuestText(dialog.text, TextOfLines(lines));
    dialog.answerCount = answers;
    constexpr std::array<std::int32_t, 4> Actions{1, 2, 3, 1};
    constexpr std::array<std::string_view, 4> Answers{"Acepto", "Me voy", "Dale", "Otra vez"};
    for (std::size_t answer = 0; answer < static_cast<std::size_t>(answers); ++answer)
    {
        PutQuestText(dialog.answers[answer], Answers[answer]);
        dialog.actions[answer] = Actions[answer];
        dialog.next[answer] = 0;
    }
}

// The dialog of a quest state: `lines` rows and `answers` answers, at DialogOfTheQuests + 3 · (answers − 1) + lines
// − 1.
inline std::size_t DialogIndexOf(int lines, int answers)
{
    return static_cast<std::size_t>(DialogOfTheQuests + 3 * (answers - 1) + lines - 1);
}

// The quests: 0 'La primera' (the scroll, 20 items of a kind of the first), 10 to 13 with one to four asked items, 2
// the special NPC's, the dialogs of every size and the NPC's name.
inline void TheQuestTables(Kernel::WorldState& world)
{
    Quests::QuestState& quest = world.States().quest;
    Tables::TablesState& tables = world.States().tables;
    quest.characterClass = 0;
    world.Hero().characterClass = 0;
    world.OwnCharacter().characterClass = 0;
    world.OwnCharacter().level = 20;
    world.OwnCharacter().zen = 5000;
    for (std::size_t record = 0; record < 16; ++record)
    {
        Tables::QuestRecord& item = quest.records[record];
        item = Tables::QuestRecord{};
        item.npcType = 0xeb;
        PutQuestText(item.name, std::format("Mision {}", record));
        const auto asked = static_cast<std::int16_t>(record >= 10 && record <= 13 ? record - 9 : record == 0 ? 1 : 0);
        item.entryCount = asked;
        item.conditionCount = 1;
        for (std::int16_t entry = 0; entry < asked; ++entry)
        {
            Tables::QuestEntry& wanted = item.entries[static_cast<std::size_t>(entry)];
            wanted.byte0 = 1;
            wanted.kind = 1;
            wanted.itemGroup = 14;
            wanted.itemIndex = static_cast<std::uint8_t>(23 + entry);
            wanted.itemCount = static_cast<std::uint8_t>(1 + entry);
            wanted.classes = {1, 0, 0, 0, 0};
        }
        item.conditions[0].byte0 = 1;
        item.conditions[0].needQuest = -1;
        item.conditions[0].minLevel = 10;
        item.conditions[0].zen = 1000;
        item.conditions[0].failDialog = 20;
    }
    quest.records[2].npcType = 0xe5;
    PutQuestText(quest.records[2].name, "La tercera");
    tables.dialogs.assign(Tables::DialogCount, {});
    PutADialog(tables.dialogs, 10, 1, 3);
    PutADialog(tables.dialogs, 11, 2, 2);
    PutADialog(tables.dialogs, 12, 1, 1);
    PutADialog(tables.dialogs, 20, 2, 1);
    tables.dialogs[10].next = {11, 0, 12};
    for (int answers = 1; answers <= 4; ++answers)
    {
        for (int lines = 1; lines <= 3; ++lines)
            PutADialog(tables.dialogs, DialogIndexOf(lines, answers), lines, answers);
    }
    tables.npcNames.assign(Tables::NpcNameCount, {});
    tables.npcNames[0].type = 0xeb;
    PutQuestText(tables.npcNames[0].name, "Sevina");
    tables.npcNames[1].type = 0xe5;
    PutQuestText(tables.npcNames[1].name, "Elisa");
}

// The items the quest `record` asks for, in the inventory: the first `have` of them in full.
inline void GiveTheQuestItems(Kernel::WorldState& world, std::size_t record, int have)
{
    const Tables::QuestRecord& item = world.States().quest.records[record];
    std::size_t cell = 8;
    for (int entry = 0; entry < have && entry < item.entryCount; ++entry)
    {
        const Tables::QuestEntry& wanted = item.entries[static_cast<std::size_t>(entry)];
        for (std::uint8_t copy = 0; copy < wanted.itemCount; ++copy)
        {
            PutInventoryItem(world, cell++, static_cast<std::uint16_t>(wanted.itemGroup * 512 + wanted.itemIndex));
        }
    }
}

// The dialog window (1) or the list (2) of quest `record` in `state`, with dialog `dialog` shown, alone (450) or beside
// the character (260).
inline void PutTheQuestWindow(Kernel::WorldState& world, const Tables::TextTable& texts, std::uint8_t window,
                              std::size_t record, std::uint8_t state, std::size_t dialog, bool beside)
{
    TheCharacter(world, WizardClass);
    TheQuestTables(world);
    world.Panels().character = beside ? 1 : 0;
    Quests::QuestState& quest = world.States().quest;
    quest.x = beside ? QuestBeside : QuestAlone;
    quest.y = 0;
    quest.current = static_cast<std::uint8_t>(record);
    quest.reached = static_cast<std::uint8_t>(record);
    quest.currentState = state;
    world.Panels().delegated.quest = window;
    const Core::Expected<void, std::string> shown = Ui::ShowTheQuestDialog(
        world.DialogBox(), world.Dialogs(), &world.States().tables.dialogs, &texts, static_cast<std::int32_t>(dialog));
    static_cast<void>(shown);
    world.Dialogs() = {};
}

inline void TheQuestDialog(CharacterScene& scene, std::size_t record, std::uint8_t state, int lines, int answers,
                           bool beside)
{
    PutTheQuestWindow(scene.world, *scene.data.text, Quests::QuestDialogWindow, record, state,
                      DialogIndexOf(lines, answers), beside);
}

inline void TheQuestList(CharacterScene& scene, std::uint8_t state, std::uint8_t tab, bool beside)
{
    PutTheQuestWindow(scene.world, *scene.data.text, Quests::QuestListWindow, 0, state, 10, beside);
    scene.world.States().quest.tab = tab;
    scene.world.States().quest.flags = {1, 2, 3, 4};
}

// The y of the first answer of a dialog of `lines` rows and `answers` answers, in a state other than in progress or in
// it.
inline int FirstAnswerTop(int lines, int answers, bool inProgress)
{
    return inProgress ? ((7 - answers - lines) * 18) / 2 + 0x42 + lines * 18 : 0xfa;
}

inline std::vector<FamilyState> QuestStates()
{
    std::vector<FamilyState> states;
    const auto add = [&states](std::string name, SceneSetUp setUp)
    { states.push_back({std::move(name), FamilyWindow::Quest, std::move(setUp), 100}); };
    const auto where = [](bool beside) { return beside ? "junto" : "solo"; };
    for (const bool beside : {false, true})
    {
        const std::string place = where(beside);
        // The finish button: with every item, with one missing, pressed and pressed with the release.
        add(std::format("{}-en-curso-completa", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 2, beside);
                GiveTheQuestItems(scene.world, 11, 2);
            });
        add(std::format("{}-en-curso-falta-uno", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 2, beside);
                GiveTheQuestItems(scene.world, 11, 1);
            });
        for (int asked = 1; asked <= 4; ++asked)
        {
            add(std::format("{}-en-curso-pedidos-{}", place, asked),
                [beside, asked](CharacterScene& scene)
                {
                    const auto record = static_cast<std::size_t>(9 + asked);
                    TheQuestDialog(scene, record, Quests::QuestInProgress, 1, 1, beside);
                    GiveTheQuestItems(scene.world, record, asked - 1);
                });
        }
        add(std::format("{}-terminar-apretado", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 2, beside);
                GiveTheQuestItems(scene.world, 11, 2);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 60, 365};
                scene.world.Mouse().pendingClick = true;
                scene.world.Mouse().leftHeld = true;
            });
        add(std::format("{}-terminar-soltado", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 2, beside);
                GiveTheQuestItems(scene.world, 11, 2);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 60, 365};
                scene.world.Mouse().pendingClick = true;
                scene.world.Mouse().releasedClick = true;
                scene.world.Mouse().leftHeld = true;
            });
        add(std::format("{}-terminar-apretado-faltando", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 2, beside);
                GiveTheQuestItems(scene.world, 11, 1);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 60, 365};
                scene.world.Mouse().pendingClick = true;
                scene.world.Mouse().releasedClick = true;
            });
        // The zen the quest asks for, of each kind of the inventory's.
        for (const std::uint32_t zen : {5000u, 123456u, 1234567u, 12345678u})
        {
            add(std::format("{}-disponible-zen-{}", place, zen),
                [beside, zen](CharacterScene& scene)
                {
                    TheQuestDialog(scene, 0, Quests::QuestAvailable, 2, 3, beside);
                    scene.world.States().quest.zen = zen;
                });
        }
        add(std::format("{}-sin-empezar", place),
            [beside](CharacterScene& scene) { TheQuestDialog(scene, 0, Quests::QuestNotStarted, 2, 3, beside); });
        add(std::format("{}-condicion-fallida", place),
            [beside](CharacterScene& scene) { TheQuestDialog(scene, 0, Quests::QuestConditionFailed, 2, 1, beside); });
        add(std::format("{}-hecha", place),
            [beside](CharacterScene& scene) { TheQuestDialog(scene, 0, Quests::QuestDone, 1, 1, beside); });
        add(std::format("{}-npc-especial", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 2, Quests::QuestNotStarted, 1, 2, beside);
                scene.world.Hero().characterClass = 4;
                scene.world.States().quest.byte6eeda8 = 1;
            });
        add(std::format("{}-npc-especial-clase-3", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 2, Quests::QuestInProgress, 1, 2, beside);
                scene.world.Hero().characterClass = 3;
                scene.world.States().quest.byte6eeda8 = 1;
            });
        add(std::format("{}-npc-sin-nombre", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 0, Quests::QuestNotStarted, 1, 1, beside);
                scene.world.States().quest.records[0].npcType = 0x77;
            });
        add(std::format("{}-cierre-ayuda", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 0, Quests::QuestNotStarted, 1, 1, beside);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 30, 400};
            });
        // The answers: one to four, of one to three lines; in the dialog without the quest the answers start at 250.
        for (int answers = 1; answers <= 4; ++answers)
        {
            for (int lines = 1; lines <= 3; ++lines)
            {
                add(std::format("{}-respuestas-{}x{}", place, answers, lines),
                    [beside, answers, lines](CharacterScene& scene)
                    { TheQuestDialog(scene, 0, Quests::QuestNotStarted, lines, answers, beside); });
            }
        }
        for (int lines = 1; lines <= 3; ++lines)
        {
            add(std::format("{}-en-curso-respuestas-3x{}", place, lines),
                [beside, lines](CharacterScene& scene)
                {
                    TheQuestDialog(scene, 11, Quests::QuestInProgress, lines, 3, beside);
                    GiveTheQuestItems(scene.world, 11, 2);
                });
        }
        for (int answer = 0; answer < 4; ++answer)
        {
            add(std::format("{}-respuesta-{}-encima", place, answer),
                [beside, answer](CharacterScene& scene)
                {
                    TheQuestDialog(scene, 0, Quests::QuestNotStarted, 2, 4, beside);
                    scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 0x6a,
                                            FirstAnswerTop(2, 4, false) + 18 * answer + 5};
                });
        }
        add(std::format("{}-en-curso-respuesta-1-encima", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 11, Quests::QuestInProgress, 2, 3, beside);
                GiveTheQuestItems(scene.world, 11, 2);
                scene.mouse =
                    Ui::Point{(beside ? QuestBeside : QuestAlone) + 0x6a, FirstAnswerTop(2, 3, true) + 18 + 5};
            });
        add(std::format("{}-respuesta-encima-lejos", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 0, Quests::QuestNotStarted, 2, 4, beside);
                // The column is 0x6a either side of 0x236 (Q-C871): this is just past it.
                scene.mouse = Ui::Point{0x236 + 0x6a + 1, FirstAnswerTop(2, 4, false) + 5};
            });
        add(std::format("{}-respuesta-encima-borde", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 0, Quests::QuestNotStarted, 2, 4, beside);
                scene.mouse = Ui::Point{0x236 + 0x6a, FirstAnswerTop(2, 4, false) + 5};
            });
        add(std::format("{}-respuesta-encima-arriba", place),
            [beside](CharacterScene& scene)
            {
                TheQuestDialog(scene, 0, Quests::QuestNotStarted, 2, 4, beside);
                // 10 pixels above the first answer: the division truncates toward 0 (Q-C870).
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 0x6a, FirstAnswerTop(2, 4, false) - 10};
            });
        // The list.
        for (const std::uint8_t state : std::array<std::uint8_t, 3>{0, 1, 2})
        {
            add(std::format("{}-lista-{}", place, state),
                [beside, state](CharacterScene& scene) { TheQuestList(scene, state, 0, beside); });
        }
        add(std::format("{}-lista-estado-3", place),
            [beside](CharacterScene& scene) { TheQuestList(scene, Quests::QuestAvailable, 0, beside); });
        for (const std::uint8_t tab : std::array<std::uint8_t, 2>{1, 2})
        {
            add(std::format("{}-lista-pestania-{}", place, tab),
                [beside, tab](CharacterScene& scene) { TheQuestList(scene, 1, tab, beside); });
        }
        add(std::format("{}-lista-cierre-ayuda", place),
            [beside](CharacterScene& scene)
            {
                TheQuestList(scene, 1, 0, beside);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 30, 400};
            });
        add(std::format("{}-lista-pestania-2-cierre-ayuda", place),
            [beside](CharacterScene& scene)
            {
                TheQuestList(scene, 1, 2, beside);
                scene.mouse = Ui::Point{(beside ? QuestBeside : QuestAlone) + 30, 400};
            });
    }
    // The quest button of the character window.
    add("boton-cerrado",
        [](CharacterScene& scene)
        {
            TheQuestDialog(scene, 0, Quests::QuestNotStarted, 1, 1, true);
            scene.world.Panels().delegated.quest = 0;
        });
    add("boton-cerrado-ayuda",
        [](CharacterScene& scene)
        {
            TheQuestDialog(scene, 0, Quests::QuestNotStarted, 1, 1, true);
            scene.world.Panels().delegated.quest = 0;
            scene.mouse = Ui::Point{510, 400};
        });
    add("boton-abierto", [](CharacterScene& scene) { TheQuestList(scene, 1, 0, true); });
    add("boton-abierto-ayuda",
        [](CharacterScene& scene)
        {
            TheQuestList(scene, 1, 0, true);
            scene.mouse = Ui::Point{510, 400};
        });
    add("boton-abierto-borde",
        [](CharacterScene& scene)
        {
            TheQuestList(scene, 1, 0, true);
            scene.mouse = Ui::Point{505, 395};
        });
    add("cerrado-sin-personaje",
        [](CharacterScene& scene)
        {
            TheQuestList(scene, 1, 0, false);
            scene.world.Panels().delegated.quest = 0;
        });
    return states;
}

// Every state of the three windows, in the order of the data.
inline std::vector<FamilyState> FamilyStates(FamilyWindow window)
{
    switch (window)
    {
    case FamilyWindow::Character:
        return CharacterStates();
    case FamilyWindow::Pet:
        return PetStates();
    case FamilyWindow::Quest:
        return QuestStates();
    }
    return {};
}

// ------------------------------------------------------------------------------------------------------------------
// Drawing a state

// The view's texts, for after.txt's column, listed in the order the ported drawing drew them. Nothing here reads the
// document: its bytes and its order are held by its replays.
inline void NoteTheCharacterTexts(const Hud::CharacterView& view, NotingTextDrawer& text)
{
    for (const std::string* line :
         {&view.name, &view.className, &view.server, &view.level, &view.experience, &view.pointsLine,
          &view.stats[0].text, &view.damage, &view.stats[1].text, &view.defense, &view.speed, &view.stats[2].text,
          &view.life, &view.stats[3].text, &view.mana})
        text.NoteTheDocumentsText(*line);
    if (!view.magic.empty())
        text.NoteTheDocumentsText(view.magic);
    if (!view.skillDamage.empty())
        text.NoteTheDocumentsText(view.skillDamage);
    if (view.pointsShown)
        text.NoteTheDocumentsText(view.points);
    text.NoteTheDocumentsText(view.letters);
    if (view.darkLord)
        text.NoteTheDocumentsText(view.stats[4].text);
    if (view.closeHelp.shown)
        text.NoteTheDocumentsText(view.closeHelp.text);
}

// The pet window's texts, and then the raven label's, in the order the ported drawing drew them, which after.txt
// holds. The list is this function's own: it does not read the documents.
inline void NoteThePetWindowTexts(const Pets::PetView& view, NotingTextDrawer& text)
{
    const auto note = [&text](const std::string& line)
    {
        if (!line.empty())
            text.NoteTheDocumentsText(line);
    };
    if (view.buttonHelp.shown)
        note(view.buttonHelp.text);
    if (!view.windowOpen)
        return;
    if (view.closeHelp.shown)
        note(view.closeHelp.text);
    text.NoteTheDocumentsText(view.title);
    note(view.horseName);
    note(view.title);
    if (view.content == Pets::PetContent::NoHorse || view.content == Pets::PetContent::NoRaven)
    {
        note(view.missing);
        note(view.missing);
        return;
    }
    if (view.content == Pets::PetContent::None)
        return;
    if (view.content == Pets::PetContent::Raven)
        text.NoteTheDocumentsText(view.name);
    else
        note(view.name);
    text.NoteTheDocumentsText(view.level);
    for (const Pets::PetLine& line : view.lines)
        text.NoteTheDocumentsText(line.text);
    if (!view.commandsShown)
        return;
    text.NoteTheDocumentsText(view.commandsTitle);
    for (const std::string& command : view.commands)
        note(command);
    if (view.commandHelp >= 0)
        note(view.commandHelpText);
}

inline void NoteThePetLabelTexts(const Pets::PetView& view, NotingTextDrawer& text)
{
    if (!view.ravenShown)
        return;
    if (!view.ravenName.empty())
        text.NoteTheDocumentsText(view.ravenName);
    if (view.orderHelp.shown)
        text.NoteTheDocumentsText(view.orderHelp.text);
}

// The quest window's texts, and then its button's, in the order its document draws them (the order the ported drawing
// drew them, which after.txt holds).
inline void NoteTheQuestTexts(const Quests::QuestView& view, NotingTextDrawer& text)
{
    const auto note = [&text](const std::string& line)
    {
        if (!line.empty())
            text.NoteTheDocumentsText(line);
    };
    const bool dialog = view.window == Quests::QuestDialogWindow;
    if (dialog && view.finishShown)
    {
        for (const Quests::AskedItem& item : view.askedItems)
            note(item.text);
        note(view.finishLabel);
    }
    else if (dialog && view.zenShown)
    {
        note(view.zenLabel);
        note(view.zenAmount);
    }
    if (view.window == Quests::QuestListWindow)
    {
        for (const std::string& name : view.tabNames)
            note(name);
    }
    if (view.window != 0)
    {
        if (view.closeHelp.shown)
            note(view.closeHelp.text);
        if (view.titleShown)
            text.NoteTheDocumentsText(view.title);
        if (view.questNameShown)
            text.NoteTheDocumentsText(view.questName);
        for (const std::string& line : view.lines)
            note(line);
        for (const Quests::QuestRow& answer : view.answers)
            note(answer.text);
        note(view.state);
        for (const std::string& line : view.thirdTabLines)
            note(line);
        note(view.thirdTabCount);
    }
    if (view.buttonShown && view.buttonHelp.shown)
        note(view.buttonHelp.text);
}

// The window's turn of the HUD's frame: its function on the Right canvas, as the panels call it. The three windows'
// documents are drawn elsewhere (support/CharacterDocuments.h, PetDocuments.h and QuestDocuments.h): here their turns
// only note their texts.
inline Core::Expected<void, std::string> DrawTheFamilyWindow(CharacterScene& scene, FamilyWindow window)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = CharacterContextOf(scene);
    const Ui::HudCanvasScope right(context, Render::Canvas::Right);
    switch (window)
    {
    case FamilyWindow::Character:
    {
        const Hud::CharacterPorts ports{.show = [&scene](const Hud::CharacterView& view)
                                        {
                                            NoteTheCharacterTexts(view, scene.text);
                                            return std::optional<Kernel::CharacterLayout>();
                                        }};
        return Hud::DrawTheCharacterWindow(context, &ports);
    }
    case FamilyWindow::Pet:
        scene.world.States().petWindow.ports = Pets::PetPorts{
            .show = [&scene](Pets::PetLayer layer, const Pets::PetView& view) -> std::optional<Kernel::PetLayout>
            {
                if (layer == Pets::PetLayer::Window)
                    NoteThePetWindowTexts(view, scene.text);
                else
                    NoteThePetLabelTexts(view, scene.text);
                return std::nullopt;
            }};
        return Pets::DrawThePetWindow(context, panels, scene.world.States().petWindow);
    case FamilyWindow::Quest:
        scene.world.States().quest.ports =
            Quests::QuestPorts{.show = [&scene](const Quests::QuestView& view) -> std::optional<Kernel::QuestLayout>
                               {
                                   NoteTheQuestTexts(view, scene.text);
                                   return std::nullopt;
                               }};
        return Quests::DrawTheQuestWindow(context, panels, scene.world.States().quest, scene.world.States().tables);
    }
    return {};
}

// What the batch holds as `window`'s turn begins in a real frame (the spy of test_character_family_scenes.cpp's
// TheRecordedStatesStartFromARealFrame reads it): the first window of the frame to draw finds the opaque blend the
// HUD before it leaves, and the one after an open window finds the default one that window leaves.
inline void EnterAsInTheFrame(Render::SpriteBatch& sprites, const Ui::PanelState& panels, FamilyWindow window)
{
    const bool afterAnOpenWindow =
        window != FamilyWindow::Character &&
        (panels.character != 0 || (window == FamilyWindow::Pet && panels.delegated.quest != 0));
    if (!afterAnOpenWindow)
        sprites.SetBlend(Render::BlendMode::Opaque);
}

// What a state's window drew, and what it left besides its quads.
struct FamilyDrawn
{
    RecordedCase quads;
    std::string after;
    bool drawn = false;
    std::string error;
};

inline std::string AfterLineOf(const FamilyState& state, Core::PixelSize screen, const CharacterScene& scene)
{
    const Kernel::HudState& hud = scene.world.Hud();
    const Kernel::MouseState& mouse = scene.world.Mouse();
    const Quests::QuestState& quest = scene.world.States().quest;
    return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} measure={}x{} character={},{} "
                       "quest={},{} pet={} mouse={},{},{} texts={}",
                       state.name, WindowName(state.window), screen.width, screen.height, scene.random.State(),
                       Render::BitsOf(hud.textColors.text), Render::BitsOf(hud.textColors.background),
                       static_cast<int>(hud.dcFont), hud.arrowsTextWidth, hud.arrowsTextHeight, hud.characterX,
                       hud.characterY, quest.x, quest.y, static_cast<int>(scene.world.Panels().delegated.pet),
                       mouse.pendingClick ? 1 : 0, mouse.releasedClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                       scene.text.Drawn());
}

// What draws a window's turn: DrawTheFamilyWindow by default.
using FamilyDraw = std::function<Core::Expected<void, std::string>(CharacterScene&)>;

// `state` on `screen` as the window draws it (or `draw`), with the scene started as the state sets it.
inline FamilyDrawn DrawnFamilyState(const Tables::GameData& data, const FamilyState& state, Core::PixelSize screen,
                                    const FamilyDraw& draw = {})
{
    const ScopedInterfaceScale scale(state.interfacePercent);
    CharacterScene scene(data);
    scene.sprites.Begin(screen);
    state.setUp(scene);
    EnterAsInTheFrame(scene.sprites, scene.world.Panels(), state.window);
    const Core::Expected<void, std::string> drawn = draw ? draw(scene) : DrawTheFamilyWindow(scene, state.window);
    FamilyDrawn result;
    result.drawn = drawn.HasValue();
    if (!drawn.HasValue())
        result.error = drawn.Error();
    result.quads = RecordedCase{.name = std::format("{} {}", state.name, WindowName(state.window)),
                                .screen = screen,
                                .vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                                       { return InventoryTextureName(scene.store, slot); }),
                                .handOff = HandOffOf(scene.sprites)};
    result.after = AfterLineOf(state, screen, scene);
    return result;
}

// The asked items' 3D origins of a quest state: what the UI pass draws at stage 27, with the rand() and the angles.
inline std::vector<std::string> QuestItemsOf(const Tables::GameData& data, const FamilyState& state,
                                             Core::PixelSize screen)
{
    CharacterScene scene(data);
    scene.sprites.Begin(screen);
    state.setUp(scene);
    UiItemsRig rig;
    rig.models.Begin(Render::Pass3D{});
    rig.special.random = &scene.random;
    rig.special.worldClock = scene.worldClock;
    rig.itemContext.special = &rig.special;
    rig.itemContext.selections = &scene.world.States().itemRender.selections;
    auto pass = Items::MakeUiItemPass(screen);
    Items::UiItemResources resources{.batch = rig.models,
                                     .models = rig.uiModels,
                                     .poseCarry = rig.poseCarry,
                                     .itemContext = rig.itemContext,
                                     .flushSprites = [&scene] { scene.sprites.Restart(); },
                                     .flushModels = [] {},
                                     .pass = pass.HasValue() ? pass.Value() : Items::UiItemPass{}};
    std::vector<std::string> lines{std::format("case {} {}x{}", state.name, screen.width, screen.height)};
    {
        Ui::PanelRegistry panels(scene.world, scene.random);
        Ui::GameHudContext context = CharacterContextOf(scene);
        context.uiItems = &resources;
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const auto drawn = Quests::DrawTheQuestItems(context, scene.world.States().quest, scene.world.States().tables);
        if (!drawn.HasValue())
            lines.push_back("error " + drawn.Error());
    }
    Items::CloseUiItemPass(resources);
    for (const glm::vec3& origin : rig.TriangleOrigins())
    {
        lines.push_back(std::format("origin {:08x} {:08x} {:08x}", std::bit_cast<std::uint32_t>(origin.x),
                                    std::bit_cast<std::uint32_t>(origin.y), std::bit_cast<std::uint32_t>(origin.z)));
    }
    const glm::vec3 angles = scene.world.Hud().uiItemAngles;
    lines.push_back(std::format("after rand={:08x} angles {:08x} {:08x} {:08x}", scene.random.State(),
                                std::bit_cast<std::uint32_t>(angles.x), std::bit_cast<std::uint32_t>(angles.y),
                                std::bit_cast<std::uint32_t>(angles.z)));
    return lines;
}

// The state a press script leaves, after each frame: where the windows are, the mouse's edges and what the quest and
// the pet hold. The test's fixture calls it with its own world, as a free function cannot reach a scene's.
inline std::string CharacterProbe(const Kernel::WorldState& world, std::uint32_t openPanels)
{
    const Kernel::HudState& hud = world.Hud();
    const Kernel::MouseState& mouse = world.Mouse();
    const Quests::QuestState& quest = world.States().quest;
    return std::format("panels={:x} character={},{} mouseOnUi={} mouse={},{},{} pet={} petTab={} quest={} questTab={} "
                       "questAt={},{} questState={} points={}",
                       openPanels, hud.characterX, hud.characterY, static_cast<int>(world.GameUi().mouseOnUi),
                       mouse.pendingClick ? 1 : 0, mouse.releasedClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                       static_cast<int>(world.Panels().delegated.pet), static_cast<int>(world.States().petWindow.tab),
                       static_cast<int>(world.Panels().delegated.quest), static_cast<int>(quest.tab), quest.x, quest.y,
                       static_cast<int>(quest.currentState), world.OwnCharacter().levelUpPoints);
}
} // namespace Client::Tests
