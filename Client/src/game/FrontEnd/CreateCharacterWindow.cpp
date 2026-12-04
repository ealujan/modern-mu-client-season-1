#include "FrontEnd/CreateCharacterWindow.h"

#include "Core/PixelSize.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Kernel/CharacterClass.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "Tables/TextIndex.h"
#include "Assets/TextureSlots.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::FrontEnd
{
namespace
{
constexpr int BoxWidth = 454;
constexpr int BoxHeight = 406;
constexpr Render::TextureSlot NameBackSlot = Assets::TextureSlots::SelectionCharacterId; // Interface\cha_id.tga
constexpr Render::TextureSlot ClassSlot =
    Assets::TextureSlots::SelectionCharacterButtons;                           // Interface\cha_bt.tga, 4 cuadros
constexpr Render::TextureSlot OkSlot = Assets::TextureSlots::OkButton;         // message_ok_b_all.tga, the notice's
constexpr Render::TextureSlot CancelSlot = Assets::TextureSlots::CancelButton; // loding_cancel_b_all.tga
constexpr int NameBackTop = 317;
constexpr int NameBackWidth = 346;
constexpr int NameBackHeight = 38;
constexpr int RightColumn = 346;
constexpr int AttributesTop = 50;
constexpr int AttributesWidth = 108;
constexpr int AttributesHeight = 80;
constexpr int DarkLordAttributesHeight = 96;
constexpr int StripTop = 355;
constexpr int StripHeight = 51;
constexpr int ClassWidth = 108;
constexpr int ClassHeight = 26;
constexpr int FirstClassesTop = 157;
constexpr int LastClassesTop = 246;
constexpr std::size_t FirstOfTheLastClasses = 3;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;
constexpr int ButtonsTop = 325;
constexpr int CancelLeft = 400;
constexpr int NameFieldLeft = 78;
constexpr int NameFieldTop = 338;
// The base of 0x669c70(W, H, −1, 0) and the two black boxes with alpha 0x8f.
constexpr float BaseAlpha = 128.0f / 255.0f;
constexpr float BoxAlpha = 143.0f / 255.0f;
// EM_LIMITTEXT(10) at 0x63d670.
constexpr std::size_t NameBytes = 10;
// 0x63c330(108, 26, 0xd, 4, 2, 1, 0, 3, 3, 3, 0): 3 checked (also hovered and pressed) and 0
// disabled, checked or not.
constexpr int CheckedFrame = 3;
constexpr int DisabledFrame = 0;
// The class labels, texts 20 to 24, with the table of 0x63d360.
constexpr std::size_t FirstClassText = Tables::Texts::DarkWizardText;
constexpr Ui::ButtonColors ClassColors{.normal = Render::PackedColor{0xffe2e2e2},
                                       .pressed = Render::PackedColor{0xffe2e2e2},
                                       .hover = Render::PackedColor{0xffffffff},
                                       .checkedNormal = Render::PackedColor{0xffe2e2e2},
                                       .checkedPressed = Render::PackedColor{0xffe2e2e2},
                                       .checkedHover = Render::PackedColor{0xffffffff},
                                       .disabled = Render::PackedColor{0xff777777},
                                       .checkedDisabled = Render::PackedColor{0xff777777}};
// 0x63e0a0: with DAT_05763560, no background; the values in 0xff00b4ff and the labels (1701 + i) in
// white, at (ax + 76) and (ax + 22), every 17 from ay + 10; the Dark Lord's command at ay + 78.
constexpr Render::Text::TextStyle ValueStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xff00b4ff}}};
constexpr Render::Text::TextStyle LabelStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
constexpr int ValueLeft = 76;
constexpr int LabelLeft = 22;
constexpr int FirstAttributeTop = 10;
constexpr int AttributeStep = 17;
constexpr int CommandTop = 78;
constexpr std::size_t FirstAttributeText = 1701;
constexpr std::size_t CommandText = 1738;
constexpr std::string_view CommandValue = "25";
// The strings of 0x6d657c..0x6d659c: strength, agility, vitality and energy, per class.
constexpr std::array<std::array<std::string_view, 4>, CreatableClassCount> Attributes{{
    {"18", "18", "15", "30"},
    {"28", "20", "25", "10"},
    {"22", "25", "20", "15"},
    {"26", "26", "26", "26"},
    {"26", "20", "20", "15"},
}};
// The description: text 1705 + class in two rows of fewer than 75 bytes (0x632c90), at
// (x + 10, y + 355 + 12 + 19 j), in white.
constexpr std::size_t FirstDescriptionText = 1705;
constexpr std::size_t DescriptionLines = 2;
constexpr std::size_t DescriptionBytes = 75;
constexpr int DescriptionLeft = 10;
constexpr int DescriptionTop = StripTop + 12;
constexpr int DescriptionStep = 19;
// The name EDIT: the text in white (+0x9c) with DAT_05763554, and the caret of the login fields
// (0x468320 was not read in full).
constexpr Render::Text::TextStyle NameStyle{Render::Text::FontKind::Normal,
                                            Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
constexpr std::string_view Caret = "_";

Ui::Rect Area(int x, int y, int width, int height)
{
    return Ui::Rect{.x = x, .y = y, .width = width, .height = height};
}

Render::UiImage BlackBox(const Ui::Rect& area, float alpha)
{
    return Render::UiImage{.slot = std::nullopt,
                           .x = area.x,
                           .y = area.y,
                           .width = area.width,
                           .height = area.height,
                           .color = Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = alpha}};
}
} // namespace

CreateWindowLayout LayoutCreateWindow(Core::PixelSize screen, std::uint8_t characterClass)
{
    const int x = (screen.width - BoxWidth) / 2;
    const int y = (screen.height - BoxHeight) / 2;
    CreateWindowLayout layout{};
    layout.box = Area(x, y, BoxWidth, BoxHeight);
    layout.nameBack = Area(x, y + NameBackTop, NameBackWidth, NameBackHeight);
    layout.attributes =
        Area(x + RightColumn, y + AttributesTop, AttributesWidth,
             characterClass == Kernel::ClassNumberOf(Kernel::CharacterClass::DarkLord) ? DarkLordAttributesHeight
                                                                                       : AttributesHeight);
    layout.strip = Area(x, y + StripTop, BoxWidth, StripHeight);
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        const int top = i < FirstOfTheLastClasses
                            ? FirstClassesTop + ClassHeight * static_cast<int>(i)
                            : LastClassesTop + ClassHeight * static_cast<int>(i - FirstOfTheLastClasses);
        layout.classes[i] = Area(x + RightColumn, y + top, ClassWidth, ClassHeight);
    }
    layout.ok = Area(x + RightColumn, y + ButtonsTop, ButtonWidth, ButtonHeight);
    layout.cancel = Area(x + CancelLeft, y + ButtonsTop, ButtonWidth, ButtonHeight);
    layout.nameField =
        Ui::Point{Render::Text::DesignX(x + NameFieldLeft, screen), Render::Text::DesignY(y + NameFieldTop, screen)};
    return layout;
}

CreateCharacterWindow::CreateCharacterWindow(Ui::TextureSizes sizes, const Tables::TextTable* texts)
    : m_sizes(std::move(sizes)), m_texts(texts),
      m_classes{Ui::Button(ClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(ClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(ClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(ClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(ClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame)},
      m_ok(OkSlot, ButtonWidth, ButtonHeight), m_cancel(CancelSlot, ButtonWidth, ButtonHeight),
      m_name(NameBytes, false, Ui::TextField::Charset::Windows1252Xp)
{
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        const std::optional<std::string_view> label = Ui::TextAt(m_texts, FirstClassText + i);
        m_classes[i].SetLabel(std::string(label.value_or(std::string_view{})), ClassColors);
        m_classes[i].SetChecked(i == m_class);
    }
}

void CreateCharacterWindow::EnableClasses(std::uint8_t creatable)
{
    // Only the five: with a pkt[4] of 5 or more the original writes outside them (Q-C119).
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        m_classes[i].SetEnabled(i <= creatable);
    }
}

void CreateCharacterWindow::Open()
{
    m_open = true;
    m_name.Clear();
    m_buffer.fill('\0');
}

void CreateCharacterWindow::Close()
{
    m_open = false;
    m_name.Clear();
}

bool CreateCharacterWindow::IsOpen() const
{
    return m_open;
}

std::uint8_t CreateCharacterWindow::ChosenClass() const
{
    return m_class;
}

std::string_view CreateCharacterWindow::Name() const
{
    return m_name.Value();
}

std::string_view CreateCharacterWindow::Buffer() const
{
    return {m_buffer.data(), m_buffer.size()};
}

void CreateCharacterWindow::CopyTheName()
{
    const std::string_view name = m_name.Value();
    const std::size_t copied = std::min(name.size(), m_buffer.size() - 1);
    std::copy_n(name.begin(), copied, m_buffer.begin());
    m_buffer[copied] = '\0';
}

void CreateCharacterWindow::TypeInto(const Input::InputState& input)
{
    // The EDIT's subclass (0x467b10) drops Esc and passes Enter to the window; Tab and Enter are not
    // bytes the field takes.
    const std::string_view typed = input.Text();
    std::size_t start = 0;
    for (std::size_t index = 0; index <= typed.size(); ++index)
    {
        if (index < typed.size() && typed[index] != Input::BackspaceChar && typed[index] != Input::TabChar &&
            typed[index] != Input::EnterChar)
        {
            continue;
        }
        // What lies between two control keys reaches the XP page encoder whole.
        m_name.Type(typed.substr(start, index - start));
        if (index < typed.size() && typed[index] == Input::BackspaceChar)
        {
            m_name.Backspace();
        }
        start = index + 1;
    }
}

const Ui::Button& CreateCharacterWindow::ClassButton(std::size_t index) const
{
    return m_classes.at(index);
}

const Ui::Button& CreateCharacterWindow::OkButton() const
{
    return m_ok;
}

bool CreateCharacterWindow::WantsTextInput() const
{
    return m_open;
}

void CreateCharacterWindow::Choose(std::uint8_t characterClass)
{
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        m_classes[i].SetChecked(i == characterClass);
    }
    m_class = characterClass;
}

Ui::Rect CreateCharacterWindow::Bounds(Core::PixelSize screen) const
{
    return Ui::Rect{.x = 0, .y = 0, .width = screen.width, .height = screen.height};
}

std::optional<CreateWindowEvent> CreateCharacterWindow::Step(const Input::InputState& input, Core::PixelSize screen,
                                                             Ui::NewUiTurn turn)
{
    if (!m_open)
    {
        return std::nullopt;
    }
    Place(screen);
    TypeInto(input);
    const std::optional<Ui::Point> mouse = Ui::MouseOfTheTurn(turn, input, screen);
    std::optional<std::uint8_t> clicked;
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        if (m_classes[i].Step(input, mouse, turn.buttonClicked) && !clicked)
        {
            clicked = static_cast<std::uint8_t>(i);
        }
    }
    const bool ok = m_ok.Step(input, mouse, turn.buttonClicked);
    const bool cancel = m_cancel.Step(input, mouse, turn.buttonClicked);
    if (!turn.logic)
    {
        return std::nullopt;
    }
    if (clicked)
    {
        Choose(*clicked);
    }
    if (ok)
    {
        CopyTheName();
        return CreateWindowEvent::Submitted;
    }
    if (cancel)
    {
        Close();
        return CreateWindowEvent::Cancelled;
    }
    if (input.TakePress(Input::Key::Enter))
    {
        CopyTheName();
        return CreateWindowEvent::Submitted;
    }
    if (input.TakePress(Input::Key::Escape))
    {
        Close();
        return CreateWindowEvent::Cancelled;
    }
    return std::nullopt;
}

void CreateCharacterWindow::DrawBase(Render::SpriteBatch& sprites, Core::PixelSize screen) const
{
    if (!m_open)
    {
        return;
    }
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(BlackBox(Area(0, 0, screen.width, screen.height), BaseAlpha));
}

void CreateCharacterWindow::Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    if (!m_open)
    {
        return;
    }
    Place(screen);
    // 0x620a00(1): the normal blend with the texture (the base turned it off).
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    sprites.Image(Ui::PixelImage(NameBackSlot, m_layout.nameBack, m_sizes(NameBackSlot)));
    sprites.Image(BlackBox(m_layout.attributes, BoxAlpha));
    sprites.Image(BlackBox(m_layout.strip, BoxAlpha));
    // The boxes turned the texture off (Q-C75): each button's image, with its slot, turns it back on.
    for (const Ui::Button& button : m_classes)
    {
        sprites.Image(button.Image(m_sizes));
        static_cast<void>(button.DrawLabel(text, screen));
    }
    sprites.Image(m_ok.Image(m_sizes));
    sprites.Image(m_cancel.Image(m_sizes));
    DrawAttributes(text, screen);
    DrawDescription(text, screen);
    DrawTheName(text, screen);
}

void CreateCharacterWindow::DrawAttributes(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const
{
    const Ui::Rect& box = m_layout.attributes;
    const auto drawAttribute = [&](std::string_view value, std::size_t label, int top)
    {
        const int y = Render::Text::DesignY(box.y + top, screen);
        text.Draw(Render::Text::DesignX(box.x + ValueLeft, screen), y, value, ValueStyle);
        if (const std::optional<std::string_view> name = Ui::TextAt(m_texts, label); name && !name->empty())
        {
            text.Draw(Render::Text::DesignX(box.x + LabelLeft, screen), y, *name, LabelStyle);
        }
    };
    for (std::size_t i = 0; i < Attributes[m_class].size(); ++i)
    {
        drawAttribute(Attributes[m_class][i], FirstAttributeText + i,
                      FirstAttributeTop + AttributeStep * static_cast<int>(i));
    }
    if (m_class == Kernel::ClassNumberOf(Kernel::CharacterClass::DarkLord))
    {
        drawAttribute(CommandValue, CommandText, CommandTop);
    }
}

void CreateCharacterWindow::DrawDescription(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const
{
    const std::optional<std::string_view> description = Ui::TextAt(m_texts, FirstDescriptionText + m_class);
    if (!description || description->empty())
    {
        return;
    }
    const std::vector<std::string> lines = Ui::SplitIntoLines(*description, DescriptionLines, DescriptionBytes);
    for (std::size_t j = 0; j < lines.size(); ++j)
    {
        text.Draw(
            Render::Text::DesignX(m_layout.box.x + DescriptionLeft, screen),
            Render::Text::DesignY(m_layout.box.y + DescriptionTop + DescriptionStep * static_cast<int>(j), screen),
            lines[j], LabelStyle);
    }
}

void CreateCharacterWindow::DrawTheName(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const
{
    const std::string_view name = m_name.Value();
    if (!name.empty())
    {
        text.Draw(m_layout.nameField.x, m_layout.nameField.y, name, NameStyle);
    }
    const int width = name.empty() ? 0 : text.Measure(NameStyle.font, name).width;
    text.Draw(m_layout.nameField.x + Render::Text::DesignX(width, screen), m_layout.nameField.y, Caret, NameStyle);
}

void CreateCharacterWindow::Place(Core::PixelSize screen)
{
    m_layout = LayoutCreateWindow(screen, m_class);
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        m_classes[i].MoveTo(Ui::Point{m_layout.classes[i].x, m_layout.classes[i].y});
    }
    m_ok.MoveTo(Ui::Point{m_layout.ok.x, m_layout.ok.y});
    m_cancel.MoveTo(Ui::Point{m_layout.cancel.x, m_layout.cancel.y});
}
} // namespace Client::FrontEnd
