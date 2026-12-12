#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The GUI host as Main makes it, over the repository's skins and Data, for the scenes that open the options panel.
namespace Client::Tests
{
// The repository's skins, with season1's options document's Cerrar sending accept() in place of cancel(): the tests
// accept the panel there until the document draws its own Aceptar.
class AcceptingSkinFiles final : public Gui::ISkinFiles
{
public:
    explicit AcceptingSkinFiles(std::filesystem::path root) : m_files(std::move(root)) {}

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        if (path == missing)
            return std::nullopt;
        std::optional<std::string> text = m_files.Read(path);
        if (!text.has_value() || path != OptionsDocument)
            return text;
        const std::size_t cerrar = text->find(CerrarCancels);
        EXPECT_NE(cerrar, std::string::npos) << path << ": Cerrar no longer calls cancel()";
        if (cerrar != std::string::npos)
            text->replace(cerrar, CerrarCancels.size(), CerrarAccepts);
        return text;
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

    // A file it does not have, for a document that cannot open.
    std::string missing;

private:
    static constexpr std::string_view OptionsDocument = "skins/season1/opciones.rml";
    static constexpr std::string_view CerrarCancels = R"rml(id="cerrar" class="button" data-event-click="cancel()")rml";
    static constexpr std::string_view CerrarAccepts = R"rml(id="cerrar" class="button" data-event-click="accept()")rml";

    Gui::FolderSkinFiles m_files;
};

struct OptionsPanelHost
{
    explicit OptionsPanelHost(Core::PixelSize screen)
    {
        auto created = Gui::GuiHost::Create(
            Gui::GuiServices{.textures = store, .clock = clock, .log = log, .dataRoot = RepoDataDir(), .skins = skins},
            screen);
        EXPECT_TRUE(created.HasValue()) << created.Error();
        if (created.HasValue())
            host = std::move(created).Value();
    }

    // Whether the options panel's document is open.
    [[nodiscard]] bool PanelOpen() const
    {
        return DocumentOpen("opciones.rml");
    }

    // Whether the question after a new screen ("Mantener esta resolucion") is open.
    [[nodiscard]] bool KeepScreenOpen() const
    {
        return DocumentOpen("mantener.rml");
    }

    [[nodiscard]] bool DocumentOpen(std::string_view document) const
    {
        return std::ranges::any_of(host->OpenFiles(),
                                   [document](const Gui::GuiWindowFiles& window)
                                   {
                                       return std::ranges::any_of(window.skinFiles, [document](const std::string& file)
                                                                  { return file.ends_with(document); });
                                   });
    }

    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    FakeClock clock;
    FakeTextureStore store;
    AcceptingSkinFiles skins{RepoDataDir().parent_path() / "Interface"};
    std::unique_ptr<Gui::GuiHost> host;
};
} // namespace Client::Tests
