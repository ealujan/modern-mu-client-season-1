#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/GuiHost.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"

#include <memory>
#include <string>
#include <string_view>

// season1's documents for the old windows (interface step 6, family 4c): one document per kind (marco.rml for a bare
// frame, caja.rml for the message boxes, agregar-amigo.rml, and the others as they land), bound to one model
// "oldWindows" that holds the frame's fields and the fields of the kind shown. The game places the windows, so the
// documents have no zones and take no input: they draw where the views say.
namespace Client::GameGui
{
inline constexpr std::string_view OldWindowsModelName = "oldWindows";

class GAME_API OldWindowDocuments
{
public:
    // The kinds' documents on `host`, which outlives them (the skin's, or season1's where it lacks one).
    [[nodiscard]] static Core::Expected<std::unique_ptr<OldWindowDocuments>, std::string> Open(Gui::GuiHost& host);
    ~OldWindowDocuments();
    OldWindowDocuments(const OldWindowDocuments&) = delete;
    OldWindowDocuments& operator=(const OldWindowDocuments&) = delete;
    OldWindowDocuments(OldWindowDocuments&&) = delete;
    OldWindowDocuments& operator=(OldWindowDocuments&&) = delete;

    // Whether a document draws this kind (the others are drawn by Ui::DrawTheOldWindowView until their documents land).
    [[nodiscard]] static bool Draws(Ui::OldWindowKind kind);
    // The kind's document shows `view` (Changed for what differs from what it last showed), laid out on `canvas`.
    void Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas);
    // The kind's document, as last shown, into `list`.
    void Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    class Impl;
    explicit OldWindowDocuments(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};
} // namespace Client::GameGui
