#pragma once

#include "Render/GuiDrawList.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
// Which skin documents the GUI host drew in the scenes' frames. While one is alive, each document the scenes' skins
// read gets a last element, a mark of one pixel whose colour says which document it is: a document drew in a frame when
// its mark is in a GUI list with something else drawn since the mark before it, so a document that is hidden, or open
// and empty, does not count. One at a time.
class DocumentLedger
{
public:
    DocumentLedger();
    ~DocumentLedger();
    DocumentLedger(const DocumentLedger&) = delete;
    DocumentLedger& operator=(const DocumentLedger&) = delete;
    DocumentLedger(DocumentLedger&&) = delete;
    DocumentLedger& operator=(DocumentLedger&&) = delete;

    // The file's text, with its mark when a ledger is alive and it is a document (not a template or a style sheet).
    [[nodiscard]] static std::string Marked(std::string_view path, std::string text);
    // A GUI list as the host flushed it.
    static void Note(const Render::GuiDrawList& list);

    // The names ("barra" for barra.rml) of the documents drawn since the ledger was made.
    [[nodiscard]] const std::set<std::string, std::less<>>& Drawn() const
    {
        return m_drawn;
    }

private:
    [[nodiscard]] std::size_t NumberOf(const std::string& name);
    void Read(const Render::GuiDrawList& list);

    std::vector<std::string> m_names;
    std::set<std::string, std::less<>> m_drawn;
};

// The names of the skin folder's documents, without its templates.
[[nodiscard]] std::set<std::string, std::less<>> DocumentsOf(const std::filesystem::path& skin);
} // namespace Client::Tests
