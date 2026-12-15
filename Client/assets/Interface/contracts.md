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
| `guildLineColumns` | string |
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
| `noUnionLines` | list of records (top, text, highlighted) |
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
  old lists of the other windows, `s1-barra-lista`) draw their `elegida` with the band at 0.3.
