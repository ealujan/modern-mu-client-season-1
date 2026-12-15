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
