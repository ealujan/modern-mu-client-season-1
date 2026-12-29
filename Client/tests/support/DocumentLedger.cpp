#include "support/DocumentLedger.h"

#include "Render/GuiDrawList.h"

#include <glm/ext/vector_float4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <span>
#include <functional>
#include <ios>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
namespace
{
DocumentLedger* s_alive = nullptr;

// The mark's blue, and the step between two values of its red and green, far enough apart to be read back after an
// element's opacity has scaled and rounded them.
constexpr int MarkBlue = 248;
constexpr int Step = 16;
constexpr int Half = Step / 2;

[[nodiscard]] bool IsADocument(std::string_view text)
{
    return text.find("<rml") != std::string_view::npos && text.find("<template name") == std::string_view::npos;
}

// The mark's number, or none for a command that is not a mark.
[[nodiscard]] std::optional<std::size_t> MarkOf(const Render::GuiDrawList& list, const Render::GuiDrawCommand& command)
{
    const std::span<const Render::GuiVertex> vertices = list.Vertices(command.mesh);
    if (command.texture || command.blend != Render::GuiBlend::Premultiplied || vertices.size() != 4)
        return std::nullopt;
    const glm::vec4 color = vertices.front().color;
    if (color.a <= 0.0f)
        return std::nullopt;
    const auto byte = [&color](float channel) { return static_cast<int>(std::lround(channel / color.a * 255.0f)); };
    if (std::abs(byte(color.b) - MarkBlue) > 2)
        return std::nullopt;
    const int low = byte(color.r) / Step;
    const int high = byte(color.g) / Step;
    return static_cast<std::size_t>(high * Step + low);
}
} // namespace

DocumentLedger::DocumentLedger()
{
    s_alive = this;
}

DocumentLedger::~DocumentLedger()
{
    s_alive = nullptr;
}

std::string DocumentLedger::Marked(std::string_view path, std::string text)
{
    const std::filesystem::path file(path);
    const std::size_t end = text.rfind("</body>");
    if (s_alive == nullptr || file.extension() != ".rml" || !IsADocument(text) || end == std::string::npos)
        return text;
    const std::size_t number = s_alive->NumberOf(file.stem().string());
    text.insert(end, std::format("<mu-ledger style=\"display: block; position: absolute; left: 0px; top: 0px; "
                                 "width: 1px; height: 1px; z-index: 10000; pointer-events: none; "
                                 "background-color: rgb({}, {}, {});\"/>",
                                 number % Step * Step + Half, number / Step * Step + Half, MarkBlue));
    return text;
}

void DocumentLedger::Note(const Render::GuiDrawList& list)
{
    if (s_alive != nullptr)
        s_alive->Read(list);
}

std::size_t DocumentLedger::NumberOf(const std::string& name)
{
    const auto found = std::ranges::find(m_names, name);
    if (found != m_names.end())
        return static_cast<std::size_t>(found - m_names.begin());
    m_names.push_back(name);
    return m_names.size() - 1;
}

void DocumentLedger::Read(const Render::GuiDrawList& list)
{
    bool drewSomething = false;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const std::optional<std::size_t> mark = MarkOf(list, command);
        if (!mark || *mark >= m_names.size())
        {
            drewSomething =
                drewSomething || std::ranges::any_of(list.Vertices(command.mesh), [](const Render::GuiVertex& vertex)
                                                     { return vertex.color.a > 0.0f; });
            continue;
        }
        if (drewSomething)
            m_drawn.insert(m_names[*mark]);
        drewSomething = false;
    }
}

std::set<std::string, std::less<>> DocumentsOf(const std::filesystem::path& skin)
{
    std::set<std::string, std::less<>> documents;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(skin))
    {
        if (entry.path().extension() != ".rml")
            continue;
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        if (IsADocument(text))
            documents.insert(entry.path().stem().string());
    }
    return documents;
}
} // namespace Client::Tests
