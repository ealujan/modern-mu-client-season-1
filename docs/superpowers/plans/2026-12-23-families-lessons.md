# Step 6: lessons and rulings the family plans name

The family plans of `docs/superpowers/plans/` name these two lists as `/tmp/plan-reports/lessons.md` and
`/tmp/plan-reports/rulings-wave*.md`. They are the working notes of the families already moved (inventory, front end,
social, and the first tasks of the character, the chat and the dialogs), kept here as they were written.

## Lessons from executing families 1 (inventory), 9 (front end) and 4 (social) — every new family plan must carry them

1. Record first, with the source as it is before the split (MU_RECORD_GUI_DATA=1): ported quads per layer and state at
   1024x768 and 1920x1080, the batch's hand-off after each layer, rand()/DC counters, 3D items' boxes, and the behaviour
   script (presses.txt). That commit touches only tests. Any later re-recording runs on a SCRATCH worktree whose
   Client/src is the pre-split source (never with the new code), and the PR says so.
2. The behaviour script must cover the family's whole behaviour list: every button, list, field and box, including the
   packet sent one step AFTER the last press (add a trailing idle step), boxes answered with each button (not closed with
   Escape), boxes opened from state, held arrows (Gesture::Held, N frames), and packets to other connections (the chat
   server's room sockets: GuiScene::EnableTheChatRooms / TakeTheChatRoomBytes). A probe that records only GameServer
   packets hid gaps twice (social T5, T7).
3. Recorded states must start from what a real frame hands over. The front end's balloons were recorded after an
   additive blend the harness left; a real frame reaches them with Alpha. Probe the hand-off from real scene frames and
   pin it with a scene-level test.
4. Typed text in test states is UTF-8 (fields take UTF-8; Windows-1252 bytes are dropped silently: the guild's typed
   name states drew an empty field and hid a wrong colour).
5. Pixel claim = the art pixel for pixel offscreen, 0 px on OpenGL and SDL GPU (lavapipe), 1024x768 and 1920x1080, for
   EVERY recorded state (not a sample); the texts vertex by vertex (GuiParity's ExpectTheSameVertices; FrontEndScenes.h's ExpectTheSameVerticesAsTheRecordedTexts when a document may draw a recorded text's start, to move to GuiParity by the character plan's Task 1). Say exactly
   that in ADR 0036 and the PR. Show each pixel test RED once (break a document on purpose).
6. `straight:` art samples as the game's texture sets do (Assets/TextureSets.h, GuiServices::artSampling /
   ArtSamplingSets); a new art set must be in that list or it draws blocky (the login credits did).
7. Windows that open and close many times use Ui::OpenWindowZones (Opened() in Open, Drawn() in View: the original's box
   until the first draw after each opening). A document is Shown before any 3D placed from its boxes and Drawn after.
8. Deleting the ported drawing: every behaviour check the deleted quad tests held (counts, caps, rand() counts, packets,
   states) comes back as a view or scene assertion; the plan lists them per test file (social T6 failed review here).
9. Size tasks so one implementer finishes one: social T5 ran out of context, social T8 needed three parts (≈5600 lines of
   ported-quad tests to move onto data). Split documents by window group, and make "move the tests onto data + delete
   the ported drawing" its own task when the family's tests are large.
10. Gates: ctest has no gui/ui/scenes labels (run per directory: gui, ui, scenes, render_parity, protocol,
    characterization, app); CI Debug is -Werror (werror-full on .cpp, include-cleaner on .cpp AND .h); functions <= 60
    lines (checks.sh); check_layers.py; goldens' draw column changes only with a proof (/tmp/prove-golden.py).
11. Real-client captures (Antes / Después / control, OpenGL and SDL GPU, both sizes) after the documents task; one capture
    at a time on the machine; copy the binaries (main + its .so) to a scratch dir first.
12. Kinds are Spanish words in documents and bound as kinds (not palette indexes); new kinds go in contracts.md.
13. A state named hovered, pressed, caret-on, scrolled or "with X" must differ from its plain twin; the test asserts it
    (no two states byte-identical unless the names say they are the same). Wave 24 found many silent twins.
14. Mouse points come from the code's own edges at each size (computed, never guessed), and each stretch asserts the
    change it is named for (the hover drawn, the packet sent, the scroll moved), not only that it ran.
15. States are made through the game's openers and packets (the code a server packet or a command runs), then only
    the inputs are set; a hand-written field only where no opener exists, named in the report.
16. after.txt holds every drawn text's bytes (hex), in draw order: the fake letters record only lengths (ruling R5).
17. Hand-offs come from real frames: "in" = the batch when the piece starts drawing, "out" = the batch when the next
    ported piece starts; the real-frame test compares them with handoff.txt.
18. **Windows Debug** runs about 20 times slower than a local optimised build and stops a test case at 600 s: a replay
    over 15 s here is made faster or split. Its library also aborts when a test reads an empty `std::optional`; build the
    changed tests with `-D_GLIBCXX_ASSERTIONS` to see it here.
19. **Per-frame cost**: asking for a window's place fills only its corner, never an almost empty view (RmlUi would
    destroy and write every row in each frame), and a show lays out only its own document. A family whose documents ask
    each other's zones places them all itself, as the bar does.

## Rulings for the next three families (controller, 2026-12-15 ~16:55Z)

R1. One branch where the lanes meet: claude/lanes-meet = claude/fe-t8-loading-documents (lane B's last, 12c760b4 + later
    polish merged up) + claude/social-t8-old-documents (lane C's last, 2b82d899 + later fixes merged up) +
    claude/inv-t5-potions (lane A's last, bc34dbc1). Built once by one agent in /tmp/wt-union. Families 2, 5 and 7 all
    stack on it. It replaces the dialogs plan's Task 1 and the merge half of the chat plan's Task 1; the character plan
    stacks on it instead of claude/inv-t5-potions (so Gesture::Held, OpenWindowZones, ArtSamplingSets,
    ExpectTheSameVerticesAsTheRecordedTexts are there; nothing is copied between lanes).
R2. The new mu-text modes both plans add (align="end" = 0x554180 mode 4 / EndingAt, left-box = mode 1, clip-left = mode 6,
    boxed) are built ONCE in a shared task on top of claude/lanes-meet: branch claude/shared-t1-text-modes. The
    character plan's Task 2 keeps only its layouts, HelpView and its RCSS properties; the chat plan's Task 1 keeps
    nothing else.
R3. Emanuel's card (2026-12-15 16:52Z): "Sí, el clic sigue al botón" — a skin can move the game dialogs' buttons and the
    click follows. The dialogs plan's call 4 is reversed: every dialog button's click comes from its document's zone
    (InZone / OpenWindowZones, the original's box until the first draw after each opening), with two zones per button
    where the original's draw and step use different edges (Q-C951 jewels, the generic OK's hover box, the Esc menu's
    edges) so the default skin keeps today's behaviour exactly; a skin that moves a button moves both. The steps in
    Hud/Dialogs, ChaosMix/JewelMix, PersonalShop and Guild read zones. Same for /move's rows.
R4. Chat open points, decided as the original: the scroll keeps one step per message; lines after the first stay 180
    wide.

## Rulings after the wave-24 reviews (controller, 2026-12-15 ~20:40Z)

R5. Every recording's after.txt (character, chat, dialogs, and every later family) also holds each drawn text's bytes
    (hex) in draw order, because the fake letters record lengths only (character review I4, plan-mandated; dialogs and
    chat reviews say the same). Cost if wrong: bigger data files.
R6. Character T1: `boxed` converts reference units like every other mode (ScaleX/ScaleY as DrawLabelled), tests assert
    the converted call. `clip-left` reads the element's left like every other mode (the original's x is the element's
    left), tested with left != 0 in both unit kinds; with a value >= 0 it draws exactly as the same element without
    clip-left (tested). FrontEndScenes.h's ExpectTheSameVerticesAsTheRecordedTexts moves to GuiParity as the brief's
    file list says (both helpers exist; my earlier "does not exist" note was wrong). Cost: small.
R7. Character T2 I3: record what the code does. If the C key's first opening never keeps the stale corner (the panels'
    step runs before the keys), look for a path that does (the bar button, another key order, the first frame after
    entering the game); record it if one exists; otherwise rename the test and comments to what they show and say in
    the report that plan call 3 / Review Focus 1 does not hold for C. Cost if wrong: a later task keeps an unreachable
    behaviour.
R8. Chat T1: GAME_API on Chat::DrawTheMessages is accepted (no behaviour change; needed to draw from tests).
    Tests::ChatProbe and ChatScript move to tests/support as the brief names them. system-2 becomes a one-line text so
    Task 12 changes only mensaje-largo; mensaje-largo gets a scrolled-log case (R4). The filter stretch uses the real
    filter command. Hand-offs per lesson 17, with "in" lines.
R9. Dialogs T1: states through the openers (lesson 15); hand-written ones named in the report.
R10. Social final fix wave: residual I2 (README lacks the colours-as-data ruling; ADR/contract notes overclaim what
    mu-tint does for text kinds) and I4 (timing CPU-only, includes the harness; the plan's real-client --stats
    measurement, Task 8 Step 6, not made) are parked: real, nothing downstream builds on them. They go in the Task 8
    PR's Deferred items; the --stats measurement goes to the next real-client capture pass. No second fix wave.

## After the round-1 re-reviews (controller, 2026-12-15 ~23:20Z)

R11. Lesson 17 binds every recording, character Task 2 and dialogs Task 1 included: load-bearing, because the
    documents tasks' TheNextPortedPieceGetsTheSameState checks against handoff.txt. Where no seam lets a real frame
    show the "in", it may be derived from the stage before (e.g. stage 21's SetBlend(Alpha)), said in the file's header
    and in a test that runs that stage. Cost if wrong: a later document starts from a wrong blend.
R12. Chat Task 1's N1 (log-edges leaves the log out of its window, so 30-row in-window button edges are missing) and
    N3 (the same-frame click check is vacuous) are load-bearing for the zones tasks: fixed in round 2.
R13. Dialogs Task 1 round 2: the event boxes 0x8b/0x97/0x9b open through Events::ApplyEventPacket(EventResult); 0xa9
    and 0xaa through OpenTextDialog over a made TextTable with records 1865 and 2020 filled; the warnings' hovered
    states put the mouse inside the button by the step's edges (Minor 5); TheConfirmBox checks the opener's bool
    (Minor 8); the panels' dialog's next piece is the next HUD piece after step 18 that draws (Minor 1); byte-identical
    states whose names don't say so get sameAs or a rename (lesson 13). Cost: one more re-record.
R14. Chat Task 4's pictures add a natural sentence that today's WrapByWidth cuts mid-word, so the sheet shows the cut
    the fix removes (the repeated "palabra..." text happens to cut at spaces).
R15. Dialogs Task 1 round 3: each piece's "in" from a real frame at its entry where a seam exists, else derived from the stage
    right before with the true reason in the header and a test that runs that stage; each "out" is the whole BatchHandOff at a
    real seam after the piece (PanelDialogSeam after m_inner->DrawTheDialog for the panels), compared as a whole with
    handoff.txt; the identity key includes items.txt; the item states start from white/Alpha/alpha test on. Cost if wrong:
    one more re-record.
R16. Chat Task 1 round 2: the input's "in" at a real seam after stage 21 or derived from stage 21 with a test that runs it;
    the log's out/after from what the log itself leaves; N1 and N3 fixed (R12); the log's "in" with a banner showing named
    or recorded. Cost if wrong: Task 5's input document starts in Opaque where the game is in Alpha.
R17. Chat Task 3 review: I1 — the EDITs take the document's boxes from the step after the input's FIRST draw (Review Focus
    1, plan call 6, lesson 7; lane B's OpenWindowZones convention): write the bases from `place` at every draw where the box
    shows; the opening step keeps the original's boxes (PutTheChatFieldsInTheirBoxes). The brief's parenthesis is read as
    "before the first draw", not "one frame after it". Test: MovedMessage after EnterDown's frame, plus a same-step click at
    the original's box in Enter's own frame (as the recording's N3 stretch). I2 — SetColor(White) back in the fill before
    the input's fill, every frame, as the brief orders. I3 (plan-mandated name) — rename `scrolls` to what it means
    (verify with a test which way it reads; `allFit` if true when every row fits), in the view, the test and the comments,
    before Task 5 binds it. Also run app, protocol, characterization and render_parity (goldens unchanged). Cost if wrong:
    one frame of difference in a moved skin's click.
R18. Dialogs Task 2 round 1 (the presses): (I1) no hash of the ported drawing in any compared line: the documents tasks
    replay these files on RmlUi; the lit check uses what both drawings produce (the probe's button states where they
    exist, else the ported quads plus the GUI draw list's vertices and colours), computed outside the compared line.
    (I2) cases with a waiting dialog: one opened while another is open, answered through its replacement; the same
    through the jewel mix's OpenAfter/CloseTheDialog; 0x78 forced over an open dialog. (I3) the options panel closed the
    game's way after row 3, plus the menu's Enter. (I4) exact field checks for "stays" (e.g. panel=0x3e8/), `nothing`
    = state unchanged incl. the probe; timer cases named by what they record (4999 ms runs out one step later: name
    and assert it). (I5) no write to the repository's Macro.txt: a temporary path or the scene's macros kept through
    ResetTheWorld so the bytes are the same. Then re-record all five press files after T1 rounds 2-3 (merged as
    fbd117dc): event boxes through 0x93, 0xa9/0xaa through OpenTextDialog; drop OpenTheEventBox's hand-set buttons[0].
    Cost if wrong: one more re-record before Task 4.

## Rulings of 2026-12-23 (controller)

R19. Character plan call 3 and Review Focus 1 (raised by R7): no path opens the character window before StepThePanels, and
    its first step comes after its first draw wrote (450, 0). So the first opening never keeps a stale corner. Keep the
    corner in HudState, written at the draw from `characterLayout.window`, and the step reading it, as the plan says; do
    not build or test a stale frame. Task 4's and Task 7's `TheFirstOpeningKeepsTheStaleCorner` becomes
    `TheFirstStepReadsTheCornerTheDrawWrote`: after the C key's (and the bar button's) first opening, the press on the
    stat's button at (450 + 125, 115) spends the point (packet as recorded) and the press in the top left corner walks,
    exactly the recorded stretches `first-c-opening-press-on-a-stat` and `first-c-opening-press-in-the-corner`.
    Cost if wrong: one test renamed.
R20. CI repairs (Includes, MSVC, asserts) go on the lowest branch whose diff brings the finding in, and are merged up
    (never rebased), so every PR of the stack turns green by itself. Dead constants are deleted, not silenced.
    Cost if wrong: extra merge commits.
R21. Emanuel, 2026-12-23 00:27Z: several subagents in parallel again; one implementer per worktree, disjoint branches.

