#include "editor/support/WrittenFiles.h"

#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/LoadDocument.h"

#include <gtest/gtest.h>

#include <utility>

namespace Client::Tests
{
WrittenFileMap WrittenFiles(const Document::DocumentState& state)
{
    WrittenFileMap files;
    for (const Document::DocumentFile file : Document::PresentFiles(state))
    {
        auto written = Document::WriteDocumentFile(state, file);
        if (!written.HasValue())
        {
            ADD_FAILURE() << Document::OriginalName(file) << " does not write";
            continue;
        }
        files.emplace(file, std::move(written).Value());
    }
    return files;
}
} // namespace Client::Tests
