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
