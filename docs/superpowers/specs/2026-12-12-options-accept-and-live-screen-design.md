# The options panel applies on Aceptar, and the screen changes without a restart

Date: 2026-12-12. Builds on the options panel of the interface plan
([design](2026-12-12-interface-data-and-skins-design.md) §7, PRs #75 to #89) and is step 6 of the resolution plan
("live change in Options", agreed 2026-12-10). Pictures of the look: project files `modernizacion/opciones/aceptar/`
(`0-como-funciona.png`, script `maqueta_aceptar.py`).

## Why

Emanuel, 2026-12-12 18:09Z: "¿no sería mejor setear la configuración y confirmarla con un botón de aceptar? Aparte, ¿es
necesario reiniciar? ¿No se podría hacer que se apliquen en el momento?". On the card "¿Cómo querés que el panel de
opciones aplique los cambios?" he chose **"Solo al tocar Aceptar"** (the other options were "al momento, con Aceptar y
Cancelar" and "al momento, sin botones, como MuMain").

Today the panel applies most rows the moment they change and saves when it closes; the resolution, the display mode
and the interface size wait for the next start ("Se aplica al reiniciar el juego.").

## What changes for the player

1. **Nothing applies until Aceptar.** Moving a slider, picking a value or ticking a box only changes what the panel
   shows. The volume is not heard and the glow is not seen until Aceptar.
2. **Aceptar** applies every row that changed, at once, saves the client's rows to the config file the game started
   with (one write), then closes the panel. The options the server keeps (auto attack, the notice sound, the help bar)
   change in the game and reach the server as today (`C1 F3 30` when leaving from the Esc menu). With nothing changed
   it just closes.
3. **Cancelar, Esc and the X** close the panel and drop every change. Esc with a list open still closes the list first.
4. **No restart for the screen.** Resolution, display mode and interface size apply on Aceptar while the game runs, in
   the login, the selection and the game. The restart line stays only for what still cannot change live (the sounds or
   the music turned on when the game started with them off).
5. **"¿Mantener esta resolución?"** When Aceptar changed the resolution or the display mode, a small window in the
   panel's art asks it, with "Vuelve a <before> en N s." counting down from 15 and two buttons, Mantener and Volver.
   Mantener (or Enter) keeps the new screen and saves it. Volver, Esc, or the 15 s running out go back to the screen
   before, and the config keeps the old resolution and mode. The panel's other accepted rows stay applied and saved
   either way. The interface size never asks: the panel stays on screen at every size.

## How (decided here)

- **The engine already follows a size change.** A running client whose window was resized from 1920 x 1080 to
  1600 x 900 under Xvfb drew the same picture as one started at 1600 x 900 (`IRenderBackend::Resize`,
  `SceneText::FollowScreenLayout`, `GameClient::FollowTheWindowSize`, the panel rebuilt on its tab). What is missing:
  - `Platform::Sdl::Window` changes size and display mode while it runs, with the same rules as at start (windowed:
    the size; borderless: the desktop's mode; fullscreen: the display's closest mode) and reports the size it got.
    app/ plans the new screen with `PlanTheWindow`'s rules (valid sizes, the 1920 x 1080 cap) and keeps the window it
    can always go back to.
  - The interface size changes `Render::InterfaceScalePercent` while the game runs. Every cache keyed by the screen
    size (the scene's fonts, the GUI host's density and documents, mu-text's sized letters) follows the pair
    (screen size, interface percent) instead.
- **The panel keeps a pending copy.** `OptionsPanel` holds the view it shows and the values it started with; `set`
  changes only the view; new actions `accept()` and `cancel()` replace `close()`. Accept compares the two and applies
  each changed row through `OptionsTarget`, which gains `SetScreen(resolution, displayMode)` and
  `SetInterfaceSize(percent)`. The model's contract (contracts.md) changes accordingly.
- **The countdown is the game's clock**, stepped at the panel's step point; tests drive it with a fake clock. It lives
  in the game (a `KeepScreen` model with `keepSecondsLeft`, `keepBefore`, actions `keep()` and `revert()`), the skin
  draws it (`season1/mantener.rml`, or a part of `opciones.rml`).
- **MuMain** (behavior only, no license): it applies resolution, window mode and UI scale live, with no Apply button and
  no revert timer. We keep its live change and add Aceptar and the revert, as Emanuel chose.

## Non-goals

- No preview while choosing (he chose "Solo al tocar Aceptar").
- No player skin choice, no new rows.
- Lifting the 1920 x 1080 cap stays step 7 of the resolution plan.

## Left to the builder

The window's exact SDL calls (look them up in Context7), where the countdown window sits (centered on the Hud canvas
is the mockup), and how a failed window change is reported (log + stay on the old screen, the keep window not shown).
