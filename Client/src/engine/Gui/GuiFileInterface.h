#pragma once

#include "Gui/SkinFiles.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Types.h>

#include <cstddef>
#include <map>
#include <string>

// RmlUi reads documents, style sheets and fonts through the skin files: a folder or the executable's own data.
namespace Client::Gui
{
class GuiFileInterface final : public Rml::FileInterface
{
public:
    explicit GuiFileInterface(const ISkinFiles& skins);

    Rml::FileHandle Open(const Rml::String& path) override;
    void Close(Rml::FileHandle file) override;
    std::size_t Read(void* buffer, std::size_t size, Rml::FileHandle file) override;
    bool Seek(Rml::FileHandle file, long offset, int origin) override;
    std::size_t Tell(Rml::FileHandle file) override;
    std::size_t Length(Rml::FileHandle file) override;
    bool LoadFile(const Rml::String& path, Rml::String& data) override;

private:
    struct OpenFile
    {
        std::string bytes;
        std::size_t position = 0;
    };

    [[nodiscard]] OpenFile* Find(Rml::FileHandle file);

    const ISkinFiles& m_skins;
    // Handles count up from 1 (0 is RmlUi's failure) and are never reused.
    std::map<Rml::FileHandle, OpenFile> m_open;
    Rml::FileHandle m_next = 1;
};
} // namespace Client::Gui
