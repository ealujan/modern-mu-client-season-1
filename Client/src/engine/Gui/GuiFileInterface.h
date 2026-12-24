#pragma once

#include "Gui/SkinFiles.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Types.h>

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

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

    // A path without a '/' ("letra.ttf", an @font-face's `src` as the skin's author wrote it, which RmlUi passes on as
    // written) is read from `folder` ("skins/propia/"), the folder of the document being loaded or restyled; empty for
    // none, and then the path is read as it is. The host sets it around each load and style reload.
    void SetDocumentFolder(std::string folder);

    // From here on the paths RmlUi asks for, read or not, are kept: the host calls it before a window loads, and they
    // are the files that window reads.
    void KeepOpened();
    // The ones kept since KeepOpened, each once and in order, which stops keeping them.
    [[nodiscard]] std::vector<std::string> TakeOpened();

private:
    struct OpenFile
    {
        std::string bytes;
        std::size_t position = 0;
    };

    [[nodiscard]] OpenFile* Find(Rml::FileHandle file);
    void Remember(const std::string& path);
    // `path` with the document's folder before it, if it has none of its own.
    [[nodiscard]] std::string Resolved(const std::string& path) const;

    const ISkinFiles& m_skins;
    std::string m_documentFolder;
    // Handles count up from 1 (0 is RmlUi's failure) and are never reused.
    std::map<Rml::FileHandle, OpenFile> m_open;
    Rml::FileHandle m_next = 1;
    // The paths asked for since KeepOpened; none while they are not kept.
    std::optional<std::vector<std::string>> m_opened;
};
} // namespace Client::Gui
