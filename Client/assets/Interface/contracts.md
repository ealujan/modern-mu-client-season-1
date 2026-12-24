# Skin contracts

What each window's model gives a skin's documents: a document binds the model by its name (`data-model`), shows
its fields and calls its actions. Generated from the models by `GameGui::ContractsText`; `test_options_panel`
fails when this file differs from what it generates.

## options

| Field | Kind |
| --- | --- |
| `tab` | int |
| `dropdown` | string |
| `resolution` | int |
| `resolutions` | list of strings |
| `resolutionsFirst` | int |
| `resolutionsShown` | int |
| `displayMode` | int |
| `interfaceSize` | int |
| `screen` | string |
| `interfaceSizeTop` | int |
| `vsync` | bool |
| `fpsLimit` | int |
| `renderScale` | int |
| `sharpness` | int |
| `itemGlow` | int |
| `volume` | int |
| `sounds` | bool |
| `music` | bool |
| `noticeSound` | bool |
| `autoAttack` | bool |
| `helpBar` | bool |
| `barDragons` | int |
| `restartNeeded` | bool |

Actions:

- `tab(n)`
- `dropdown(field[, rows])`
- `scroll(rows)`
- `set(field, value)`
- `accept()`
- `cancel()`

## keepScreen

| Field | Kind |
| --- | --- |
| `keepBefore` | string |
| `keepSecondsLeft` | int |

Actions:

- `keep()`
- `revert()`

## bar

| Field | Kind |
| --- | --- |
| `dragons` | bool |
| `experienceShown` | bool |
| `experienceFraction` | exact float |
| `experiencePhase` | int |
| `experienceHelpShown` | bool |
| `experienceHelpText` | string |
| `agHeight` | int |
| `ag` | int |
| `agMaximum` | int |
| `agHelpShown` | bool |
| `agHelpText` | string |
| `lifeValue` | int |
| `lifeMaximum` | int |
| `lifeMissing` | exact float |
| `lifeHelpShown` | bool |
| `lifeHelpText` | string |
| `manaValue` | int |
| `manaMaximum` | int |
| `manaMissing` | exact float |
| `manaHelpShown` | bool |
| `manaHelpText` | string |
| `poisoned` | bool |
| `partyOpen` | bool |
| `characterOpen` | bool |
| `inventoryOpen` | bool |
| `partyHelpShown` | bool |
| `partyHelpText` | string |
| `characterHelpShown` | bool |
| `characterHelpText` | string |
| `inventoryHelpShown` | bool |
| `inventoryHelpText` | string |
| `commandsOpen` | bool |
| `guildOpen` | bool |
| `commandsHelpShown` | bool |
| `commandsHelpText` | string |
| `guildHelpShown` | bool |
| `guildHelpText` | string |
| `skillShown` | bool |
| `skillArt` | string |
| `skillCell` | int |
| `skillChosen` | bool |
| `skillUnusable` | bool |
| `skillNumber` | int |
| `skillNumbered` | bool |
| `skillDelay` | exact float |
| `skillSlot` | int |
| `skillColumn` | int |
| `skillRow` | int |
| `skillListOpen` | bool |
| `skillListWidth` | int |
| `skillList` | list of records (art, cell, chosen, unusable, number, numbered, delay, slot, column, row) |
| `ravenOrders` | list of records (art, cell, chosen, unusable, number, numbered, delay, slot, column, row) |
| `cellX` | int |
| `cellY` | int |
| `lifeNumber` | int |
| `manaNumber` | int |
| `quickSlotCount0` | int |
| `quickSlotCount1` | int |
| `quickSlotCount2` | int |

Zones:

- `commands`
- `commandsHelp`
- `guild`
- `friends`
- `party`
- `character`
- `inventory`
- `life`
- `mana`
- `experience`
- `ag`
- `skill`
- `skillList`
- `ravenOrder`
- `quickSlot`

## inventory

| Field | Kind |
| --- | --- |
| `neighborOpen` | bool |
| `equipment0` | string |
| `equipment1` | string |
| `equipment2` | string |
| `equipment3` | string |
| `equipment4` | string |
| `equipment5` | string |
| `equipment6` | string |
| `equipment7` | string |
| `equipment8` | string |
| `equipment9` | string |
| `equipment10` | string |
| `equipment11` | string |
| `helmetShown` | bool |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `zenLabel` | string |
| `zenAmount` | string |
| `zenKind` | string |
| `closeShown` | bool |
| `repairShown` | bool |
| `repairOn` | bool |
| `shopShown` | bool |
| `shopOpen` | bool |
| `setLabel` | string |
| `setLit` | bool |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `repairHelpShown` | bool |
| `repairHelpText` | string |
| `shopHelpShown` | bool |
| `shopHelpText` | string |
| `gridLeft` | exact float |
| `gridTop` | exact float |
| `counts` | list of records (column, row, value, bundle) |

Zones:

- `inventory`
- `grid`
- `equipment`
- `close`
- `repair`
- `shop`
- `setLabel`

## character

| Field | Kind |
| --- | --- |
| `pkLevel` | string |
| `name` | string |
| `className` | string |
| `server` | string |
| `classAlpha` | exact float |
| `serverAlpha` | exact float |
| `darkLord` | bool |
| `level` | string |
| `experience` | string |
| `pointsLine` | string |
| `letters` | string |
| `stat0` | string |
| `stat1` | string |
| `stat2` | string |
| `stat3` | string |
| `stat4` | string |
| `stat0Kind` | string |
| `stat1Kind` | string |
| `stat2Kind` | string |
| `stat3Kind` | string |
| `stat4Kind` | string |
| `damage` | string |
| `damageKind` | string |
| `defense` | string |
| `speed` | string |
| `life` | string |
| `mana` | string |
| `magic` | string |
| `skillDamage` | string |
| `skillDamageLower` | bool |
| `pointsShown` | bool |
| `points` | string |
| `pressed0` | string |
| `pressed1` | string |
| `pressed2` | string |
| `pressed3` | string |
| `pressed4` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |

Zones:

- `personaje`
- `punto`
- `cerrar`

Notes:

- `pkLevel`, the colour of the name, the class and the server, is the hero's PK level: `nivel-0` to `nivel-5`,
  and `nivel-otro` for any other.
- `stat0Kind` to `stat4Kind` are `base`, or `sumado` when the items add to the stat.
- `damageKind` is `normal` or `resaltado`.
- `pressed0` to `pressed4`, the look of a stat's button, are `normal` or `apretado`.

## pet

| Field | Kind |
| --- | --- |
| `characterOpen` | bool |
| `windowOpen` | bool |
| `buttonHelpShown` | bool |
| `buttonHelpText` | string |
| `tab` | int |
| `title` | string |
| `horseName` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `content` | string |
| `name` | string |
| `missing` | string |
| `level` | string |
| `lines` | list of records (text, top, lacking) |
| `durabilityTop` | exact float |
| `durabilityWidth` | exact float |
| `commandsShown` | bool |
| `commandsTitle` | string |
| `commands` | list of records (text, top, lacking) |
| `commandHelp` | int |
| `commandHelpText` | string |
| `ravenShown` | bool |
| `ravenName` | string |
| `ravenNameEnd` | int |
| `ravenLeft` | exact float |
| `orderLeft` | exact float |
| `orderU` | exact float |
| `orderV` | exact float |
| `gaugeFill` | int |
| `orderHelpShown` | bool |
| `orderHelpText` | string |

Zones:

- `mascota`
- `boton`
- `pestana`
- `pestana-elegida`
- `cerrar`
- `orden`

Notes:

- The tabs' kinds, `elegida` and `otra`, are not words of their own: `tab` is the chosen tab's index (0 or 1),
  and the other one is `otra`.
- `content`, what the window's tab shows, is `nada` (the window is closed), `caballo`, `sin-caballo`, `cuervo`
  or `sin-cuervo` (the tab's pet, or its missing text).

## quest

| Field | Kind |
| --- | --- |
| `window` | int |
| `beside` | bool |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `title` | string |
| `questName` | string |
| `titleShown` | bool |
| `questNameShown` | bool |
| `lines` | list of records (text, top) |
| `linesBold` | bool |
| `answers` | list of records (text, top, kind) |
| `finishShown` | bool |
| `finish` | string |
| `finishLabel` | string |
| `askedItems` | list of records (text, kind) |
| `finishLabelKind` | string |
| `zenShown` | bool |
| `zenLabel` | string |
| `zenAmount` | string |
| `zenKind` | string |
| `zenFont` | string |
| `tab` | int |
| `tabName0` | string |
| `tabName1` | string |
| `tabName2` | string |
| `state` | string |
| `thirdTabLines` | list of records (text) |
| `thirdTabCount` | string |
| `buttonShown` | bool |
| `buttonOpen` | bool |
| `buttonHelpShown` | bool |
| `buttonHelpText` | string |

Zones:

- `ventana`
- `boton`
- `cerrar`
- `terminar`
- `pestana`
- `pestana-elegida`
- `objetos`

Notes:

- `window` is 0 with no window (only the button shows), 1 with an NPC's dialog and 2 with the list.
- `finish` is the finish button's look: `normal`, `faltan` (an item is missing) or `apretado`.
- `finishLabelKind` colours the button's label: `completa` with every item asked, `ultimo-tiene` with one missing
  and the last one there, `ultimo-falta` with the last one missing.
- An answer's `kind` is `encima` under the mouse and `normal` otherwise; an asked item's, `tiene` or `falta`.
- The tabs' kinds, `elegida` and `otra`, are not words of their own: `tab` is the chosen tab's index (0 to 2),
  and the others are `otra`.
- `zenKind` is the inventory's zen kind (`poco`, `cien-mil`, `millon` or `diez-millones`), and `zenFont` is the
  font the original's DC held, one of a `mu-text`'s.
- A row's `top` is the game's, in units from the screen's top, where its click is too.

## party

| Field | Kind |
| --- | --- |
| `lifeShown` | bool |
| `lifeFont` | string |
| `lifeTextColor` | string |
| `lifeTextBackground` | string |
| `bars` | list of records (left, top, hovered, tenths, text) |
| `title` | string |
| `emptyParty` | bool |
| `emptyLine0` | string |
| `emptyLine1` | string |
| `emptyLine2` | string |
| `emptyLine3` | string |
| `emptyLine4` | string |
| `emptyLine5` | string |
| `emptyLine6` | string |
| `members` | list of records (slot, kind, name, map, cell, numbers, life, kickShown, kickPressed, kickHelpShown, kickHelpText) |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `listShown` | bool |
| `listLeft` | exact float |
| `listEnd` | exact float |
| `listSides` | exact float |
| `list` | list of records (left, top, backShown, hovered, tenths, mark, name) |

Zones:

- `party`
- `close`
- `kick`

## commands

| Field | Kind |
| --- | --- |
| `title` | string |
| `commands` | list of records (command, text, kind, chosen, checked) |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `chosenName` | string |
| `cardShown` | bool |
| `cardLeft` | exact float |
| `cardTop` | exact float |
| `cardName` | string |
| `cardKind` | string |
| `noticeShown` | bool |
| `notice` | string |

Zones:

- `commands`
- `close`
- `command`

## duel

| Field | Kind |
| --- | --- |
| `scoreShown` | bool |
| `scoreCenter` | exact float |
| `heroName` | string |
| `rivalName` | string |
| `heroPoints` | string |
| `rivalPoints` | string |
| `requestShown` | bool |
| `requestName` | string |
| `requestLine0` | string |
| `requestLine1` | string |
| `yesHovered` | bool |
| `noHovered` | bool |

Zones:

- `duelo`
- `si`
- `no`

## guild

| Field | Kind |
| --- | --- |
| `warShown` | bool |
| `warLeft` | exact float |
| `warTextLeft` | int |
| `war` | list of records (slot, mark, score, name, kind) |
| `soccerShown` | bool |
| `soccerLeft` | exact float |
| `soccerTextLeft` | int |
| `soccer` | list of records (slot, mark, score, name, kind) |
| `windowX` | int |
| `windowY` | int |
| `modeNoTest` | string |
| `windowTitle` | string |
| `inGuild` | bool |
| `guildLine` | string |
| `noGuildLine0` | string |
| `noGuildLine1` | string |
| `noGuildLine2` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `tab` | int |
| `tabLabel0` | string |
| `tabLabel0Columns` | string |
| `tabLabel1` | string |
| `tabLabel1Columns` | string |
| `tabLabel2` | string |
| `tabLabel2Columns` | string |
| `textFont` | string |
| `textColor` | string |
| `textBackground` | string |
| `markSource` | string |
| `info0` | string |
| `info0Columns` | string |
| `info1` | string |
| `info1Columns` | string |
| `info2` | string |
| `info2Columns` | string |
| `info3` | string |
| `info3Columns` | string |
| `noticeTitle` | string |
| `noticeTitleColumns` | string |
| `noticeBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY) |
| `noticeHeaders` | list of records (text, left, top, font, color, background) |
| `notice` | list of records (left, top, bandWidth, kind, mode, text, rank, rankText, rankColumns, server, serverLeft, mark, number, numberLeft) |
| `noticeFrameMode` | string |
| `leaveButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `membersShown` | bool |
| `membersBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY) |
| `membersHeaders` | list of records (text, left, top, font, color, background) |
| `members` | list of records (left, top, bandWidth, kind, mode, text, rank, rankText, rankColumns, server, serverLeft, mark, number, numberLeft) |
| `masterButtonsShown` | bool |
| `assignButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `dismissButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `kickButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `noUnion` | bool |
| `noUnionLines` | list of records (top, text, kind) |
| `unionsBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY) |
| `unionsHeaders` | list of records (text, left, top, font, color, background) |
| `unions` | list of records (left, top, bandWidth, kind, mode, text, rank, rankText, rankColumns, server, serverLeft, mark, number, numberLeft) |
| `unionButtonsShown` | bool |
| `unionKickShown` | bool |
| `unionLeaveButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `unionKickButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `createX` | int |
| `createY` | int |
| `createPage` | int |
| `createTitle` | string |
| `createHasGuild` | bool |
| `createQuestion` | string |
| `createGuildLine` | string |
| `createGuildLineColumns` | string |
| `createButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `createMarkButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `createBackButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `createNextButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `createCloseMode` | string |
| `createCloseHelpShown` | bool |
| `createCloseHelpText` | string |
| `createNameLabel` | string |
| `createFieldShown` | bool |
| `createFieldText` | string |
| `createFieldMasked` | bool |
| `createFieldMultiline` | bool |
| `createFieldFirstColumn` | int |
| `createFieldCaretRow` | int |
| `createFieldCaretColumn` | int |
| `createFieldSelectionStart` | int |
| `createFieldSelectionEnd` | int |
| `createFieldBlackUnder` | bool |
| `createFieldRowHeight` | int |
| `createFieldVisibleLines` | int |
| `createFieldLineCount` | int |
| `createEditorMode` | string |
| `createCells` | list of records (mark, left, top) |
| `createPalette` | list of records (mark, left, top) |
| `createChosen` | list of records (mark, left, top) |
| `createFirstRow` | string |
| `createSecondRow` | string |
| `createName` | string |
| `createNameColumns` | string |
| `createTextColor` | string |
| `createTextBackground` | string |
| `createNewMark` | string |
| `positionsX` | int |
| `positionsY` | int |
| `assistantChosen` | bool |
| `battleMasterChosen` | bool |
| `positionsMode0` | string |
| `positionsMode1` | string |
| `positionsText0` | string |
| `positionsText0Columns` | string |
| `positionsText1` | string |
| `positionsText1Columns` | string |
| `positionsText2` | string |
| `positionsText2Columns` | string |
| `positionsText3` | string |
| `positionsText3Columns` | string |
| `positionsFont` | string |
| `positionsTextColor` | string |
| `positionsTextBackground` | string |
| `positionsOk` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `positionsCancel` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |

Zones:

- `positions`
- `assistant`
- `battleMaster`
- `ok`
- `cancel`
- `guild`
- `close`
- `tab`
- `members`
- `notice`
- `unions`
- `memberButton`
- `leave`
- `unionLeave`
- `unionKick`
- `guildMaster`
- `create`
- `mark`
- `next`
- `back`
- `nameField`
- `grid`
- `palette`

Notes:

- A row whose `kind` is `elegida` is the chosen one, and its band is not the same in every window: the guild's
  rows (`FillTheRowBand`) draw it with the band at 0.5, while the lists that name their rows by `RowKindOf` (the
  old lists of the other windows, whose bar is `s1-barra-vieja`) draw their `elegida` with the band at 0.3.
- A text's colour in these documents (`textColor`, a header's `color`, `createTextColor`, `positionsTextColor`...)
  is data: the colour the original's DC held when it drew that text, not a closed set of kinds. A skin recolours a
  kind of text with `mu-tint`; the kinds that are a closed set (a row's `elegida`, a button's look) are words.

## oldWindows

| Field | Kind |
| --- | --- |
| `frameLeft` | int |
| `frameTop` | int |
| `frameWidth` | int |
| `frameHeight` | int |
| `frameShadow` | bool |
| `frameBorder` | bool |
| `frameTitled` | bool |
| `frameResizable` | bool |
| `frameDim` | bool |
| `frameMinimize` | bool |
| `frameStretch` | bool |
| `frameStretched` | bool |
| `frameMode` | string |
| `minimizeKind` | string |
| `stretchKind` | string |
| `closeKind` | string |
| `titleText` | string |
| `titleLeft` | int |
| `titleTop` | int |
| `titleFont` | string |
| `titleColor` | string |
| `titleBackground` | string |
| `boxLines` | list of records (text, left, top, font, color, background) |
| `boxButtonCount` | int |
| `boxButton0Left` | int |
| `boxButton0Top` | int |
| `boxButton1Left` | int |
| `boxButton1Top` | int |
| `boxButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `boxButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `addButton0Left` | int |
| `addButton0Top` | int |
| `addButton1Left` | int |
| `addButton1Top` | int |
| `addButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `addButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `addFieldShown` | bool |
| `addFieldLeft` | int |
| `addFieldTop` | int |
| `addFieldWidth` | int |
| `addFieldHeight` | int |
| `addFieldText` | string |
| `addFieldMasked` | bool |
| `addFieldMultiline` | bool |
| `addFieldFirstColumn` | int |
| `addFieldCaretRow` | int |
| `addFieldCaretColumn` | int |
| `addFieldSelectionStart` | int |
| `addFieldSelectionEnd` | int |
| `addFieldBlackUnder` | bool |
| `addFieldRowHeight` | int |
| `addFieldVisibleLines` | int |
| `addFieldLineCount` | int |
| `listShown` | bool |
| `listLeft` | exact float |
| `listTop` | exact float |
| `listWidth` | exact float |
| `listHeight` | exact float |
| `listRightEdgeLeft` | exact float |
| `listBottomEdgeTop` | exact float |
| `listBackBlink` | exact float |
| `listBlink` | exact float |
| `listRows` | list of records (stripe, stripeKind, bandLeft, bandTop, bandWidth, bandHeight, text, textLeft, textTop, font, color, background, marked, markLeft, markTop) |
| `iconsLeft` | int |
| `iconsTop` | int |
| `iconsWidth` | int |
| `iconsHeight` | int |
| `iconsFriendsOpen` | bool |
| `iconsManLit` | bool |
| `iconsLetterShown` | bool |
| `iconsPushUv` | string |
| `tab` | int |
| `bottomLeft` | exact float |
| `bottomTop` | exact float |
| `bottomWidth` | exact float |
| `bottomHeight` | exact float |
| `barLeft` | exact float |
| `barWidth` | exact float |
| `barLineTop` | exact float |
| `barTop` | exact float |
| `barLowerLineTop` | exact float |
| `marksTop` | exact float |
| `marksHeight` | exact float |
| `marksTickTop` | exact float |
| `listBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `friendRows` | list of records (bandKind, bandLeft, bandTop, bandWidth, nameText, nameLeft, nameTop, nameFont, nameColor, nameBackground, placeText, placeLeft, placeTop, placeFont, placeColor, placeBackground) |
| `windowRows` | list of records (bandKind, bandLeft, bandTop, bandWidth, titleText, titleLeft, titleTop, titleFont, titleColor, titleBackground) |
| `letterRows` | list of records (bandKind, bandLeft, bandTop, bandWidth, checkLeft, checkTop, checkChecked, mailLeft, mailTop, mailKind, senderText, senderLeft, senderTop, senderFont, senderColor, senderBackground, senderDrawn, senderColumns, dateText, dateLeft, dateTop, dateFont, dateColor, dateBackground, dateDrawn, dateColumns, subjectText, subjectLeft, subjectTop, subjectFont, subjectColor, subjectBackground, subjectDrawn, subjectColumns) |
| `marks` | list of records (left) |
| `tabTitle0Text` | string |
| `tabTitle0Left` | int |
| `tabTitle0Top` | int |
| `tabTitle0Font` | string |
| `tabTitle0Color` | string |
| `tabTitle0Background` | string |
| `tabTitle1Text` | string |
| `tabTitle1Left` | int |
| `tabTitle1Top` | int |
| `tabTitle1Font` | string |
| `tabTitle1Color` | string |
| `tabTitle1Background` | string |
| `tabTitle2Text` | string |
| `tabTitle2Left` | int |
| `tabTitle2Top` | int |
| `tabTitle2Font` | string |
| `tabTitle2Color` | string |
| `tabTitle2Background` | string |
| `allCheckLeft` | int |
| `allCheckTop` | int |
| `allCheckChecked` | bool |
| `allMailLeft` | int |
| `allMailTop` | int |
| `tabButtonCount` | int |
| `tabButtonLeft0` | int |
| `tabButtonTop0` | int |
| `tabButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `tabButtonLeft1` | int |
| `tabButtonTop1` | int |
| `tabButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `tabButtonLeft2` | int |
| `tabButtonTop2` | int |
| `tabButton2` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `tabButtonLeft3` | int |
| `tabButtonTop3` | int |
| `tabButton3` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `tabButtonLeft4` | int |
| `tabButtonTop4` | int |
| `tabButton4` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `bandLeft` | exact float |
| `bandTop` | exact float |
| `bandWidth` | exact float |
| `headerPieces` | list of records (kind, left, top, width, height) |
| `lineLeft` | exact float |
| `lineTop` | exact float |
| `lineWidth` | exact float |
| `headerTitle0Text` | string |
| `headerTitle0Left` | int |
| `headerTitle0Top` | int |
| `headerTitle0Font` | string |
| `headerTitle0Color` | string |
| `headerTitle0Background` | string |
| `headerTitle1Text` | string |
| `headerTitle1Left` | int |
| `headerTitle1Top` | int |
| `headerTitle1Font` | string |
| `headerTitle1Color` | string |
| `headerTitle1Background` | string |
| `headerTitle2Text` | string |
| `headerTitle2Left` | int |
| `headerTitle2Top` | int |
| `headerTitle2Font` | string |
| `headerTitle2Color` | string |
| `headerTitle2Background` | string |
| `stateText` | string |
| `stateLeft` | int |
| `stateTop` | int |
| `stateFont` | string |
| `stateColor` | string |
| `stateBackground` | string |
| `stateCheckLeft` | int |
| `stateCheckTop` | int |
| `stateCheckChecked` | bool |
| `chatLinesBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `chatLines` | list of records (kind, nameText, nameLeft, nameTop, nameFont, nameColor, nameBackground, textText, textLeft, textTop, textFont, textColor, textBackground) |
| `chatMembersBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `chatMemberRows` | list of records (bandKind, bandLeft, bandTop, bandWidth, nameText, nameLeft, nameTop, nameFont, nameColor, nameBackground, placeText, placeLeft, placeTop, placeFont, placeColor, placeBackground) |
| `chatInvitesBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `chatInviteRows` | list of records (bandKind, bandLeft, bandTop, bandWidth, nameText, nameLeft, nameTop, nameFont, nameColor, nameBackground, placeText, placeLeft, placeTop, placeFont, placeColor, placeBackground) |
| `chatInvitesSeparatorShown` | bool |
| `chatInvitesSeparatorLeft` | exact float |
| `chatInvitesSeparatorMiddleLeft` | exact float |
| `chatInvitesSeparatorFarLeft` | exact float |
| `chatInvitesSeparatorTop` | exact float |
| `chatInvitesSeparatorHeight` | exact float |
| `chatInvitesSeparatorMode` | string |
| `chatMembersSeparatorShown` | bool |
| `chatMembersSeparatorLeft` | exact float |
| `chatMembersSeparatorMiddleLeft` | exact float |
| `chatMembersSeparatorFarLeft` | exact float |
| `chatMembersSeparatorTop` | exact float |
| `chatMembersSeparatorHeight` | exact float |
| `chatMembersSeparatorMode` | string |
| `chatBottomLeft` | exact float |
| `chatBottomWidth` | exact float |
| `chatBottomLineTop` | exact float |
| `chatBottomBarTop` | exact float |
| `chatInviteShown` | bool |
| `chatInviteLeft` | int |
| `chatInviteTop` | int |
| `chatInvite` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `chatFieldShown` | bool |
| `chatFieldLeft` | int |
| `chatFieldTop` | int |
| `chatFieldWidth` | int |
| `chatFieldHeight` | int |
| `chatFieldText` | string |
| `chatFieldMasked` | bool |
| `chatFieldMultiline` | bool |
| `chatFieldFirstColumn` | int |
| `chatFieldCaretRow` | int |
| `chatFieldCaretColumn` | int |
| `chatFieldSelectionStart` | int |
| `chatFieldSelectionEnd` | int |
| `chatFieldBlackUnder` | bool |
| `chatFieldRowHeight` | int |
| `chatFieldVisibleLines` | int |
| `chatFieldLineCount` | int |
| `chatFieldMode` | string |
| `chatSendShown` | bool |
| `chatSendLeft` | int |
| `chatSendTop` | int |
| `chatSend` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `readBodyBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `readBody` | list of records (text, left, top, font, color, background) |
| `readLeft` | exact float |
| `readWidth` | exact float |
| `readButtonsWidth` | exact float |
| `readButtonsLineTop` | exact float |
| `readButtonsBarTop` | exact float |
| `readPortraitSide` | bool |
| `readPortraitLineLeft` | exact float |
| `readHeaderLineTop` | exact float |
| `readHeaderBarTop` | exact float |
| `readMode` | string |
| `readHeaderText` | string |
| `readHeaderLeft` | int |
| `readHeaderTop` | int |
| `readHeaderFont` | string |
| `readHeaderColor` | string |
| `readHeaderBackground` | string |
| `readButtonCount` | int |
| `readButtonLeft0` | int |
| `readButtonTop0` | int |
| `readButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `readButtonLeft1` | int |
| `readButtonTop1` | int |
| `readButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `readButtonLeft2` | int |
| `readButtonTop2` | int |
| `readButton2` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `readButtonLeft3` | int |
| `readButtonTop3` | int |
| `readButton3` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `readButtonLeft4` | int |
| `readButtonTop4` | int |
| `readButton4` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `writeLeft` | exact float |
| `writeWidth` | exact float |
| `writeHeaderTop` | exact float |
| `writeHeaderLine1Top` | exact float |
| `writeHeaderLine2Top` | exact float |
| `writeBottomTop` | exact float |
| `writeToLabelText` | string |
| `writeToLabelLeft` | int |
| `writeToLabelTop` | int |
| `writeToLabelFont` | string |
| `writeToLabelColor` | string |
| `writeToLabelBackground` | string |
| `writeToLabelDrawn` | bool |
| `writeToLabelColumns` | string |
| `writeSubjectLabelText` | string |
| `writeSubjectLabelLeft` | int |
| `writeSubjectLabelTop` | int |
| `writeSubjectLabelFont` | string |
| `writeSubjectLabelColor` | string |
| `writeSubjectLabelBackground` | string |
| `writeSubjectLabelDrawn` | bool |
| `writeSubjectLabelColumns` | string |
| `writeToShown` | bool |
| `writeToLeft` | int |
| `writeToTop` | int |
| `writeToWidth` | int |
| `writeToHeight` | int |
| `writeToText` | string |
| `writeToMasked` | bool |
| `writeToMultiline` | bool |
| `writeToFirstColumn` | int |
| `writeToCaretRow` | int |
| `writeToCaretColumn` | int |
| `writeToSelectionStart` | int |
| `writeToSelectionEnd` | int |
| `writeToBlackUnder` | bool |
| `writeToRowHeight` | int |
| `writeToVisibleLines` | int |
| `writeToLineCount` | int |
| `writeSubjectShown` | bool |
| `writeSubjectLeft` | int |
| `writeSubjectTop` | int |
| `writeSubjectWidth` | int |
| `writeSubjectHeight` | int |
| `writeSubjectText` | string |
| `writeSubjectMasked` | bool |
| `writeSubjectMultiline` | bool |
| `writeSubjectFirstColumn` | int |
| `writeSubjectCaretRow` | int |
| `writeSubjectCaretColumn` | int |
| `writeSubjectSelectionStart` | int |
| `writeSubjectSelectionEnd` | int |
| `writeSubjectBlackUnder` | bool |
| `writeSubjectRowHeight` | int |
| `writeSubjectVisibleLines` | int |
| `writeSubjectLineCount` | int |
| `writeBodyShown` | bool |
| `writeBodyLeft` | int |
| `writeBodyTop` | int |
| `writeBodyWidth` | int |
| `writeBodyHeight` | int |
| `writeBodyText` | string |
| `writeBodyMasked` | bool |
| `writeBodyMultiline` | bool |
| `writeBodyFirstColumn` | int |
| `writeBodyCaretRow` | int |
| `writeBodyCaretColumn` | int |
| `writeBodySelectionStart` | int |
| `writeBodySelectionEnd` | int |
| `writeBodyBlackUnder` | bool |
| `writeBodyRowHeight` | int |
| `writeBodyVisibleLines` | int |
| `writeBodyLineCount` | int |
| `writeBodyBar` | list of records (arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, mode, edgeMode, thumbMode) |
| `writeMode` | string |
| `writeButtonCount` | int |
| `writeButtonLeft0` | int |
| `writeButtonTop0` | int |
| `writeButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `writeButtonLeft1` | int |
| `writeButtonTop1` | int |
| `writeButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `writeButtonLeft2` | int |
| `writeButtonTop2` | int |
| `writeButton2` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `writeButtonLeft3` | int |
| `writeButtonTop3` | int |
| `writeButton3` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `writeButtonLeft4` | int |
| `writeButtonTop4` | int |
| `writeButton4` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |

Notes:

- The old windows' documents name a look by its `kind`, in Spanish: a button is `normal`, `encima`, `apretado` or
  `deshabilitado`; a chosen row's band is `elegida` (or `elegida-con-teclas`); a chat line is `sistema` or
  `miembro`; a letter is `leida` or `nueva`; a window that lost the focus is `apagada`; a stripe of the window
  list is `elegida` or `en-espera`; the window list's own pieces are `fondo` and `borde`, and the blink reaches them
  as a number (`listBlink`, `listBackBlink`: the alpha the original's palette makes of it). A text's colour is
  data: the colours the original's DC held for that row, not a closed set. The friend icons of the bar live in this model too (`icons...`): there is no
  separate `friendIcons` section.

## login

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `accountText` | string |
| `accountMasked` | bool |
| `accountMultiline` | bool |
| `accountFirstColumn` | int |
| `accountCaretRow` | int |
| `accountCaretColumn` | int |
| `accountSelectionStart` | int |
| `accountSelectionEnd` | int |
| `accountBlackUnder` | bool |
| `accountRowHeight` | int |
| `accountVisibleLines` | int |
| `accountMeasureFont` | string |
| `accountLineCount` | int |
| `passwordText` | string |
| `passwordMasked` | bool |
| `passwordMultiline` | bool |
| `passwordFirstColumn` | int |
| `passwordCaretRow` | int |
| `passwordCaretColumn` | int |
| `passwordSelectionStart` | int |
| `passwordSelectionEnd` | int |
| `passwordBlackUnder` | bool |
| `passwordRowHeight` | int |
| `passwordVisibleLines` | int |
| `passwordMeasureFont` | string |
| `passwordLineCount` | int |
| `focus` | string |
| `okFrame` | int |
| `okState` | string |
| `okLabel` | string |
| `cancelFrame` | int |
| `cancelState` | string |
| `cancelLabel` | string |
| `accountLabel` | string |
| `passwordLabel` | string |
| `title` | string |

Zones:

- `window`
- `account`
- `password`
- `ok`
- `cancel`

## servers

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `descriptionHeight` | int |
| `serversTop` | int |
| `descriptionShown` | bool |
| `description0` | string |
| `description1` | string |
| `groups` | list of records (frame, state, label, index, column, row) |
| `servers` | list of records (frame, state, label, index, row, loadWidth, nonPvp) |
| `frame` | list of records (left, top, width, height, u, v, line) |
| `groupTwenty0` | string |
| `groupTwenty1` | string |
| `groupTwenty2` | string |
| `groupTwentyColor` | string |

Zones:

- `window`
- `group`
- `server`
- `description`

## loginBar

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `width` | int |
| `menuFrame` | int |
| `menuState` | string |
| `menuLabel` | string |
| `creditFrame` | int |
| `creditState` | string |
| `creditLabel` | string |

Zones:

- `bar`
- `menu`
- `credit`

## credits

| Field | Kind |
| --- | --- |
| `scaleX` | exact float |
| `scaleY` | exact float |
| `decoLeft` | int |
| `decoTop` | int |
| `illustration` | int |
| `illustrationOpacity` | exact float |
| `title` | string |
| `role` | string |
| `names` | list of records (left, width, text) |
| `bar0Opacity` | exact float |
| `bar1Opacity` | exact float |
| `bar2Opacity` | exact float |
| `closeFrame` | int |
| `closeState` | string |
| `closeLabel` | string |

Zones:

- `close`

## menu

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `height` | int |
| `quitFrame` | int |
| `quitState` | string |
| `quitLabel` | string |
| `serverFrame` | int |
| `serverState` | string |
| `serverLabel` | string |
| `optionsFrame` | int |
| `optionsState` | string |
| `optionsLabel` | string |
| `closeFrame` | int |
| `closeState` | string |
| `closeLabel` | string |
| `anotherServer` | bool |

season1's document does not read `anotherServer`: the other-server button is hidden while `serverState` says it is disabled.

Zones:

- `frame`
- `button`

## notice

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `kind` | string |
| `lineCount` | int |
| `line0` | string |
| `line1` | string |
| `code` | string |
| `okFrame` | int |
| `okState` | string |
| `okLabel` | string |
| `cancelFrame` | int |
| `cancelState` | string |
| `cancelLabel` | string |

Zones:

- `box`
- `ok`
- `cancel`
- `code`

## loginTexts

| Field | Kind |
| --- | --- |
| `leftShown` | bool |
| `rightShown` | bool |
| `versionShown` | bool |
| `left` | string |
| `right` | string |
| `version` | string |
| `leftX` | int |
| `textsTop` | int |
| `versionTop` | int |

## selection

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `width` | int |
| `createFrame` | int |
| `createState` | string |
| `createLabel` | string |
| `menuFrame` | int |
| `menuState` | string |
| `menuLabel` | string |
| `connectFrame` | int |
| `connectState` | string |
| `connectLabel` | string |
| `deleteFrame` | int |
| `deleteState` | string |
| `deleteLabel` | string |
| `serverNotice` | string |
| `rightText` | string |
| `blocked0` | string |
| `blocked1` | string |

Zones:

- `bar`
- `create`
- `menu`
- `connect`
- `delete`

## createBase

| Field | Kind |
| --- | --- |

## create

| Field | Kind |
| --- | --- |
| `left` | int |
| `top` | int |
| `attributesHeight` | int |
| `class0Frame` | int |
| `class0State` | string |
| `class0Label` | string |
| `class1Frame` | int |
| `class1State` | string |
| `class1Label` | string |
| `class2Frame` | int |
| `class2State` | string |
| `class2Label` | string |
| `class3Frame` | int |
| `class3State` | string |
| `class3Label` | string |
| `class4Frame` | int |
| `class4State` | string |
| `class4Label` | string |
| `okFrame` | int |
| `okState` | string |
| `okLabel` | string |
| `cancelFrame` | int |
| `cancelState` | string |
| `cancelLabel` | string |
| `attributes` | list of records (value, label, row) |
| `description0` | string |
| `description1` | string |
| `name` | string |
| `nameLeft` | int |
| `nameTop` | int |
| `nameColumns` | int |

Zones:

- `class`
- `ok`
- `cancel`
- `vista`

## balloons

| Field | Kind |
| --- | --- |
| `balloons` | list of records (boxLeft, boxTop, left, top, name, nameKind, guild, classAndLevel, extraLines, extra0, extra1, extra2) |

## loading

| Field | Kind |
| --- | --- |
| `scaleX` | exact float |
| `scaleY` | exact float |
| `barWidth` | int |

## worldLoading

| Field | Kind |
| --- | --- |
| `scaleX` | exact float |
| `scaleY` | exact float |

## chatLog

| Field | Kind |
| --- | --- |
| `x` | int |
| `frameY` | int |
| `framed` | bool |
| `width` | int |
| `height` | int |
| `sides` | int |
| `sideRows` | list of records (index) |
| `backgroundAlpha` | exact float |
| `upArrow` | string |
| `downArrow` | string |
| `thumb` | string |
| `barTop` | exact float |
| `thumbY` | exact float |
| `thumbWidth` | exact float |
| `thumbHeight` | exact float |
| `trackHeight` | exact float |
| `allFit` | bool |
| `gripPressed` | bool |
| `filterTitle` | string |
| `rows` | list of records (top, name, text, nameWidth, nameKind, textKind, inheritedText, inheritedBackground, blinking) |
| `buttonsAlpha` | exact float |
| `buttonsShown` | bool |
| `button0` | string |
| `button1` | string |
| `button2` | string |
| `helpShown` | bool |
| `help` | int |
| `helpText` | string |

Zones:

- `chatLog`
- `upArrow`
- `downArrow`
- `track`
- `topEdge`
- `resize`
- `buttonsArea`
- `button`

Notes:

A row's `nameKind` and `textKind` are `susurro`, `sistema`, `error`, `charla`, `grupo`, `gremio`, `aviso-gremio` or `heredado` (the row's `inheritedText` and `inheritedBackground` are its colours, 0xAABBGGRR in hex digits). `upArrow` and `downArrow` are `normal`, `encima` or `apretado`; `thumb` is those or `arrastrado`; `button0` to `button2` are `normal`, `encima`, `apretado` or `apagado` (the first, with F2 off). `framed` is the log in its window. The zones are what the game clicks and highlights: `upArrow`, `downArrow`, `track` (its left), `topEdge`, `resize` (the rectangle that counts as over the log), `buttonsArea` (where the buttons appear) and `button` (index 0 to 2); a piece moved from season1's place is clicked over its whole box. A button moved out of the strip they leave from (above y 416) needs `buttonsArea` to reach it: there they leave unless the mouse is in that area or on one of them. `chatLog` only names the frame's box: the game clicks nothing by it.

## chatInput

| Field | Kind |
| --- | --- |
| `boxShown` | bool |
| `fieldsShown` | bool |
| `messageText` | string |
| `messageMasked` | bool |
| `messageMultiline` | bool |
| `messageFirstColumn` | int |
| `messageCaretRow` | int |
| `messageCaretColumn` | int |
| `messageSelectionStart` | int |
| `messageSelectionEnd` | int |
| `messageBlackUnder` | bool |
| `messageRowHeight` | int |
| `messageVisibleLines` | int |
| `messageMeasureFont` | string |
| `messageLineCount` | int |
| `whisperText` | string |
| `whisperMasked` | bool |
| `whisperMultiline` | bool |
| `whisperFirstColumn` | int |
| `whisperCaretRow` | int |
| `whisperCaretColumn` | int |
| `whisperSelectionStart` | int |
| `whisperSelectionEnd` | int |
| `whisperBlackUnder` | bool |
| `whisperRowHeight` | int |
| `whisperVisibleLines` | int |
| `whisperMeasureFont` | string |
| `whisperLineCount` | int |
| `names` | list of records (top, name) |
| `whisperMode` | bool |

Zones:

- `messageField`
- `whisperField`

Notes:

`messageText`... and `whisperText`... are `mu-edit`'s attributes of the two fields, and `messageField` and `whisperField` the rectangles the game gives them. `names` lists the other places' whisper names that are not empty, each with its `top`.

## messages

| Field | Kind |
| --- | --- |
| `notices` | list of records (top, text, kind) |
| `areaShown` | bool |
| `area` | list of records (top, text, kind, swapped, inheritedText, inheritedBackground) |

Notes:

`notices` are the centred notices with a text, each at its `top` and centred on 320; a `kind` is `resaltado`, `encendido` or `apagado`. `area` are the old message area's rows, shown when `areaShown`: a `kind` is `susurro`, `sistema`, `error`, `charla`, `grupo`, `gremio` or `heredado` (the row's `inheritedText` and `inheritedBackground` are its colours, 0xAABBGGRR in hex digits), and `swapped` swaps the text's colour and the background's.

## heroNotices

| Field | Kind |
| --- | --- |
| `ink` | string |
| `icons` | list of records (slot, left, atlas, cell) |
| `textColor` | string |
| `textBackground` | string |
| `ammo` | list of records (left, top, text) |
| `helperShown` | bool |
| `helperEnd` | int |
| `helperTop` | int |
| `helperText` | string |
| `helperGaugeLeft` | exact float |
| `helperGaugeTop` | exact float |
| `helperFill` | int |
| `summonShown` | bool |
| `summonEnd` | int |
| `summonTop` | int |
| `summonText` | string |
| `summonGaugeLeft` | exact float |
| `summonGaugeTop` | exact float |
| `summonFill` | int |
| `summonInk` | string |
| `durabilityShown` | bool |
| `durabilityLeft` | int |
| `durability` | list of records (top, text, kind) |
| `macroShown` | bool |
| `macroTextLeft` | int |
| `macroGaugeLeft` | exact float |
| `macroGaugeTop` | exact float |
| `macroFill` | int |
| `macroInk` | string |
| `macroTextColor` | string |
| `macroTextBackground` | string |

Zones:

- `icon`

Notes:

`icons` are the status icons, each at its `left` on row 1: its `atlas` is `habilidad`, `habilidad2`, `comando` or `estado` (Skill.jpg, Skill2.jpg, command.jpg and StatusIcon.jpg), its `cell` is in the atlas's 8 columns and its `slot` (0 to 7) is the index of the zone `icon`, where the hover is asked. A warning's row has a `kind`: `rota`, `casi-rota`, `muy-gastada` or `gastada`. `ink`, `summonInk` and `macroInk` are glColor4f's colours ("r g b a") left by what was drawn before: they tint the icons and texts. `textColor`, `textBackground` and the macro's two are the DC's colours, 0xAABBGGRR in hex digits. The gauges' corners come already kept on the screen.

## slides

| Field | Kind |
| --- | --- |
| `queues` | list of records (aboveTop, aboveWidth, aboveHeight, aboveColor, belowTop, belowWidth, belowHeight, belowColor, bandTop, bandWidth, bandHeight, bandColor, textShown, text, left, clipLeft, top, font, color) |

Notes:

`queues` are the banner's drawn queues, in order: three black strips (`above`, `below`, `band`, their colour "0 0 0 a") and, with `textShown`, the text at `left`, `top`, clipped at the screen's left by `clipLeft` when it is negative. Its `font` is `normal` or `bold` and its `color` comes with the notice (0xAABBGGRR in hex digits).

## bubbles

| Field | Kind |
| --- | --- |
| `bubbles` | list of records (boxes: list of records (left, top, width, rows, text, shop, chosen, swapped, textKind, backgroundKind, prefixColumns, prefixKind, clampY)) |
| `places` | list of records (left, top) |

Notes:

`bubbles` are the bubbles in draw order, each with its one-line `boxes`, and `places` where each bubble goes, in the same order. A place's `left` and `top` are pixels of the projected canvas, a box's are pixels from its bubble's place: moving the element at the place moves the whole bubble. A box has `width` box columns and `rows` rows. With `shop` it is a shop owner's header or title, in bold, lit with `chosen`: `textKind` and `backgroundKind` name the colours of its name, `prefixKind` of text 1104, with the kinds `cabecera`, `nombre`, `aviso-pk`, `asesino` and `asesino-mayor`. Otherwise `textKind` is `npc`, `heroe`, `heroe-menor`, `comun`, `aviso-pk`, `asesino`, `asesino-mayor`, `linea` or `apagada`; `backgroundKind` is `propio`, `aliado`, `sin-gremio-ambos` (neither has a guild), `rival`, `otro`, `sin-gremio`, `gremio` or `otro-gremio`; `prefixKind` is `propio`, `aliado`, `sin-gremio-ambos`, `rival` or `otro`, and `swapped` exchanges text and background under the mouse. The first `prefixColumns` columns are in the prefix's colour.

## shopSigns

| Field | Kind |
| --- | --- |
| `signs` | list of records (rows: list of records (left, top, width, rows, text, font, kind, chosen)) |
| `places` | list of records (left, top) |
| `ink` | string |
| `mode` | string |

Notes:

`signs` are the signs in draw order, each with its one-line `rows`, and `places` where each sign goes, in the same order. A place's `left` and `top` are pixels of the projected canvas, a row's are pixels from its sign's place: moving the element at the place moves the whole sign. The rows are in the `font` `normal` or `bold`. A row's `kind` is `cabecera`, `nombre`, `linea`, `aviso-pk`, `asesino` or `asesino-mayor`, lit with `chosen`. `ink` is glColor4f's colour ("r g b a") and `mode` the blend (`alpha`, `opaque` or `additive`) left by what was drawn before the signs.
