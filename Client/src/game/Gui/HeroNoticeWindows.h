#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/HeroNoticesView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"
#include "Ui/SlidesView.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The HUD's notices' season1 documents (interface step 6, family 5): estados.rml (stage 6, the status icons),
// avisos-heroe.rml (stages 7 to 9) and macro.rml (stage 10), bound to the model "heroNotices", which holds a
// Hud::HeroNoticesView, and marquesina.rml (stage 15, the Slide.bmd banner), bound to the model "slides". The documents
// take no input: the game asks the icons' boxes where its hover once compared the mouse with their rectangles.
namespace Client::GameGui
{
inline constexpr std::string_view HeroNoticesModelName = "heroNotices";
inline constexpr std::string_view SlidesModelName = "slides";
// The documents of "heroNotices", one for each Hud::HeroNoticeLayer in its order, and the banner's.
inline constexpr std::array<std::string_view, 3> HeroNoticeDocuments{"estados", "avisos-heroe", "macro"};
inline constexpr std::array<std::string_view, 1> SlidesDocuments{"marquesina"};

// What contracts.md says of the models besides their fields.
inline constexpr std::string_view HeroNoticesContractNotes =
    "`icons` are the status icons, each at its `left` on row 1: its `atlas` is `habilidad`, `habilidad2`, `comando` or "
    "`estado` (Skill.jpg, Skill2.jpg, command.jpg and StatusIcon.jpg), its `cell` is in the atlas's 8 columns and its "
    "`slot` (0 to 7) is the index of the zone `icon`, where the hover is asked. A warning's row has a `kind`: `rota`, "
    "`casi-rota`, `muy-gastada` or `gastada`. `ink`, `summonInk` and `macroInk` are glColor4f's colours (\"r g b a\") "
    "left by what was drawn before: they tint the icons and texts. `textColor`, `textBackground` and the macro's two "
    "are the DC's colours, 0xAABBGGRR in hex digits. The gauges' corners come already kept on the screen.";
inline constexpr std::string_view SlidesContractNotes =
    "`queues` are the banner's drawn queues, in order: three black strips (`above`, `below`, `band`, their colour "
    "\"0 0 0 a\") and, with `textShown`, the text at `left`, `top`, clipped at the screen's left by `clipLeft` when it "
    "is negative. Its `font` is `normal` or `bold` and its `color` comes with the notice (0xAABBGGRR in hex digits). "
    "For a skin's own letters, which `clipLeft` cannot place, the same text is `notice`, whole and without the spaces "
    "in front, and `run` is how far it went of its way: 0 as it sets out from the right, 100 with its last letter out "
    "at the left. A box at `100 - run` % of the strip, with the text at `-run` % of its own width, comes in and goes "
    "out with the game's, whatever its letters measure. `opacity`, 0 to 1, is the queue's fade, and `noticeColor` "
    "(#rrggbb, or #rrggbbaa if it is not opaque) the notice's colour without it.";

// What the documents show of an icon, a count of arrows and a durability row: the fields as they read them.
struct NoticeIconFields
{
    int slot = 0;
    int left = 0;
    std::string atlas;
    int cell = 0;

    friend bool operator==(const NoticeIconFields&, const NoticeIconFields&) = default;
};

struct NoticeAmmoFields
{
    int left = 0;
    int top = 0;
    std::string text;

    friend bool operator==(const NoticeAmmoFields&, const NoticeAmmoFields&) = default;
};

struct NoticeRowFields
{
    int top = 0;
    std::string text;
    std::string kind;

    friend bool operator==(const NoticeRowFields&, const NoticeRowFields&) = default;
};

// A pet's or the summon's name and gauge.
struct NoticeGaugeFields
{
    bool shown = false;
    int end = 0;
    int top = 0;
    std::string text;
    float left = 0.0f;
    float gaugeTop = 0.0f;
    int fill = 0;
};

struct HeroNoticesFields
{
    std::string ink = "1 1 1 1";
    std::vector<NoticeIconFields> icons;
    std::string textColor;
    std::string textBackground;
    std::vector<NoticeAmmoFields> ammo;
    NoticeGaugeFields helper;
    NoticeGaugeFields summon;
    std::string summonInk = "1 1 1 1";
    bool durabilityShown = false;
    int durabilityLeft = 0;
    std::vector<NoticeRowFields> durability;
    bool macroShown = false;
    int macroTextLeft = 0;
    float macroLeft = 0.0f;
    float macroTop = 0.0f;
    int macroFill = 0;
    std::string macroInk = "1 1 1 1";
    std::string macroTextColor;
    std::string macroTextBackground;
};

// The model "heroNotices": each field of a Hud::HeroNoticesView as its documents read it (helper.end is helperEnd),
// the icons, the counts and the durability rows lists of records.
class GAME_API HeroNoticesModel
{
public:
    HeroNoticesModel();
    // The model keeps pointers to its own variables.
    HeroNoticesModel(const HeroNoticesModel&) = delete;
    HeroNoticesModel& operator=(const HeroNoticesModel&) = delete;
    HeroNoticesModel(HeroNoticesModel&&) = delete;
    HeroNoticesModel& operator=(HeroNoticesModel&&) = delete;
    ~HeroNoticesModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `view`, with `ink` the colour the batch holds where the layer draws, each that differs
    // from what the documents show marked Changed.
    void Fill(Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view, const Render::Color& ink);

private:
    Gui::GuiModel m_model{std::string(HeroNoticesModelName)};
    // What the documents show.
    HeroNoticesFields m_shown;
    std::vector<Gui::GuiRecord> m_icons;
    std::vector<Gui::GuiRecord> m_ammo;
    std::vector<Gui::GuiRecord> m_durability;
};

struct SlideStripFields
{
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::string color;

    friend bool operator==(const SlideStripFields&, const SlideStripFields&) = default;
};

struct SlideQueueFields
{
    SlideStripFields above;
    SlideStripFields below;
    SlideStripFields band;
    bool textShown = false;
    std::string text;
    int left = 0;
    int clipLeft = 0;
    int top = 0;
    std::string font;
    std::string color;
    float opacity = 0.0f;
    std::string notice;
    float run = 0.0f;
    std::string noticeColor;

    friend bool operator==(const SlideQueueFields&, const SlideQueueFields&) = default;
};

struct SlidesFields
{
    std::vector<SlideQueueFields> queues;
};

// The model "slides": the list `queues`, each strip's fields under its name (queue.aboveTop, queue.bandColor...).
class GAME_API SlidesModel
{
public:
    SlidesModel();
    SlidesModel(const SlidesModel&) = delete;
    SlidesModel& operator=(const SlidesModel&) = delete;
    SlidesModel(SlidesModel&&) = delete;
    SlidesModel& operator=(SlidesModel&&) = delete;
    ~SlidesModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    void Fill(const Ui::SlidesView& view);

private:
    Gui::GuiModel m_model{std::string(SlidesModelName)};
    SlidesFields m_shown;
    std::vector<Gui::GuiRecord> m_queues;
};

class GAME_API HeroNoticeWindows
{
public:
    // The skin's four documents (season1's where it lacks one) bound to their models. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<HeroNoticeWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~HeroNoticeWindows();
    HeroNoticeWindows(const HeroNoticeWindows&) = delete;
    HeroNoticeWindows& operator=(const HeroNoticeWindows&) = delete;
    HeroNoticeWindows(HeroNoticeWindows&&) = delete;
    HeroNoticeWindows& operator=(HeroNoticeWindows&&) = delete;

    // The layer's fields from `view`, its document laid out on `canvas` and updated.
    void Show(Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view, const Render::Color& ink,
              const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Hud::HeroNoticeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    void ShowTheSlides(const Ui::SlidesView& view, const Render::CanvasTransform& canvas);
    void DrawTheSlides(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone `icon` of `slot` as the icons' document was last laid out; none for a slot it does not show.
    [[nodiscard]] std::optional<Hud::StatusIconBox> IconBox(int slot) const;

private:
    HeroNoticeWindows();

    // Before the layers, which read them.
    HeroNoticesModel m_notices;
    SlidesModel m_slides;
    std::unique_ptr<DocumentLayers> m_layers;
    std::unique_ptr<DocumentLayers> m_banner;
};
} // namespace Client::GameGui
