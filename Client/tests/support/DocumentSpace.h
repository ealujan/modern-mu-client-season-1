#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"

// The canvas of a document of support/NpcWindowDocuments.h or support/ChaosFamilyDocuments.h on a screen.
namespace Client::Tests
{
template <typename Document> [[nodiscard]] Render::CanvasTransform SpaceOf(Core::PixelSize screen)
{
    // On the Right canvas unless the document names another.
    Render::Canvas space = Render::Canvas::Right;
    if constexpr (requires { Document::Space; })
        space = Document::Space;
    return Render::ScreenLayout::For(screen).Transform(space);
}
} // namespace Client::Tests
