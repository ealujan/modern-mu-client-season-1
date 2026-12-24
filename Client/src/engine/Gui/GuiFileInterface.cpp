#include "Gui/GuiFileInterface.h"

#include "Gui/SkinFiles.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Gui
{
GuiFileInterface::GuiFileInterface(const ISkinFiles& skins) : m_skins(skins) {}

void GuiFileInterface::SetDocumentFolder(std::string folder)
{
    m_documentFolder = std::move(folder);
}

std::string GuiFileInterface::Resolved(const std::string& path) const
{
    return path.find('/') == std::string::npos ? m_documentFolder + path : path;
}

Rml::FileHandle GuiFileInterface::Open(const Rml::String& asked)
{
    const std::string path = Resolved(asked);
    Remember(path);
    std::optional<std::string> bytes = m_skins.Read(path);
    if (!bytes.has_value())
    {
        return 0;
    }
    const Rml::FileHandle handle = m_next++;
    m_open.emplace(handle, OpenFile{.bytes = std::move(*bytes)});
    return handle;
}

void GuiFileInterface::Close(Rml::FileHandle file)
{
    m_open.erase(file);
}

std::size_t GuiFileInterface::Read(void* buffer, std::size_t size, Rml::FileHandle file)
{
    OpenFile* open = Find(file);
    if (open == nullptr)
    {
        return 0;
    }
    const std::size_t count = std::min(size, open->bytes.size() - open->position);
    std::memcpy(buffer, open->bytes.data() + open->position, count);
    open->position += count;
    return count;
}

bool GuiFileInterface::Seek(Rml::FileHandle file, long offset, int origin)
{
    OpenFile* open = Find(file);
    if (open == nullptr)
    {
        return false;
    }
    long base = 0;
    if (origin == SEEK_CUR)
    {
        base = static_cast<long>(open->position);
    }
    else if (origin == SEEK_END)
    {
        base = static_cast<long>(open->bytes.size());
    }
    const long position = base + offset;
    if (position < 0 || static_cast<std::size_t>(position) > open->bytes.size())
    {
        return false;
    }
    open->position = static_cast<std::size_t>(position);
    return true;
}

std::size_t GuiFileInterface::Tell(Rml::FileHandle file)
{
    const OpenFile* open = Find(file);
    return open == nullptr ? 0 : open->position;
}

std::size_t GuiFileInterface::Length(Rml::FileHandle file)
{
    const OpenFile* open = Find(file);
    return open == nullptr ? 0 : open->bytes.size();
}

bool GuiFileInterface::LoadFile(const Rml::String& asked, Rml::String& data)
{
    const std::string path = Resolved(asked);
    Remember(path);
    std::optional<std::string> bytes = m_skins.Read(path);
    if (!bytes.has_value())
    {
        return false;
    }
    data = std::move(*bytes);
    return true;
}

void GuiFileInterface::KeepOpened()
{
    m_opened.emplace();
}

std::vector<std::string> GuiFileInterface::TakeOpened()
{
    std::vector<std::string> opened = std::move(m_opened).value_or(std::vector<std::string>{});
    m_opened.reset();
    return opened;
}

void GuiFileInterface::Remember(const std::string& path)
{
    if (m_opened.has_value() && std::ranges::find(*m_opened, path) == m_opened->end())
    {
        m_opened->push_back(path);
    }
}

GuiFileInterface::OpenFile* GuiFileInterface::Find(Rml::FileHandle file)
{
    const auto found = m_open.find(file);
    return found == m_open.end() ? nullptr : &found->second;
}
} // namespace Client::Gui
