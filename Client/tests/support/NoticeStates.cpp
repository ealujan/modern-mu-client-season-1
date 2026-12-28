#include "support/NoticeScenes.h"

#include "Kernel/WorldState.h"
#include "Tables/ItemCode.h"
#include "Ui/PanelRegistry.h"
#include "Tables/ModelSlot.h"
#include "Ui/Widget.h"
#include "support/EventMaps.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <format>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The recorded states: each through the server's packets and the game's openers; a name that starts with a-mano- has
// something set by hand.
namespace Client::Tests
{
namespace
{
constexpr std::uint8_t Lorencia = 0;
constexpr std::uint8_t DevilSquare = 9;
constexpr std::uint8_t BloodCastle = 11;
constexpr std::uint8_t ChaosCastle = 18;
constexpr std::uint8_t CrywolfMap = 34;

using Setup = std::function<void(NoticeScene&)>;

class States
{
public:
    void Add(NoticePiece piece, std::uint8_t map, std::string name, Setup setup, std::string sameAs = {})
    {
        m_states.push_back({.name = std::move(name),
                            .piece = piece,
                            .open =
                                [map, setup = std::move(setup)](NoticeScene& scene)
                            {
                                scene.Clear(map);
                                setup(scene);
                            },
                            .sameAs = std::move(sameAs)});
    }
    [[nodiscard]] std::vector<NoticeState> Take()
    {
        return std::move(m_states);
    }

private:
    std::vector<NoticeState> m_states;
};

// ---- the countdown ----------------------------------------------------------------------------------------------

// Kinds 3, 6, 12 and 13 show the seconds left. This install writes the others' "% d", which wsprintf leaves as a "d",
// and Blood and Chaos Castle's lines of the same level (kinds 4 and 11, 7 and 14) read the same.
std::string SameCountdownAs(std::uint8_t kind, std::uint32_t elapsed)
{
    if (elapsed > 30000)
        return kind == 1 ? "puntos-sangre-0-meta-0-0" : "cuenta-01-vencida";
    const std::uint8_t root = kind == 11 ? 4 : (kind == 14 ? 7 : kind);
    const bool counts = kind == 3 || kind == 6 || kind == 12 || kind == 13;
    if (elapsed == 0 ? root == kind : counts)
        return {};
    return std::format("cuenta-{:02}-0s", root);
}

void AddTheCountdown(States& states)
{
    struct Time
    {
        std::string_view name;
        std::uint32_t elapsed;
    };
    constexpr std::array<Time, 4> Times{{{"0s", 0}, {"15s", 15000}, {"30s", 30000}, {"vencida", 30001}}};
    for (std::uint8_t kind = 1; kind <= 14; ++kind)
    {
        const std::uint8_t map = kind >= 11 ? ChaosCastle : (kind >= 4 && kind <= 7 ? BloodCastle : DevilSquare);
        for (const Time& time : Times)
        {
            const std::string name = std::format("cuenta-{:02}-{}", kind, time.name);
            states.Add(
                NoticePiece::EventObject, map, name,
                [kind, elapsed = time.elapsed](NoticeScene& scene)
                {
                    scene.Packet(Packets::EventCountdown(static_cast<std::uint8_t>(kind - 1)));
                    scene.inputs.elapsed = elapsed;
                },
                SameCountdownAs(kind, time.elapsed));
        }
    }
}

// ---- the castle's points and time -------------------------------------------------------------------------------

Setup Playing(std::uint8_t state, std::uint16_t remaining, std::uint16_t maximum, std::uint16_t kills,
              float clock = 137.0f)
{
    return [=](NoticeScene& scene)
    {
        scene.Packet(Packets::EventPlayState(state, remaining, maximum, kills));
        scene.inputs.worldClock = clock;
    };
}

void AddTheBloodCastlePoints(States& states)
{
    constexpr std::uint16_t NoTarget = 0xffff;
    struct Time
    {
        std::string_view name;
        std::uint16_t seconds;
    };
    constexpr std::array<Time, 4> Times{{{"16min", 960}, {"14min", 840}, {"4min", 240}, {"0", 0}}};
    struct Target
    {
        std::string_view name;
        std::uint16_t maximum;
        std::uint16_t kills;
    };
    constexpr std::array<Target, 3> Targets{{{"meta-0", 0, 0}, {"meta-100", 100, 37}, {"sin-meta", NoTarget, 0}}};
    for (const std::uint8_t state : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{4}})
    {
        for (const Target& target : Targets)
        {
            for (const Time& time : Times)
            {
                // State 1 draws as state 0 (+0x10 at 1 and 2); 4 is the soccer's text (+0x10 at 5).
                std::string sameAs;
                if (time.seconds == 0)
                    sameAs = "puntos-sangre-0-meta-0-0";
                else if (state == 1)
                    sameAs = std::format("puntos-sangre-0-{}-{}", target.name, time.name);
                else if (state == 4 && target.maximum == NoTarget)
                    sameAs = std::format("puntos-sangre-0-{}-{}", target.name, time.name);
                const std::string name = std::format("puntos-sangre-{}-{}-{}", state, target.name, time.name);
                states.Add(NoticePiece::EventObject, BloodCastle, name,
                           Playing(state, time.seconds, target.maximum, target.kills), sameAs == name ? "" : sameAs);
            }
        }
    }
    // The hundredths under 15 minutes and the red under 5, at their edges; the hundredths follow the world's clock.
    struct Edge
    {
        std::string_view name;
        std::uint16_t seconds;
    };
    for (const auto& [name, seconds] :
         std::array<Edge, 4>{{{"15min-justos", 900}, {"899s", 899}, {"5min-justos", 300}, {"299s", 299}}})
    {
        states.Add(NoticePiece::EventObject, BloodCastle, std::format("puntos-sangre-{}", name),
                   Playing(0, seconds, 100, 37));
    }
    states.Add(NoticePiece::EventObject, BloodCastle, "puntos-sangre-reloj-61", Playing(0, 840, 100, 37, 61.0f));
    states.Add(
        NoticePiece::EventObject, BloodCastle, "puntos-sangre-terminado",
        [](NoticeScene& scene)
        {
            Playing(0, 840, 100, 37)(scene);
            scene.Packet(Packets::EventPlayState(2, 0, 0, 0));
        },
        "puntos-sangre-0-meta-0-0");
    // The object stays after leaving the castle's maps: its match's time is not drawn there.
    states.Add(
        NoticePiece::EventObject, BloodCastle, "puntos-sangre-fuera-del-mapa",
        [](NoticeScene& scene)
        {
            Playing(0, 840, 100, 37)(scene);
            scene.GoTo(Lorencia);
        },
        "puntos-sangre-0-meta-0-0");
}

void AddTheChaosCastlePoints(States& states)
{
    // Each trap area's edges (0x40c2fe: over 0x28, 0x1e and 0x14 and up to 0x2e, 0x24 and 0x1a) and one kill past them.
    for (const std::uint16_t kills : std::array<std::uint16_t, 12>{46, 36, 26, 41, 31, 21, 47, 40, 37, 30, 27, 20})
    {
        states.Add(NoticePiece::EventObject, ChaosCastle, std::format("puntos-caos-{}-de-47", kills),
                   Playing(6, 840, 47, kills));
    }
    states.Add(NoticePiece::EventObject, ChaosCastle, "puntos-caos-estado-5", Playing(5, 840, 47, 46),
               "puntos-sangre-0-meta-0-0");
    states.Add(NoticePiece::EventObject, ChaosCastle, "puntos-caos-sin-meta-4min", Playing(6, 240, 0xffff, 46),
               "puntos-sangre-0-sin-meta-4min");
    states.Add(NoticePiece::EventObject, ChaosCastle, "puntos-caos-16min", Playing(6, 960, 100, 46));
    states.Add(NoticePiece::EventObject, ChaosCastle, "puntos-caos-0", Playing(6, 0, 47, 46),
               "puntos-sangre-0-meta-0-0");
    states.Add(NoticePiece::EventObject, ChaosCastle, "puntos-y-cuenta",
               [](NoticeScene& scene)
               {
                   Playing(6, 840, 47, 46)(scene);
                   scene.Packet(Packets::EventCountdown(11));
                   scene.inputs.elapsed = 3000;
               });
}

// ---- the event time and the war's outcome -----------------------------------------------------------------------

Setup Timed(std::uint8_t kind, std::uint16_t seconds)
{
    return [=](NoticeScene& scene) { scene.Packet(Packets::EventTime(kind, seconds)); };
}

void Open(NoticeScene& scene, std::uint32_t panel)
{
    Crt::CrtRandom scratch;
    Ui::PanelRegistry panels(scene.MutableWorld(), scratch);
    const auto opened = panels.Open(panel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
}

void AddTheEventTime(States& states)
{
    for (const std::uint8_t kind : {std::uint8_t{0}, std::uint8_t{3}})
    {
        for (const std::uint16_t seconds : std::array<std::uint16_t, 6>{600, 61, 60, 59, 9, 659})
        {
            // Kind 3's line holds the seconds past the minute alone: 60 reads as 600, 659 as 59.
            std::string sameAs;
            if (kind == 3 && (seconds == 60 || seconds == 659))
                sameAs = seconds == 60 ? "tiempo-3-600s" : "tiempo-3-59s";
            states.Add(NoticePiece::Time, Lorencia, std::format("tiempo-{}-{}s", kind, seconds), Timed(kind, seconds),
                       std::move(sameAs));
        }
        states.Add(NoticePiece::Time, Lorencia, std::format("tiempo-{}-660s", kind), Timed(kind, 660), "tiempo-nada");
    }
    states.Add(NoticePiece::Time, Lorencia, "tiempo-nada", Timed(0, 0));
    for (const std::uint16_t seconds : std::array<std::uint16_t, 2>{600, 9})
    {
        states.Add(NoticePiece::Time, Lorencia, std::format("tiempo-{}s-con-inventario", seconds),
                   [seconds](NoticeScene& scene)
                   {
                       scene.Packet(Packets::EventTime(0, seconds));
                       Open(scene, Ui::InventoryPanel);
                   });
    }
    states.Add(NoticePiece::Time, Lorencia, "tiempo-600s-con-inventario-y-personaje",
               [](NoticeScene& scene)
               {
                   scene.Packet(Packets::EventTime(0, 600));
                   Open(scene, Ui::InventoryPanel);
                   Open(scene, Ui::CharacterPanel);
               });
}

struct War
{
    std::string_view first = "Teros";
    std::uint16_t firstScore = 20;
    std::string_view second = "Talas";
    std::uint16_t secondScore = 10;
    std::uint8_t present = 0;
};

Setup Outcome(War war, Ui::Point mouse = {-100, -100})
{
    return [=](NoticeScene& scene)
    {
        scene.Packet(Packets::GuildWarOutcome(war.present, war.first, war.firstScore, war.second, war.secondScore));
        scene.inputs.mouse = mouse;
    };
}

void AddTheOutcome(States& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { states.Add(NoticePiece::Time, Lorencia, "guerra-" + name, std::move(setup), std::move(sameAs)); };
    add("gana-el-primero", Outcome({}));
    add("gana-el-segundo", Outcome({.firstScore = 10, .secondScore = 20}));
    add("empate", Outcome({.firstScore = 15, .secondScore = 15}));
    add("nombres-de-1", Outcome({.first = "A", .second = "Z"}));
    // The tenth byte of each name without a zero after it: the second's goes on into its score's bytes.
    add("nombres-de-10",
        Outcome({.first = "Guardianes", .firstScore = 65535, .second = "Caminantes", .secondScore = 0x4241}));
    add("nombres-acentuados", Outcome({.first = "\xD1"
                                                "and\xFA\xE9s",
                                       .second = "\xC1guilas"}));
    add("sin-primer-nombre", Outcome({.first = ""}), "tiempo-nada");
    add("presente-2", Outcome({.present = 2}), "guerra-gana-el-primero");
    add("presente-3-ignorado", Outcome({.present = 3}), "tiempo-nada");
    // The button's art lights with the mouse over (285, 280, 70, 20), its right and bottom edges out.
    add("boton-encima", Outcome({}, {320, 290}));
    add("boton-borde-izquierdo", Outcome({}, {285, 290}), "guerra-boton-encima");
    add("boton-borde-derecho", Outcome({}, {354, 290}), "guerra-boton-encima");
    add("boton-borde-de-arriba", Outcome({}, {320, 280}), "guerra-boton-encima");
    add("boton-borde-de-abajo", Outcome({}, {320, 299}), "guerra-boton-encima");
    add("fuera-izquierda", Outcome({}, {284, 290}), "guerra-gana-el-primero");
    add("fuera-derecha", Outcome({}, {355, 290}), "guerra-gana-el-primero");
    add("fuera-arriba", Outcome({}, {320, 279}), "guerra-gana-el-primero");
    add("fuera-abajo", Outcome({}, {320, 300}), "guerra-gana-el-primero");
    add("con-tiempo",
        [](NoticeScene& scene)
        {
            Outcome({})(scene);
            scene.Packet(Packets::EventTime(0, 59));
        });
}

// ---- Crywolf ----------------------------------------------------------------------------------------------------

constexpr std::array<std::uint8_t, 5> FullAltars{2, 2, 2, 2, 2};

// The defense: BD 00 to the stage, BD 02's altars and light, BD 05's count and the boss's life.
struct Defense
{
    std::uint8_t stage = 4;
    std::array<std::uint8_t, 5> altars = FullAltars;
    std::uint32_t light = 50;
    std::uint8_t count = 3;
    std::uint32_t life = 0;
};

void Defend(NoticeScene& scene, const Defense& defense)
{
    scene.Packet(Packets::CrywolfStage(0, defense.stage));
    scene.Packet(Packets::CrywolfAltars(defense.light, defense.altars));
    scene.Packet(Packets::CrywolfBoss(defense.life, defense.count));
}

Setup Defending(Defense defense)
{
    return [defense](NoticeScene& scene) { Defend(scene, defense); };
}

void AddTheDefense(States& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { states.Add(NoticePiece::Crywolf, CrywolfMap, "crywolf-" + name, std::move(setup), std::move(sameAs)); };
    add("estado", Defending({}));
    for (const std::uint8_t altar : std::array<std::uint8_t, 9>{0x00, 0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x13, 0x22})
    {
        std::string sameAs;
        if (altar == 0x02)
            sameAs = "crywolf-estado";
        else if (altar == 0x22)
            sameAs = "crywolf-estado";
        else if (altar == 0x03)
            sameAs = "crywolf-altares-00";
        else if (altar == 0x13)
            sameAs = "crywolf-altares-10";
        add(std::format("altares-{:02x}", altar), Defending({.altars = {altar, altar, altar, altar, altar}}), sameAs);
    }
    add("altares-mezclados", Defending({.altars = {0x00, 0x01, 0x02, 0x11, 0x12}}));
    add("luz-0", Defending({.light = 0}));
    add("luz-100", Defending({.light = 100}));
    add("cuenta-0", Defending({.count = 0}));
    add("etapa-3-consejo-inicial", Defending({.stage = 3}));
    // The boss's bar slides down to 21 by one each drawing and shows from then on.
    add("jefe-bajando-0", Defending({.life = 100}));
    for (const int frames : {10, 20})
    {
        add(std::format("jefe-bajando-{}", frames),
            [frames](NoticeScene& scene)
            {
                Defend(scene, {.life = 100});
                scene.DrawCrywolf(frames);
            });
    }
    for (const std::uint32_t life : {1u, 50u, 100u})
    {
        add(std::format("jefe-vida-{}", life),
            [life](NoticeScene& scene)
            {
                Defend(scene, {.life = life});
                scene.DrawCrywolf(21);
            });
    }
    add("jefe-subiendo",
        [](NoticeScene& scene)
        {
            Defend(scene, {.life = 100});
            scene.DrawCrywolf(21);
            scene.Packet(Packets::CrywolfBoss(0, 3));
            scene.DrawCrywolf(10);
        });
    // The clock: BD 04 in stage 4. The seconds count a change of second per drawing, from 0 on the first.
    const auto clock = [&add](std::string name, std::uint32_t seen, std::uint32_t elapsed, std::uint32_t life)
    {
        add("reloj-" + name,
            [seen, elapsed, life](NoticeScene& scene)
            {
                Defend(scene, {.life = life});
                scene.Packet(Packets::CrywolfTimer(10));
                scene.DrawCrywolf(1);
                if (seen != 0)
                    scene.DrawCrywolf(life != 0 ? 21 : 1, seen);
                scene.inputs.elapsed = elapsed;
            });
    };
    clock("10-00", 0, 0, 0);
    clock("10-58", 1000, 2000, 0);
    clock("9-00", 1000, 61000, 0);
    add("reloj-9-59",
        [](NoticeScene& scene)
        {
            Defend(scene, {});
            scene.Packet(Packets::CrywolfTimer(10));
            scene.DrawCrywolf(1);
            scene.DrawCrywolf(1, 61000);
            scene.inputs.elapsed = 62000;
        });
    clock("pasado-el-total", 1000, 660000, 0);
    clock("alarma", 1000, 2000, 100);
    // The five tips of stage 3: the timer fires every 10 s of the clock.
    for (int tip = 0; tip <= 3; ++tip)
    {
        add(
            std::format("consejo-{}", tip),
            [tip](NoticeScene& scene)
            {
                Defend(scene, {.stage = 3});
                for (int fired = 0; fired <= tip; ++fired)
                {
                    const auto start = static_cast<std::uint32_t>(100000 + fired * 20000);
                    if (fired > 0)
                        scene.DrawCrywolf(1, start);
                    scene.DrawCrywolf(1, start + 10000);
                }
                scene.inputs.elapsed = static_cast<std::uint32_t>(100000 + tip * 20000 + 10001);
            },
            tip == 0 ? "crywolf-etapa-3-consejo-inicial-disparado" : "");
    }
    // The tip after the last is the first.
    add(
        "consejo-4",
        [](NoticeScene& scene)
        {
            Defend(scene, {.stage = 3});
            for (int fired = 0; fired <= 4; ++fired)
            {
                const auto start = static_cast<std::uint32_t>(100000 + fired * 20000);
                if (fired > 0)
                    scene.DrawCrywolf(1, start);
                scene.DrawCrywolf(1, start + 10000);
            }
            scene.inputs.elapsed = 100000 + 4 * 20000 + 10001;
        },
        "crywolf-consejo-0");
    add("etapa-3-con-jefe",
        [](NoticeScene& scene)
        {
            Defend(scene, {.stage = 3, .life = 50});
            scene.DrawCrywolf(21);
        });
    // The end's notice goes on when the next defense starts: the state draws over it.
    add("estado-con-aviso",
        [](NoticeScene& scene)
        {
            scene.Packet(Packets::CrywolfRank(2, 123456789));
            scene.Packet(Packets::CrywolfStage(0, 5));
            scene.DrawCrywolf(30);
            Defend(scene, {});
        });
    add("etapa-3-consejo-inicial-disparado",
        [](NoticeScene& scene)
        {
            Defend(scene, {.stage = 3});
            scene.inputs.elapsed = 100000;
        });
}

// The notice: BD 00 to stage 5 (the event's end) with a state that is not war: 0 is peace (banner 0x6c1), 1 keeps the
// banner 0x6c0. `frames` drawings later.
void AddTheNotice(States& states)
{
    struct Moment
    {
        std::string_view name;
        int frames;
    };
    // The count is 1 at the packet and the recorded drawing raises it first: 32 arrives, 35 is the alpha's peak, 400
    // turns the message to 0 and past 479 / 15 on the way out the notice goes. The rank is 390 units out and comes 15
    // a drawing.
    constexpr std::array<Moment, 12> Moments{{{"entra-0", 0},
                                              {"entra-16", 15},
                                              {"rango-a-15", 24},
                                              {"rango-llegado", 25},
                                              {"llegado", 30},
                                              {"queda-pico", 33},
                                              {"queda-bajando", 50},
                                              {"queda-ultimo", 397},
                                              {"sale-0", 398},
                                              {"sale-16", 414},
                                              {"sale-31", 429},
                                              {"ido", 430}}};
    for (const std::uint8_t state : {std::uint8_t{0}, std::uint8_t{1}})
    {
        for (const Moment& moment : Moments)
        {
            const std::string name = std::format("crywolf-aviso-{}-{}", state == 0 ? "exito" : "fracaso", moment.name);
            states.Add(
                NoticePiece::Crywolf, CrywolfMap, name,
                [state, frames = moment.frames](NoticeScene& scene)
                {
                    scene.Packet(Packets::CrywolfRank(2, 123456789));
                    scene.Packet(Packets::CrywolfStage(state, 5));
                    scene.DrawCrywolf(frames);
                },
                moment.name == "ido" ? (state == 0 ? "" : "crywolf-aviso-exito-ido") : "");
        }
    }
    // The nine digits and each rank's letter, with the rank arrived.
    struct Place
    {
        std::string_view name;
        std::uint8_t rank;
        std::uint32_t experience;
    };
    for (const auto& [name, rank, experience] : std::array<Place, 6>{{{"0-0", 0, 0},
                                                                      {"1-7", 1, 7},
                                                                      {"2-90", 2, 90},
                                                                      {"3-mil", 3, 1000},
                                                                      {"4-nueve", 4, 987654321},
                                                                      {"0-diez", 0, 1234567890}}})
    {
        states.Add(NoticePiece::Crywolf, CrywolfMap, std::format("crywolf-rango-{}", name),
                   [placed = rank, earned = experience](NoticeScene& scene)
                   {
                       scene.Packet(Packets::CrywolfRank(placed, earned));
                       scene.Packet(Packets::CrywolfStage(0, 5));
                       scene.DrawCrywolf(31);
                   });
    }
}

// BD 08's places. Names of up to 10 bytes; classes 0 to 4, the second classes (with something above bit 2) and 5 to 7,
// which keep the name.
std::vector<Packets::Ranked> Places(std::size_t count, std::array<std::uint8_t, 5> classes)
{
    constexpr std::array<std::string_view, 5> Names{"Guardianes",
                                                    "\xD1"
                                                    "and\xFA",
                                                    "Z", "\xC1guila Real", "Ombu"};
    constexpr std::array<std::uint32_t, 5> Points{2147483647, 123456, 1000, 1, 0};
    std::vector<Packets::Ranked> places;
    for (std::size_t at = 0; at < count; ++at)
    {
        places.push_back({.place = static_cast<std::uint8_t>(at),
                          .name = Names.at(at),
                          .score = Points.at(at),
                          .classByte = classes.at(at)});
    }
    return places;
}

// The won or lost lines follow the notice's message (1 while it is up), not the battle's state: `noticeGone` draws
// it past its frames first.
Setup Results(bool won, std::size_t count, std::array<std::uint8_t, 5> classes, Ui::Point mouse, bool noticeGone)
{
    return [=](NoticeScene& scene)
    {
        scene.Packet(Packets::CrywolfStage(won ? 0 : 1, 5));
        if (noticeGone)
            scene.DrawCrywolf(431);
        const auto places = Places(count, classes);
        scene.Packet(Packets::CrywolfRanking(places));
        scene.inputs.mouse = mouse;
    };
}

// A winning end, or a losing one once its notice is gone.
Setup Results(bool won, std::size_t count, std::array<std::uint8_t, 5> classes, Ui::Point mouse = {-100, -100})
{
    return Results(won, count, classes, mouse, !won);
}

void AddTheResults(States& states)
{
    constexpr std::array<std::uint8_t, 5> Base{0, 1, 2, 3, 4};
    const auto add = [&states](std::string name, std::uint8_t map, Setup setup, std::string sameAs = {})
    { states.Add(NoticePiece::Crywolf, map, "crywolf-resultado-" + name, std::move(setup), std::move(sameAs)); };
    for (std::size_t count = 1; count <= 5; ++count)
        add(std::format("ganado-{}", count), CrywolfMap, Results(true, count, Base));
    add("perdido-5", CrywolfMap, Results(false, 5, Base));
    add("perdido-1", CrywolfMap, Results(false, 1, Base));
    // The failure banner still up: the lines of the won one. A won end with its notice gone: the lost one's.
    add("perdido-con-aviso", CrywolfMap, Results(false, 5, Base, {-100, -100}, false));
    add("ganado-sin-aviso", CrywolfMap, Results(true, 5, Base, {-100, -100}, true), "crywolf-resultado-perdido-5");
    // Places 1 and 3 without points: each keeps its gap.
    add("con-huecos", CrywolfMap,
        [](NoticeScene& scene)
        {
            scene.Packet(Packets::CrywolfStage(0, 5));
            auto places = Places(5, {0, 1, 2, 3, 4});
            std::erase_if(places, [](const Packets::Ranked& one) { return one.place % 2 != 0; });
            scene.Packet(Packets::CrywolfRanking(places));
        });
    add("segundas-clases", CrywolfMap, Results(true, 5, {8, 9, 10, 11, 12}));
    add("clases-desconocidas", CrywolfMap, Results(true, 5, {5, 6, 7, 13, 255}));
    add("boton-encima", CrywolfMap, Results(true, 1, Base, {327, 315}));
    add("boton-borde-izquierdo", CrywolfMap, Results(true, 1, Base, {301, 315}), "crywolf-resultado-boton-encima");
    add("boton-borde-derecho", CrywolfMap, Results(true, 1, Base, {353, 315}), "crywolf-resultado-boton-encima");
    add("boton-borde-de-arriba", CrywolfMap, Results(true, 1, Base, {327, 301}), "crywolf-resultado-boton-encima");
    add("boton-borde-de-abajo", CrywolfMap, Results(true, 1, Base, {327, 329}), "crywolf-resultado-boton-encima");
    add("fuera-izquierda", CrywolfMap, Results(true, 1, Base, {300, 315}), "crywolf-resultado-ganado-1");
    add("fuera-derecha", CrywolfMap, Results(true, 1, Base, {354, 315}), "crywolf-resultado-ganado-1");
    add("fuera-arriba", CrywolfMap, Results(true, 1, Base, {327, 300}), "crywolf-resultado-ganado-1");
    add("fuera-abajo", CrywolfMap, Results(true, 1, Base, {327, 330}), "crywolf-resultado-ganado-1");
    // By hand: 0x723bdc at 5, which the step writes with the button down over it, and the drawing closes with it.
    states.Add(NoticePiece::Crywolf, CrywolfMap, "a-mano-resultado-boton-apretado",
               [](NoticeScene& scene)
               {
                   Results(true, 1, {0, 1, 2, 3, 4}, {327, 315})(scene);
                   scene.MutableWorld().Crywolf().ui.dwords723bdc[0] = 5;
               });
    // The results are drawn on any map; only Crywolf's step closes them.
    add("en-lorencia", Lorencia, Results(true, 1, Base), "crywolf-resultado-ganado-1");
    add("con-el-estado", CrywolfMap,
        [](NoticeScene& scene)
        {
            Defend(scene, {});
            scene.Packet(Packets::CrywolfRanking(Places(5, {0, 1, 2, 3, 4})));
        });
}

// ---- the contract -----------------------------------------------------------------------------------------------

constexpr std::uint8_t ElfClass = 2;

// The defense in stage 4, the hero an elf who clicks the altar 0.
Setup Asking(Ui::Point mouse = {-100, -100}, std::uint8_t altar = 2)
{
    return [=](NoticeScene& scene)
    {
        Defend(scene, {.altars = {altar, 2, 2, 2, 2}});
        scene.TheHero(ElfClass, 400);
        scene.ClickTheAltar(0);
        scene.inputs.mouse = mouse;
    };
}

void AddTheContract(States& states)
{
    const auto add = [&states](std::string name, Setup setup, std::string sameAs = {})
    { states.Add(NoticePiece::Contract, CrywolfMap, "contrato-" + name, std::move(setup), std::move(sameAs)); };
    add("cerrado", Defending({}));
    add("pregunta", Asking());
    add("pregunta-sobre-no", Asking({357, 265}));
    add("pregunta-sobre-si", Asking({277, 265}));
    // The buttons' boxes, without their edges: No (330, 384), Yes (250, 304), both (250, 280).
    add("pregunta-no-borde-izquierdo", Asking({331, 265}), "contrato-pregunta-sobre-no");
    add("pregunta-no-borde-derecho", Asking({383, 265}), "contrato-pregunta-sobre-no");
    add("pregunta-si-borde-izquierdo", Asking({251, 265}), "contrato-pregunta-sobre-si");
    add("pregunta-si-borde-derecho", Asking({303, 265}), "contrato-pregunta-sobre-si");
    add("pregunta-borde-de-arriba", Asking({277, 251}), "contrato-pregunta-sobre-si");
    add("pregunta-borde-de-abajo", Asking({277, 279}), "contrato-pregunta-sobre-si");
    add("pregunta-fuera-izquierda", Asking({250, 265}), "contrato-pregunta");
    add("pregunta-fuera-derecha", Asking({384, 265}), "contrato-pregunta");
    add("pregunta-fuera-arriba", Asking({277, 250}), "contrato-pregunta");
    add("pregunta-fuera-abajo", Asking({277, 280}), "contrato-pregunta");
    add("pregunta-fuera-entre-los-dos", Asking({317, 265}), "contrato-pregunta");
    add("si-apretado",
        [](NoticeScene& scene)
        {
            Asking({277, 265})(scene);
            scene.PressTheContract({277, 265});
        });
    // By hand: the No's press opens the notice at once, so no frame draws the question with 0x723bdc at 1.
    states.Add(NoticePiece::Contract, CrywolfMap, "a-mano-contrato-no-apretado",
               [](NoticeScene& scene)
               {
                   Asking({357, 265})(scene);
                   scene.MutableWorld().Crywolf().ui.dwords723bdc[0] = 1;
               });
    // Out of the defense the window stays open and nothing of it is drawn.
    add(
        "pregunta-fuera-de-la-defensa",
        [](NoticeScene& scene)
        {
            Asking()(scene);
            scene.Packet(Packets::CrywolfStage(0, 5));
        },
        "contrato-cerrado");
    add("altar-ya-contratado", Asking({-100, -100}, 0x12));
    add("altar-agotado", Asking({-100, -100}, 0x00));
    // The notice's OK (290, 344) x (250, 280), after the No.
    const auto refused = [](Ui::Point mouse)
    {
        return [mouse](NoticeScene& scene)
        {
            Asking()(scene);
            scene.PressTheContract({357, 265});
            scene.inputs.mouse = mouse;
        };
    };
    add("aviso-rechazado", refused({-100, -100}));
    add("aviso-sobre-ok", refused({317, 265}));
    add("aviso-ok-borde-izquierdo", refused({291, 265}), "contrato-aviso-sobre-ok");
    add("aviso-ok-borde-derecho", refused({343, 265}), "contrato-aviso-sobre-ok");
    add("aviso-ok-borde-de-arriba", refused({317, 251}), "contrato-aviso-sobre-ok");
    add("aviso-ok-borde-de-abajo", refused({317, 279}), "contrato-aviso-sobre-ok");
    add("aviso-ok-fuera-izquierda", refused({290, 265}), "contrato-aviso-rechazado");
    add("aviso-ok-fuera-derecha", refused({344, 265}), "contrato-aviso-rechazado");
    add("aviso-ok-fuera-arriba", refused({317, 250}), "contrato-aviso-rechazado");
    add("aviso-ok-fuera-abajo", refused({317, 280}), "contrato-aviso-rechazado");
    add("ok-apretado",
        [refused](NoticeScene& scene)
        {
            refused({317, 265})(scene);
            scene.PressTheContract({317, 265});
        });
    add("si-con-mascota",
        [](NoticeScene& scene)
        {
            Asking({277, 265})(scene);
            scene.MutableWorld().Hero().pet.model =
                static_cast<std::uint16_t>(Tables::Number(Tables::ItemModels::HornOfDinorant));
            scene.PressTheContract({277, 265});
            scene.inputs.mouse = {-100, -100};
        });
    // BD 03's answers: it failed under level 350 (two lines) and at it (one), and it was signed.
    const auto answered = [](std::uint8_t result, std::uint16_t level)
    {
        return [result, level](NoticeScene& scene)
        {
            Defend(scene, {});
            scene.TheHero(ElfClass, level);
            scene.Packet(Packets::CrywolfContractResult(result, 0x12, 0x13c));
        };
    };
    add("respuesta-fallo", answered(0, 100));
    add("respuesta-fallo-nivel", answered(0, 350));
    add("respuesta-firmado", answered(1, 400));
}
} // namespace

std::span<const NoticeState> NoticeStates()
{
    static const std::vector<NoticeState> All = []
    {
        States states;
        AddTheCountdown(states);
        AddTheBloodCastlePoints(states);
        AddTheChaosCastlePoints(states);
        AddTheEventTime(states);
        AddTheOutcome(states);
        AddTheDefense(states);
        AddTheNotice(states);
        AddTheResults(states);
        AddTheContract(states);
        return states.Take();
    }();
    return All;
}

std::string RootOf(std::string name)
{
    const std::span<const NoticeState> states = NoticeStates();
    for (std::size_t steps = 0; steps < states.size(); ++steps)
    {
        const auto found =
            std::ranges::find_if(states, [&name](const NoticeState& state) { return state.name == name; });
        if (found == states.end() || found->sameAs.empty())
            break;
        name = found->sameAs;
    }
    return name;
}
} // namespace Client::Tests
