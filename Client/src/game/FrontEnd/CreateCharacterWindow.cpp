#include "FrontEnd/CreateCharacterWindow.h"

#include "Assets/TextureSlots.h"
#include "Core/PixelSize.h"
#include "Core/MixedText.h"
#include "Ui/WindowZones.h"
#include "Tables/TextTable.h"
#include "Core/TextCodec.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Kernel/CharacterClass.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/TextureSlot.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "Tables/TextIndex.h"
#include "FrontEnd/SelectionViews.h"
#include "Render/PackedColor.h"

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
// 0x63d1a0: the art of the classes (cha_bt.tga, four frames), and the OK and cancel (message_ok_b_all.tga and
// loding_cancel_b_all.tga).
constexpr Render::TextureSlot CreateClassSlot = Assets::TextureSlots::SelectionCharacterButtons;
constexpr Render::TextureSlot CreateOkSlot = Assets::TextureSlots::OkButton;
constexpr Render::TextureSlot CreateCancelSlot = Assets::TextureSlots::CancelButton;
// 0x63c330's label colours for the five classes: the normal and pressed ones in 0xffe2e2e2, hovered in white, disabled
// in 0xff777777.
constexpr Ui::ButtonColors CreateClassColors{.normal = Render::PackedColor{0xffe2e2e2},
                                             .pressed = Render::PackedColor{0xffe2e2e2},
                                             .hover = Render::PackedColor{0xffffffff},
                                             .checkedNormal = Render::PackedColor{0xffe2e2e2},
                                             .checkedPressed = Render::PackedColor{0xffe2e2e2},
                                             .checkedHover = Render::PackedColor{0xffffffff},
                                             .disabled = Render::PackedColor{0xff777777},
                                             .checkedDisabled = Render::PackedColor{0xff777777}};
constexpr int BoxWidth = 454;
constexpr int BoxHeight = 406;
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
// EM_LIMITTEXT(10) at 0x63d670.
constexpr std::size_t NameBytes = 10;
// The name EDIT draws with DAT_05763554, the normal font.
constexpr Render::Text::FontKind NameFont = Render::Text::FontKind::Normal;
// 0x63c330(108, 26, 0xd, 4, 2, 1, 0, 3, 3, 3, 0): 3 checked (also hovered and pressed) and 0
// disabled, checked or not.
constexpr int CheckedFrame = 3;
constexpr int DisabledFrame = 0;
// The class labels, texts 20 to 24, with the table of 0x63d360.
constexpr std::size_t FirstClassText = Tables::Texts::DarkWizardText;
// Texts 1701 to 1704 label the attributes, and 1738 the Dark Lord's command.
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
Ui::Rect Area(int x, int y, int width, int height)
{
    return Ui::Rect{.x = x, .y = y, .width = width, .height = height};
}
} // namespace

CreateWindowLayout LayoutCreateWindow(Core::PixelSize screen, std::uint8_t characterClass)
{
    return LayoutCreateWindowAt((screen.width - BoxWidth) / 2, (screen.height - BoxHeight) / 2,
                                characterClass == Kernel::ClassNumberOf(Kernel::CharacterClass::DarkLord)
                                    ? DarkLordAttributesHeight
                                    : AttributesHeight,
                                screen);
}

CreateWindowLayout LayoutCreateWindowAt(int x, int y, int attributesHeight, Core::PixelSize screen)
{
    CreateWindowLayout layout{};
    layout.box = Area(x, y, BoxWidth, BoxHeight);
    layout.nameBack = Area(x, y + NameBackTop, NameBackWidth, NameBackHeight);
    layout.attributes = Area(x + RightColumn, y + AttributesTop, AttributesWidth, attributesHeight);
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
      m_classes{Ui::Button(CreateClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(CreateClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(CreateClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(CreateClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame),
                Ui::Button(CreateClassSlot, ClassWidth, ClassHeight, CheckedFrame, DisabledFrame)},
      m_ok(CreateOkSlot, ButtonWidth, ButtonHeight), m_cancel(CreateCancelSlot, ButtonWidth, ButtonHeight),
      m_name(NameBytes, false, Ui::TextField::Charset::Windows1252Xp)
{
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        m_classes[i].SetChecked(i == m_class);
    }
    LabelTheClasses();
}

void CreateCharacterWindow::LabelTheClasses()
{
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        const std::optional<std::string_view> label = Ui::TextAt(m_texts, FirstClassText + i);
        m_classes[i].SetLabel(std::string(label.value_or(std::string_view{})), CreateClassColors);
    }
}

void CreateCharacterWindow::TextsChanged()
{
    LabelTheClasses();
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
    m_zones.Opened();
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

std::string CreateCharacterWindow::Name() const
{
    return m_name.Encoded();
}

void CreateCharacterWindow::SetEncoding(Core::TextEncoding server)
{
    m_name.SetEncoding(server);
}

std::string_view CreateCharacterWindow::Buffer() const
{
    return {m_buffer.data(), m_buffer.size()};
}

void CreateCharacterWindow::CopyTheName()
{
    const std::string name = m_name.Encoded();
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
        // What lies between two control keys reaches the field whole.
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

void CreateCharacterWindow::SetZones(Ui::WindowZones zones)
{
    m_zones.Set(std::move(zones));
}

Ui::Rect CreateCharacterWindow::PreviewBox(Core::PixelSize screen) const
{
    const Ui::Rect box = LayoutCreateWindow(screen, m_class).box;
    return Ui::ZoneOr(m_zones, "vista", -1,
                      Ui::Rect{.x = box.x, .y = box.y, .width = CreatePreviewWidth, .height = CreatePreviewHeight});
}

std::vector<CreateAttribute> CreateCharacterWindow::AttributesOfTheClass() const
{
    std::vector<CreateAttribute> attributes;
    const auto add = [&](std::string_view value, std::size_t label)
    {
        // An absent or empty label is not drawn.
        attributes.push_back(
            CreateAttribute{.value = std::string(value),
                            .label = Core::ReadMixed(Ui::TextAt(m_texts, label).value_or(std::string_view{}))});
    };
    for (std::size_t i = 0; i < Attributes[m_class].size(); ++i)
    {
        add(Attributes[m_class][i], FirstAttributeText + i);
    }
    if (m_class == Kernel::ClassNumberOf(Kernel::CharacterClass::DarkLord))
    {
        add(CommandValue, CommandText);
    }
    return attributes;
}

std::vector<std::string> CreateCharacterWindow::DescriptionOfTheClass() const
{
    const std::optional<std::string_view> description = Ui::TextAt(m_texts, FirstDescriptionText + m_class);
    if (!description || description->empty())
    {
        return {};
    }
    std::vector<std::string> lines = Ui::SplitIntoLines(*description, DescriptionLines, DescriptionBytes);
    for (std::string& line : lines)
    {
        line = Core::ReadMixed(line);
    }
    return lines;
}

CreateView CreateCharacterWindow::View(const Render::Text::ITextMeasure& measure, Core::PixelSize screen) const
{
    const CreateWindowLayout layout = LayoutCreateWindow(screen, m_class);
    CreateView view;
    view.left = layout.box.x;
    view.top = layout.box.y;
    view.attributesHeight = layout.attributes.height;
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        view.classes[i] = m_classes[i].View();
    }
    view.ok = m_ok.View();
    view.cancel = m_cancel.View();
    view.attributes = AttributesOfTheClass();
    view.description = DescriptionOfTheClass();
    const std::string_view name = m_name.Value();
    view.name = name;
    view.nameLeft = layout.nameField.x;
    view.nameTop = layout.nameField.y;
    // The caret goes after the name's width, which the drawer measures: 0 for an empty name.
    view.nameColumns = name.empty() ? 0 : Render::Text::DesignX(measure.Measure(NameFont, name).width, screen);
    m_zones.Drawn();
    return view;
}

void CreateCharacterWindow::Place(Core::PixelSize screen)
{
    CreateWindowLayout layout = LayoutCreateWindow(screen, m_class);
    for (std::size_t i = 0; i < CreatableClassCount; ++i)
    {
        layout.classes[i] = Ui::ZoneOr(m_zones, "class", static_cast<int>(i), layout.classes[i]);
        m_classes[i].SetArea(layout.classes[i]);
    }
    layout.ok = Ui::ZoneOr(m_zones, "ok", -1, layout.ok);
    layout.cancel = Ui::ZoneOr(m_zones, "cancel", -1, layout.cancel);
    m_ok.SetArea(layout.ok);
    m_cancel.SetArea(layout.cancel);
}
} // namespace Client::FrontEnd
