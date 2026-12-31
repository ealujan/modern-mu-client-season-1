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
| `language` | int |
| `languages` | list of strings |
| `modernGraphics` | bool |
| `smoothEdges` | bool |
| `sharpTextures` | bool |
| `lightGlow` | bool |
| `realShadows` | bool |
| `detailedLight` | bool |
| `contactShadows` | bool |
| `softEffects` | bool |
| `mapColors` | bool |
| `modernGraphicsReady` | bool |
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
| `keepBeforeMode` | int |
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
| `experiencePercent` | int |
| `level` | int |
| `experienceHelpShown` | bool |
| `experienceHelpText` | string |
| `experienceNow` | string |
| `experienceNext` | string |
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
| `friendsHelpShown` | bool |
| `friendsHelpText` | string |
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
| `chatLeft` | int |
| `chatRight` | int |
| `worldLeft` | int |
| `worldRight` | int |
| `chatFieldOpen` | bool |
| `cellX` | int |
| `cellY` | int |
| `lifeNumber` | int |
| `manaNumber` | int |
| `quickSlotCount0` | int |
| `quickSlotCount1` | int |
| `quickSlotCount2` | int |
| `levelUp` | bool |
| `levelBefore` | int |
| `experiencePartDone` | int |
| `lifeFill` | exact float |
| `lifeTrail` | exact float |
| `lifeShown` | int |
| `lifeRecovered` | bool |
| `manaFill` | exact float |
| `manaTrail` | exact float |
| `manaShown` | int |
| `manaRecovered` | bool |
| `agFill` | exact float |
| `agTrail` | exact float |
| `agShown` | int |
| `agRecovered` | bool |
| `skillBeforeArt` | string |
| `skillBeforeCell` | int |
| `skillBeforeChosen` | bool |
| `skillBeforeUnusable` | bool |
| `skillBeforeNumber` | int |
| `skillBeforeNumbered` | bool |
| `skillBeforeDelay` | exact float |
| `skillBeforeSlot` | int |
| `skillBeforeColumn` | int |
| `skillBeforeRow` | int |
| `skillBelt` | exact float |
| `skillSide` | int |
| `skillChangeSeconds` | exact float |
| `skillListShown` | bool |
| `skillList` | list of records (art, cell, chosen, unusable, number, numbered, delay, slot, column, row, left, top) |
| `ravenOrders` | list of records (art, cell, chosen, unusable, number, numbered, delay, slot, column, row, left, top) |
| `skillListRise` | exact float |
| `skillListSpread` | exact float |
| `skillListChosen` | bool |
| `skillPointed` | int |
| `skillMarkShown` | bool |
| `skillMarkLeft` | exact float |
| `skillMarkTop` | exact float |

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
- `skillHelp`
- `skillList`
- `ravenOrder`
- `quickSlot`

Notes:

- `chatLeft` and `chatRight` are where the chat's window starts and ends across, and `worldLeft` and `worldRight`
  what the open windows leave of the world: the screen's left edge and the first window, or the screen's right
  edge with none. In the bar's units: they follow the screen and the interface's size, and the chat's place, at
  the left edge with two windows open. With the chat out of its window, the edges are where the window opens. The
  game gives the four with the skills' list open, for a document that finds the list a place of its own.
- `levelUp` is true for 3.2 seconds from the moment the hero goes up a level, and `experiencePartDone` is,
  for 0.8 seconds, the part of the level that has just been completed, of 0 to 9; else -1. To enter the
  world is neither, and a level more while `levelUp` is true does not start it again. They are there to
  start an animation. `levelBefore` is, while `levelUp`, the level the hero had; else 0.
- `experiencePercent`, of 0 to 100, is how much of the level is done: 100 only with the next level's
  experience, or more. `experiencePhase` goes on past 10 then, as the original's. `experienceNow` and
  `experienceNext` are the help's two numbers with their commas, and empty without the help.
- `lifeValue` jumps from a value to the next; `lifeFill`, of 0 to 1, slides: down in 0.16 seconds, up in
  0.35, and in 0.6 when the rise is a sixteenth of the maximum or more. `lifeShown` is the number that goes
  with it. `lifeTrail` is `lifeFill` plus what was just lost, which stays 0.4 seconds and falls in 0.55.
  `lifeRecovered` is true for 1.35 seconds from one of those big rises. On entering the world, after a map
  loads and with another maximum the four are settled on the value. The mana's and the AG's do the same.
- `skillBeforeArt` and the rest of `skillBefore...` are the skill that leaves the bar while the hero's new
  one comes in; `skillBeforeArt` is empty at rest. `skillBelt` is how far that has gone, from 0 to 1 in 0.42
  seconds, and goes up to 1.06 on the way; `skillSide` is 1 when the new one comes from the right, because it
  is later in the list, and -1 from the left. `skillChangeSeconds` counts 1.25 seconds from its start, and is
  -1 at rest. A skill chosen in the list starts 0.08 seconds later. To enter the world is no change.
- `skillListOpen` is false from the moment the list closes, and nothing of it takes the mouse any more;
  `skillListShown` stays true, with `skillList` and `ravenOrders`, until it has closed, 0.31 seconds at most.
  `skillListRise` goes from 0 to 1 as it opens, in 0.16 seconds, and `skillListSpread` after it, from 0.07 to
  0.36, past 1 on the way; both go back as it closes. `skillListChosen` is true when it closes because a
  skill was chosen in it.
- `item.left` and `item.top` are the corner of the document's own zone of that skill (`skillList` or
  `ravenOrder`), in the bar's units: a document lays out the zones, where the cells end, and moves its cells
  to them. `skillPointed` is the `item.slot` of the one under the mouse and, as the list closes, of the
  chosen one; else -1. `skillMarkLeft` and
  `skillMarkTop`, with `skillMarkShown`, are the corner of the one under the mouse, or of the hero's with
  none, and slide from one to another in 0.1 seconds.
- `chatFieldOpen` is given with the list open: the chat's field stands over the bar's top.
- The tooltip of the hero's skill hangs from the zone `skillHelp`, for a document whose list opens over the
  zone `skill`; without it, from `skill`. It takes no mouse.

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
- `npcClose`
- `repair`
- `shop`
- `setLabel`

Notes:

- The close button takes its click in `close`. With an NPC's window open (the shop, the warehouse, the chaos box or an
  event's) it takes it in `npcClose`, which season1 has because the original's is 5 to the right of the button. A skin
  without `npcClose` takes it in `close` always. A skin copied from season1 that moves `close` must delete `npcClose`
  (or move it too).

## gridNumbers

| Field | Kind |
| --- | --- |
| `numbers` | list of records (left, top, value, bundle) |

## shop

| Field | Kind |
| --- | --- |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `tax` | string |
| `buying` | bool |
| `selling` | bool |
| `buyHelpShown` | bool |
| `buyHelpText` | string |
| `sellHelpShown` | bool |
| `sellHelpText` | string |
| `repairs` | bool |
| `repairing` | bool |
| `repairAllPressed` | bool |
| `repairHelpShown` | bool |
| `repairHelpText` | string |
| `repairAllHelpShown` | bool |
| `repairAllHelpText` | string |
| `priceLabel` | string |
| `price` | string |
| `priceKind` | string |

Zones:

- `window`
- `grid`
- `sell-area`
- `buy`
- `sell`
- `repair`
- `repair-all`

Notes:

- `window` is the window's corner and size; `grid` (8 x 15 cells), `sell-area` (where a dropped item is sold) and the
  buttons `buy`, `sell`, `repair` and `repair-all` count from it. A document without a zone keeps the original's box.
- The cross that closes the shop is the inventory's (`npcClose`).
- `priceKind` is `poco` (under 100,000), `cien-mil`, `millon` or `diez-millones` (from 10,000,000).
- `buying` and `selling` say which button is not pressed; while repairing both are false.

## vault

| Field | Kind |
| --- | --- |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `locked` | bool |
| `zenLabel` | string |
| `zen` | string |
| `zenKind` | string |
| `feeLabel` | string |
| `fee` | string |
| `depositPressed` | bool |
| `depositHelpShown` | bool |
| `depositHelpText` | string |
| `withdrawPressed` | bool |
| `withdrawHelpShown` | bool |
| `withdrawHelpText` | string |
| `lockPressed` | bool |
| `lockHelpShown` | bool |
| `lockHelpText` | string |
| `keypadOpen` | bool |

Zones:

- `window`
- `grid`
- `deposit`
- `withdraw`
- `lock`

Notes:

- `window` is the window's corner and size; `grid` (8 x 15 cells) and the buttons `deposit`, `withdraw` and `lock`
  count from it. A document without a zone keeps the original's box.
- The cross that closes the warehouse is the inventory's (`npcClose`).
- `zenKind` is `poco` (under 100,000), `cien-mil`, `millon` or `diez-millones` (from 10,000,000).

## chaosBox

| Field | Kind |
| --- | --- |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `tax` | string |
| `taxed` | bool |
| `requested` | bool |
| `name` | string |
| `nameKind` | string |
| `rate` | string |
| `rateKind` | string |
| `potionLine` | string |
| `price` | string |
| `jewel` | string |
| `jewelSecond` | string |
| `warnings` | list of records (row, text) |
| `mixPressed` | bool |
| `mixHelpShown` | bool |
| `mixHelpText` | string |

Zones:

- `window`
- `grid`
- `mix`

Notes:

- `window` is the window's corner and size; `grid` (8 x 4 cells) and the button `mix` count from it. A document
  without a zone keeps the original's box.
- The cross that closes the chaos box is the inventory's (`npcClose`).
- `taxed` says that `tax` is shown and the title stands 4 higher. With `requested`, nothing but the grid and the
  titles shows.
- `nameKind` is `nada` or `mezcla`, and `rateKind` `normal` or `extra`. `warnings` has an item for each warning:
  its `row` (0 to 2) and `text`; `potionLine` goes on the row 2.

## keypad

| Field | Kind |
| --- | --- |
| `title` | string |
| `prompt` | string |
| `barLeft` | exact float |
| `barWidth` | exact float |
| `starsLeft` | int |
| `stars` | string |
| `keys` | list of records (digit, look) |
| `okHovered` | bool |
| `cancelHovered` | bool |

Zones:

- `key`
- `ok`
- `cancel`

Notes:

- `key` (index 0 to 10, the last one erases), `ok` and `cancel` are where the game clicks, on the screen's units.
  A document without a zone keeps the original's box.
- `keys` has an item for each key: its `digit` (empty for the erase key) and `look` (`normal`, `encima` or
  `apretada`).
- `barLeft` and `barWidth` are the typed bar's exact place. `stars` is one asterisk for each typed digit, at
  `starsLeft`: the typed number is never handed over; the key under the mouse is, with its digit, as it is seen.

## trainer

| Field | Kind |
| --- | --- |
| `recovery` | bool |
| `title` | string |
| `line` | string |
| `name` | string |
| `label0` | string |
| `look0` | string |
| `price0` | string |
| `priceLook0` | string |
| `bold0` | bool |
| `label1` | string |
| `look1` | string |
| `price1` | string |
| `priceLook1` | string |
| `bold1` | bool |
| `closeHelpShown` | bool |
| `closeHelpText` | string |

Zones:

- `window`
- `menu-button`
- `recovery-button`
- `close`
- `close-help`

Notes:

- The trainer has no corner: every zone is a place on the screen. `window` is the window, `menu-button` (0 to 2)
  and `recovery-button` (0 and 1) its buttons, `close` where its cross is clicked and `close-help` where the
  cross shows its help, one unit to the right in season1 (07 Q-C958).
- A document without a zone keeps the original's box, except `menu-button` 2, which is not drawn: without it the
  menu has no third place.
- `recovery` tells the recovery from the menu. `look0` and `look1` are `normal`, `encima` or `sin-mascota`, and
  `priceLook0` and `priceLook1` `normal`, `sin-mascota` or `falta`; `bold0` and `bold1` say the price keeps the
  font of a button with the mouse over it. The recovery leaves `name` empty.

## trainerBox

| Field | Kind |
| --- | --- |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `tax` | string |
| `name` | string |
| `nameKind` | string |
| `rate` | string |
| `price` | string |
| `jewel` | string |
| `jewelSecond` | string |
| `mixPressed` | bool |
| `mixHelpShown` | bool |
| `mixHelpText` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |

Zones:

- `window`
- `grid`
- `mix`
- `close`

Notes:

- The box has no corner: its zones `window`, `grid` (8 x 4 cells), `mix` and `close` are places on the screen. A
  document without a zone keeps the original's box.
- `nameKind` is `nada` or `mezcla`. `price` is empty without a mix.

## agreement

| Field | Kind |
| --- | --- |
| `line0` | string |
| `line1` | string |
| `line2` | string |
| `line3` | string |
| `line4` | string |
| `line5` | string |
| `line6` | string |
| `line7` | string |
| `accepted` | bool |
| `acceptance` | string |
| `acceptLabel` | string |
| `backLabel` | string |

Zones:

- `window`
- `checkbox`
- `accept`
- `back`
- `close`

Notes:

- `window` is the window's corner and size; `checkbox`, `accept`, `back` and `close` count from it. A document
  without a zone keeps the original's box. The original draws nothing where `close` is.

## trade

| Field | Kind |
| --- | --- |
| `otherCells` | list of records (filled, mark) |
| `ownCells` | list of records (filled, mark) |
| `guilds` | list of records (mark, name) |
| `title` | string |
| `otherOkOn` | bool |
| `otherOkKind` | string |
| `ownOkOn` | bool |
| `ownOkKind` | string |
| `moneyPressed` | bool |
| `moneyHelpShown` | bool |
| `moneyHelpText` | string |
| `okHelpShown` | bool |
| `okHelpText` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `zenLabel` | string |
| `otherZen` | string |
| `otherZenKind` | string |
| `ownZen` | string |
| `ownZenKind` | string |
| `otherName` | string |
| `arrowTop` | exact float |
| `levelLabel` | string |
| `level` | string |
| `levelKind` | string |
| `heroName` | string |
| `pulse` | string |
| `warning` | string |
| `firstLine` | string |
| `secondLine` | string |
| `thirdLine` | string |

Zones:

- `window`
- `other-grid`
- `own-grid`
- `money`
- `ok`
- `close`

Notes:

- `window` is the window's corner and size; `other-grid` and `own-grid` (8 x 4 cells) and the buttons `money`, `ok`
  and `close` count from it. A document without a zone keeps the original's box.
- `guilds` has an item for each entry of the guild table with the other's guild: `mark` (`game:<slot>`) and `name`.
- `otherOkKind` and `ownOkKind` are `normal` or `esperando`. `otherZenKind` and `ownZenKind` are `poco` (under
  100,000), `cien-mil`, `millon` or `diez-millones`. `levelKind` is `nivel-10`, `nivel-50`, `nivel-100`, `nivel-200`
  or `nivel-300`.
- `arrowTop` is the arrow's exact top from the window's corner. `pulse` is the warning's alpha as two hex digits.

## personalShop

| Field | Kind |
| --- | --- |
| `cells` | list of records (filled, mark) |
| `title` | string |
| `own` | bool |
| `open` | bool |
| `status` | string |
| `statusHeight` | int |
| `name` | string |
| `priceShown` | bool |
| `price` | string |
| `priceKind` | string |
| `openLabel` | string |
| `closeLabel` | string |
| `pulse` | string |
| `warning` | string |
| `linesShown` | bool |
| `firstLine` | string |
| `secondLine` | string |
| `thirdLine` | string |
| `fourthLine` | string |
| `fifthLine` | string |
| `firstPulsing` | string |
| `secondPulsing` | string |

Zones:

- `window`
- `grid`
- `open`
- `close`
- `title`

Notes:

- `window` is the window's corner and size; `grid` (8 x 4 cells), the buttons `open` and `close` and the shop's
  `title` count from it. A document without a zone keeps the original's box.
- The zone `title` is where `name` is shown and clicked, not the field `title`. The zone `open` is the button,
  the field `open` whether the shop is open.
- `own` is the own shop (the strip and the two buttons), `open` whether it is open and `linesShown` whether the
  lines are written. `statusHeight` is the strip's height, and `pulse` the warnings' alpha as two hex digits.
- `price` is the price of the shop's item under the mouse, which its help also gives, and `priceKind` how much
  it is, as `zenKind` of `inventory`. Without such an item `priceShown` is off; an item of the own shop without
  a price has it on and `price` empty.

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
| `pointsLeft` | int |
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
| `withADuel` | bool |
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
| `noticeBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, fillMode) |
| `noticeHeaders` | list of records (text, left, top, font, color, background) |
| `notice` | list of records (left, top, bandWidth, kind, mode, text, rank, rankText, rankColumns, server, serverLeft, mark, number, numberLeft) |
| `noticeFrameMode` | string |
| `leaveButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `membersShown` | bool |
| `membersBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, fillMode) |
| `membersHeaders` | list of records (text, left, top, font, color, background) |
| `members` | list of records (left, top, bandWidth, kind, mode, text, rank, rankText, rankColumns, server, serverLeft, mark, number, numberLeft) |
| `masterButtonsShown` | bool |
| `assignButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `dismissButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `kickButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `noUnion` | bool |
| `noUnionLines` | list of records (top, text, kind) |
| `unionsBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, fillMode) |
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
| `createFieldCaretPlace` | int |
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
| `addFieldCaretPlace` | int |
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
| `chatFieldCaretPlace` | int |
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
| `writeToCaretPlace` | int |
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
| `writeSubjectCaretPlace` | int |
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
| `writeBodyCaretPlace` | int |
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
| `portraitLeft` | int |
| `portraitTop` | int |
| `portraitHeight` | int |
| `portraitBlank` | bool |
| `portraitHelp` | bool |
| `portraitHelpPressed` | bool |

Zones:

- `help`

Notes:

- The old windows' documents name a look by its `kind`, in Spanish: a button is `normal`, `encima`, `apretado` or
  `deshabilitado`; a chosen row's band is `elegida` (or `elegida-con-teclas`); a chat line is `sistema` or
  `miembro`; a letter is `leida` or `nueva`; a window that lost the focus is `apagada`; a stripe of the window
  list is `elegida` or `en-espera`; the window list's own pieces are `fondo` and `borde`, and the blink reaches them
  as a number (`listBlink`, `listBackBlink`: the alpha the original's palette makes of it). A text's colour is
  data: the colours the original's DC held for that row, not a closed set. The friend icons of the bar live in this model too (`icons...`): there is no
  separate `friendIcons` section.
- The letter's portrait, `carta-retrato`, is drawn after the 3D character, over it. `portraitBlank` (the black square
  and the logo) and `portraitHelp` (the help's icon) exclude each other. Its zone `help` is where a click shows or
  hides the help, from the portrait's corner; without it the click stays at the original's box.

## dialogs

| Field | Kind |
| --- | --- |
| `dialogOpen` | bool |
| `dialogKind` | string |
| `dialogRows` | list of records (text, x, y, centered, font, kind, color, background) |
| `dialogButtons` | list of records (art, state, x, y, width, height, uv, noItem, zone, label, labelX, labelY, labelCentered, labelFont, labelKind, labelColor, labelBackground) |
| `dialogFrame` | list of records (art, top, height) |
| `dialogAnswers` | list of records (top, text, textX, centered, font, kind, color, background) |
| `dialogMixBefore` | list of records (art, state, tint, x, y, width, height, mode, zone, press, zoneIndex, zoneX, zoneWidth, pressX, pressY, pressWidth, text, textX, textY, centered, font, ink, textTint, color, background) |
| `dialogListBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, fillMode) |
| `dialogListRows` | list of records (text, x, y, color, background, mode, chosen, veilX, veilY, veilWidth) |
| `dialogMixAfter` | list of records (art, state, tint, x, y, width, height, mode, zone, press, zoneIndex, zoneX, zoneWidth, pressX, pressY, pressWidth, text, textX, textY, centered, font, ink, textTint, color, background) |
| `dialogLeftArrow` | string |
| `dialogRightArrow` | string |
| `dialogFieldShown` | bool |
| `dialogFieldX` | exact float |
| `dialogFieldY` | exact float |
| `dialogFieldWidth` | exact float |
| `dialogFieldHeight` | exact float |
| `dialogFieldColor` | string |
| `dialogFieldBackground` | string |
| `dialogFieldText` | string |
| `dialogFieldMasked` | bool |
| `dialogFieldMultiline` | bool |
| `dialogFieldFirstColumn` | int |
| `dialogFieldCaretRow` | int |
| `dialogFieldCaretColumn` | int |
| `dialogFieldCaretPlace` | int |
| `dialogFieldSelectionStart` | int |
| `dialogFieldSelectionEnd` | int |
| `dialogFieldBlackUnder` | bool |
| `dialogFieldRowHeight` | int |
| `dialogFieldVisibleLines` | int |
| `dialogFieldMeasureFont` | string |
| `dialogFieldLineCount` | int |

Zones:

- `fila`
- `fila-clic`
- `aceptar`
- `aceptar-clic`
- `cancelar`
- `si`
- `si-clic`
- `no`
- `no-clic`
- `boton`
- `flecha`
- `flecha-clic`
- `respuesta`
- `objeto`
- `modo`
- `modo-clic`
- `opcion`
- `joya`
- `joya-clic`
- `paquete`
- `paquete-clic`
- `joya-separar`
- `cerrar`
- `lista`

Notes:

- The dialogs name a look by a word, in Spanish. `dialogKind` is `menu` (the Esc menu), `aceptar`, `si-no`,
  `numero`, `dinero`, `mensaje`, `paginas`, `respuestas`, `evento`, `advertencia`, `suerte`, `tienda` or
  `confirmar`; a button's `art` is `menu`, `aceptar`, `cancelar` or `suerte` and its `state` `normal` or
  `encima` (the mouse over it); `noItem` is the yes of a question whose item is missing. A text's `font` is
  `normal`, `bold` or `bigbold`, and it is centred at its `x` when `centered`.
- A text's `kind` in the menu and the notices is its ink: `normal` (white) or `rojo`. In the boxes and the
  questions it is the tint over the ink `color` on `background`: `normal` (white), `rojo`, `amarillo`,
  `respuesta-encima`, `naranja`, `alerta`, `celeste`, `titulo`, `cabecera` and `propio` (season1's colours are
  in dialogo.rcss).
- `dialogLeftArrow` and `dialogRightArrow` are empty without an arrow, else `tope`, `normal`, `encima` or
  `apretada`. `dialogFrame` holds the pieces of a box's frame, `borde` or `fila`, each with its `top` and
  `height`.
- A skin moves a button by moving its zones with it: the game tests the mouse and the press on them. `fila` and
  `fila-clic` (index 0 to 4) are the Esc menu's rows, `aceptar` the OK of a notice, `si` and `no` the two of a
  question and of a number box. The zone without `-clic` lights the button (its edges are the mouse test's), the
  `-clic` one takes the press. `objeto` (in dialogo-pregunta) is where the dialog's 3D item stands. Their places
  and sizes are in dp. A dialog uses the game's boxes until its first draw.
- In the boxes and the questions, `boton` (index 0 to 2) is a button of a box or a question, `aceptar` and
  `cancelar` the two of the personal shop's box, `flecha` and `flecha-clic` (index 0 the left, 1 the right) the
  arrows of a paged box, and `respuesta` (index 0 to 9) an NPC's answer. A button stands where the game puts it
  (`x`, `y`, from the opener) and a skin moves it from there, with the `.dentro` inside it. An answer is a place
  too, at the game's `top`, whose `.dentro` holds its zone and its text. `boton`, `respuesta` and the shop's
  `aceptar` and `cancelar` take both the light and the press. Only `left` and `top` in dp place an element or a
  zone (its own and its parents'), never margin, padding, `transform`, `right`, `bottom` or %.
- The chaos box and the jewel mix add the `dialogKind` words `modo-mezcla`, `joyas-menu`, `joyas-eleccion`,
  `joyas-separar`, `joyas-espera` and `joyas-resultado`, the `art` `caja`, `caja-clara` (0xa1's cancel and 0xa6's
  OK, lighter at rest) and `caja-blanca` (0xa4's OK, never tinted), the `state` `elegido`, `no-elegido` and `gris`,
  and the `kind` `rotulo` (a button's ink), `titulo-mezcla` (the title's ink) and `heredado` (an ink the game did
  not choose): in the mix a text's `kind` is its ink. The mix's texts and buttons are pieces (`dialogMixBefore`,
  `dialogMixAfter`), in the order the game draws them: `tint` and `textTint` are the colour laid over the art and
  the text (`normal`, `apagado`, `claro`, `gris` or `elegido`) and `ink` the `kind` of the text's own colour.
- The mix's zones: `modo` and `modo-clic` (index 0 and 1) are the chaos box's two modes; `opcion` (0 and 1) the
  jewel menu's two buttons; `joya` and `joya-clic` (0 and 1) the two jewels of the choice and `joya-separar` (0
  and 1) those of the unmix; `paquete` and `paquete-clic` (0 to 2) the three bundles; `aceptar`, `cancelar` and
  `cerrar` (the unmix's cancel while no jewel is chosen) the OK and the cancels; and `lista` the bundle list's
  frame, whose rows, bar and arrows the game counts from it. As elsewhere, a zone with `-clic` takes the press
  and the one without it lights the button; the rest do both. A skin moves a button by its `.dentro` (the
  `.sitio` has its zone as `zona` and its index as `indice`), and the list by `.lista .dentro`. The six dialogs share a
  document: its parent has the open dialog's `dialogKind` word as its class, so that a rule moves one dialog's
  piece alone (`.joyas-menu .sitio[zona="cancelar"] .dentro`).

## panels

| Field | Kind |
| --- | --- |
| `panelsOpen` | bool |
| `panelsFrame` | list of records (art, top, height, uv) |
| `panelsRows` | list of records (text, x, y, font, color, background) |
| `panelsFieldShown` | bool |
| `panelsFieldX` | exact float |
| `panelsFieldY` | exact float |
| `panelsFieldWidth` | exact float |
| `panelsFieldHeight` | exact float |
| `panelsFieldBackLeft` | exact float |
| `panelsFieldBackTop` | exact float |
| `panelsFieldColor` | string |
| `panelsFieldBackground` | string |
| `panelsFieldText` | string |
| `panelsFieldMasked` | bool |
| `panelsFieldMultiline` | bool |
| `panelsFieldFirstColumn` | int |
| `panelsFieldCaretRow` | int |
| `panelsFieldCaretColumn` | int |
| `panelsFieldCaretPlace` | int |
| `panelsFieldSelectionStart` | int |
| `panelsFieldSelectionEnd` | int |
| `panelsFieldBlackUnder` | bool |
| `panelsFieldRowHeight` | int |
| `panelsFieldVisibleLines` | int |
| `panelsFieldMeasureFont` | string |
| `panelsFieldLineCount` | int |
| `panelsTimerShown` | bool |
| `panelsTimerTop` | exact float |
| `panelsTimerWidth` | exact float |
| `panelsTimerUv` | string |
| `panelsButton0` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `panelsLeft0` | exact float |
| `panelsTop0` | exact float |
| `panelsButton1` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `panelsLeft1` | exact float |
| `panelsTop1` | exact float |

Zones:

- `boton`

Notes:

- The panels' dialog: `panelsFrame` holds its box, `borde` or `fila`, each with its `top`, `height` and `uv` (the
  last row is what is left of the height). A button's `kind` is `normal`, `encima`, `apretado` or
  `deshabilitado` and `over` is `si` with the mouse on it; a skin places it with `.sitio .dentro`. There are two:
  `panelsButton0` and `panelsButton1`, at `panelsLeft0`, `panelsTop0` and so on.
- The panels' dialog's zone `boton` (index 0 the OK, Yes or Confirm; 1 the No or Cancel) is where a button lights
  and takes the press, so a skin that moves it inside `.dentro` moves the click. Only `left` and `top` in dp place
  it. The dialog uses the game's boxes until its first draw.

## move

| Field | Kind |
| --- | --- |
| `moveOpen` | bool |
| `moveWidth` | int |
| `moveHeight` | int |
| `moveRowHeight` | int |
| `moveBarWidth` | int |
| `moveCloseBarTop` | int |
| `moveNameX` | int |
| `moveLevelX` | int |
| `moveZenX` | int |
| `moveMiddle` | int |
| `moveTitle` | string |
| `moveNameColumn` | string |
| `moveLevelColumn` | string |
| `moveZenColumn` | string |
| `moveClose` | string |
| `moveRows` | list of records (name, level, zen, nameKind, levelKind, zenKind, highlighted, highlightY) |

Zones:

- `fila`
- `cerrar`

Notes:

- The /move window: a destination's `nameKind`, `levelKind` and `zenKind` are `permitido`, `denegado` (the hero
  cannot go) or `falta` (this is what is missing); a row with `highlighted` is the one under the mouse, its bar
  at `highlightY`. The colors of the three titles are written in the skin.
- The /move window's zones are `fila` (index one for each destination), where a row lights and takes the press, and
  `cerrar`, the close row. A skin moves a row with `.fila .dentro` and the close row with `.cierre .dentro`; only
  `left` and `top` in dp place them. The window uses the game's boxes until its first draw.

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
| `accountCaretPlace` | int |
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
| `passwordCaretPlace` | int |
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
| `loginMiddle` | int |
| `chosen` | int |
| `chosenFlip` | bool |
| `mostServers` | int |
| `descriptionShown` | bool |
| `anyDescription` | bool |
| `description0` | string |
| `description1` | string |
| `groups` | list of records (frame, state, label, index, column, row) |
| `servers` | list of records (frame, state, label, index, row, loadWidth, nonPvp, name, loadText, load) |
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
| `textNumber` | int |
| `code` | string |
| `okFrame` | int |
| `okState` | string |
| `okLabel` | string |
| `cancelFrame` | int |
| `cancelState` | string |
| `cancelLabel` | string |

`textNumber` is the number in `Text.bmd` of the notice's text, the first of two, for a skin's own words where the game's are empty. season1's document does not read it.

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

## itemTooltip

| Field | Kind |
| --- | --- |
| `source` | string |
| `framed` | bool |
| `left` | int |
| `top` | int |
| `width` | exact float |
| `height` | exact float |
| `anchorX` | int |
| `anchorTop` | int |
| `anchorBottom` | int |
| `lines` | list of records (text, kind, bold, left, top, columns, gap) |

Notes:

The box of a tooltip or of a help, as the game measured and placed it, in reference units of the canvas it is drawn on. `source` says which piece filled it: objeto (an item's, and the sale's warning), reparar (the repair mode's) or mascota (the horse's or the raven's). `framed` says whether the box has its frame and background. `left`, `top`, `width` and `height` are the box's; `anchorX`, `anchorTop` and `anchorBottom` are what it hangs from (its middle and the item's top and bottom), which season1 does not read. Each item of `lines` is a drawn line: its `text`, its `kind`, `bold`, its `left` and `top`, its `columns` as mu-text reads them and its `gap`, the half rows the game left above it (the ones after the last line are only in `height`), which season1 does not read. The kinds, one per color of the original: normal (white), opcion (light blue: options, bonuses, a skill's name, a help's title), falta (red: a requirement not met, no trade, not enough zen, ten million or more), dorado (gold: +7 or more, jewels, quest items, a set's title, a million or more), excelente (green: an excellent item, a hundred thousand or more), aviso (white on dark red: a warning, or a class it is not for), arcangel (magenta: the Archangel's weapons, and a line of the siege potion's), nota (white on dark blue: how to use it), tu-fila (white on ochre: the hero's or the item's row in a table of levels), conjunto (green on blue: the name of a set's piece) and apagado (grey: a set option that is not active).

## skillTooltip

| Field | Kind |
| --- | --- |
| `source` | string |
| `framed` | bool |
| `left` | int |
| `top` | int |
| `width` | exact float |
| `height` | exact float |
| `anchorX` | int |
| `anchorTop` | int |
| `anchorBottom` | int |
| `lines` | list of records (text, kind, bold, left, top, columns, gap) |

Notes:

The box of a tooltip or of a help, as the game measured and placed it, in reference units of the canvas it is drawn on. `source` says which piece filled it: habilidad (a skill's), orden (a raven's order) or estado (a status icon's help). `framed` says whether the box has its frame and background. `left`, `top`, `width` and `height` are the box's; `anchorX`, `anchorTop` and `anchorBottom` are what it hangs from (its middle and the item's top and bottom), which season1 does not read. Each item of `lines` is a drawn line: its `text`, its `kind`, `bold`, its `left` and `top`, its `columns` as mu-text reads them and its `gap`, the half rows the game left above it (the ones after the last line are only in `height`), which season1 does not read. The kinds, one per color of the original: normal (white), opcion (light blue: options, bonuses, a skill's name, a help's title), falta (red: a requirement not met, no trade, not enough zen, ten million or more), dorado (gold: +7 or more, jewels, quest items, a set's title, a million or more), excelente (green: an excellent item, a hundred thousand or more), aviso (white on dark red: a warning, or a class it is not for), arcangel (magenta: the Archangel's weapons, and a line of the siege potion's), nota (white on dark blue: how to use it), tu-fila (white on ochre: the hero's or the item's row in a table of levels), conjunto (green on blue: the name of a set's piece) and apagado (grey: a set option that is not active).

## setTooltip

| Field | Kind |
| --- | --- |
| `source` | string |
| `framed` | bool |
| `left` | int |
| `top` | int |
| `width` | exact float |
| `height` | exact float |
| `anchorX` | int |
| `anchorTop` | int |
| `anchorBottom` | int |
| `lines` | list of records (text, kind, bold, left, top, columns, gap) |

Notes:

The box of a tooltip or of a help, as the game measured and placed it, in reference units of the canvas it is drawn on. `source` says which piece filled it: conjunto (the set window) or cartel (the set's label). `framed` says whether the box has its frame and background. `left`, `top`, `width` and `height` are the box's; `anchorX`, `anchorTop` and `anchorBottom` are what it hangs from (its middle and the item's top and bottom), which season1 does not read. Each item of `lines` is a drawn line: its `text`, its `kind`, `bold`, its `left` and `top`, its `columns` as mu-text reads them and its `gap`, the half rows the game left above it (the ones after the last line are only in `height`), which season1 does not read. The kinds, one per color of the original: normal (white), opcion (light blue: options, bonuses, a skill's name, a help's title), falta (red: a requirement not met, no trade, not enough zen, ten million or more), dorado (gold: +7 or more, jewels, quest items, a set's title, a million or more), excelente (green: an excellent item, a hundred thousand or more), aviso (white on dark red: a warning, or a class it is not for), arcangel (magenta: the Archangel's weapons, and a line of the siege potion's), nota (white on dark blue: how to use it), tu-fila (white on ochre: the hero's or the item's row in a table of levels), conjunto (green on blue: the name of a set's piece) and apagado (grey: a set option that is not active).

## helps

| Field | Kind |
| --- | --- |
| `source` | string |
| `framed` | bool |
| `left` | int |
| `top` | int |
| `width` | exact float |
| `height` | exact float |
| `anchorX` | int |
| `anchorTop` | int |
| `anchorBottom` | int |
| `lines` | list of records (text, kind, bold, left, top, columns, gap) |
| `cells` | list of records (text, kind, bold, left, top, columns, gap) |

Notes:

The box of a tooltip or of a help, as the game measured and placed it, in reference units of the canvas it is drawn on. `source` says which piece filled it: teclas (F1's helps), ayuda-objeto (F1's item help) or retrato (the letter portrait's help). `framed` says whether the box has its frame and background. `left`, `top`, `width` and `height` are the box's; `anchorX`, `anchorTop` and `anchorBottom` are what it hangs from (its middle and the item's top and bottom), which season1 does not read. Each item of `lines` is a drawn line: its `text`, its `kind`, `bold`, its `left` and `top`, its `columns` as mu-text reads them and its `gap`, the half rows the game left above it (the ones after the last line are only in `height`), which season1 does not read. The kinds, one per color of the original: normal (white), opcion (light blue: options, bonuses, a skill's name, a help's title), falta (red: a requirement not met, no trade, not enough zen, ten million or more), dorado (gold: +7 or more, jewels, quest items, a set's title, a million or more), excelente (green: an excellent item, a hundred thousand or more), aviso (white on dark red: a warning, or a class it is not for), arcangel (magenta: the Archangel's weapons, and a line of the siege potion's), nota (white on dark blue: how to use it), tu-fila (white on ochre: the hero's or the item's row in a table of levels), conjunto (green on blue: the name of a set's piece) and apagado (grey: a set option that is not active). `cells` are the item help's columns, drawn after the lines.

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
| `messageCaretPlace` | int |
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
| `whisperCaretPlace` | int |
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

`icons` are the status icons, each at its `left` on row 1: its `atlas` is `habilidad`, `habilidad2`, `comando` or `estado` (Skill.jpg, Skill2.jpg, command.jpg and StatusIcon.jpg), its `cell` is in the atlas's 8 columns and its `slot` (0 to 7) is the index of the zone `icon`, where the hover is asked. A warning's row has a `kind`: `rota`, `casi-rota`, `muy-gastada` or `gastada`. `ink`, `summonInk` and `macroInk` are glColor4f's colours ("r g b a") left by what was drawn before: they tint the icons and texts. `textColor`, `textBackground` and the macro's two are the DC's colours, 0xAABBGGRR in hex digits. The gauges' corners come already kept on the screen. `durabilityLeft` is the right edge of every warning, which comes also without `durabilityShown`: where the first open window or the party's list starts.

## slides

| Field | Kind |
| --- | --- |
| `queues` | list of records (aboveTop, aboveWidth, aboveHeight, aboveColor, belowTop, belowWidth, belowHeight, belowColor, bandTop, bandWidth, bandHeight, bandColor, textShown, text, left, clipLeft, top, font, color, opacity, notice, run, noticeColor) |

Notes:

`queues` are the banner's drawn queues, in order: three black strips (`above`, `below`, `band`, their colour "0 0 0 a") and, with `textShown`, the text at `left`, `top`, clipped at the screen's left by `clipLeft` when it is negative. Its `font` is `normal` or `bold` and its `color` comes with the notice (0xAABBGGRR in hex digits). For a skin's own letters, which `clipLeft` cannot place, the same text is `notice`, whole and without the spaces in front, and `run` is how far it went of its way: 0 as it sets out from the right, 100 with its last letter out at the left. A box at `100 - run` % of the strip, with the text at `-run` % of its own width, comes in and goes out with the game's, whatever its letters measure. `opacity`, 0 to 1, is the queue's fade, and `noticeColor` (#rrggbb, or #rrggbbaa if it is not opaque) the notice's colour without it.

## bubbles

| Field | Kind |
| --- | --- |
| `bubbles` | list of records (boxes: list of records (left, top, width, rows, text, shop, chosen, swapped, textKind, backgroundKind, prefixColumns, prefixKind, clampY)) |
| `places` | list of records (left, top, heldLeft, heldTop, held) |

Notes:

`bubbles` are the bubbles in draw order, each with its one-line `boxes`, and `places` where each bubble goes, in the same order. A place's `left` and `top` are pixels of the projected canvas, a box's are pixels from its bubble's place: moving the element at the place moves the whole bubble. The game holds only each box as it draws it (`mu-text`'s `boxed` and `clamp-y`), so a place may be past an edge: `heldLeft` and `heldTop` are the place with the whole bubble held inside the screen by the same rule and over the Hud's bar, for a plate up to 24 pixels wider than the box at each side and one taller above and below, and `held` tells that it is another place. A box has `width` box columns and `rows` rows. With `shop` it is a shop owner's header or title, in bold, lit with `chosen`: `textKind` and `backgroundKind` name the colours of its name, `prefixKind` of text 1104, with the kinds `cabecera`, `nombre`, `aviso-pk`, `asesino` and `asesino-mayor`. Otherwise `textKind` is `npc`, `heroe`, `heroe-menor`, `comun`, `aviso-pk`, `asesino`, `asesino-mayor`, `linea` or `apagada`; `backgroundKind` is `propio`, `aliado`, `sin-gremio-ambos` (neither has a guild), `rival`, `otro`, `sin-gremio`, `gremio` or `otro-gremio`; `prefixKind` is `propio`, `aliado`, `sin-gremio-ambos`, `rival` or `otro`, and `swapped` exchanges text and background under the mouse. The first `prefixColumns` columns are in the prefix's colour.

## shopSigns

| Field | Kind |
| --- | --- |
| `signs` | list of records (rows: list of records (left, top, width, rows, text, font, kind, chosen)) |
| `places` | list of records (left, top) |
| `ink` | string |
| `mode` | string |

Notes:

`signs` are the signs in draw order, each with its one-line `rows`, and `places` where each sign goes, in the same order. A place's `left` and `top` are pixels of the projected canvas, a row's are pixels from its sign's place: moving the element at the place moves the whole sign. The rows are in the `font` `normal` or `bold`. A row's `kind` is `cabecera`, `nombre`, `linea`, `aviso-pk`, `asesino` or `asesino-mayor`, lit with `chosen`. `ink` is glColor4f's colour ("r g b a") and `mode` the blend (`alpha`, `opaque` or `additive`) left by what was drawn before the signs.

## eventos

| Field | Kind |
| --- | --- |
| `title` | string |
| `rows` | list of records (text, columns, kind, open) |
| `story` | list of strings |
| `type` | string |
| `button` | string |
| `buttonText` | string |
| `texts` | list of strings |
| `counts` | list of records (label, value) |
| `serialTexts` | list of strings |
| `fieldShown` | bool |
| `fieldText` | string |
| `fieldMasked` | bool |
| `fieldMultiline` | bool |
| `fieldFirstColumn` | int |
| `fieldCaretRow` | int |
| `fieldCaretColumn` | int |
| `fieldCaretPlace` | int |
| `fieldSelectionStart` | int |
| `fieldSelectionEnd` | int |
| `fieldBlackUnder` | bool |
| `fieldRowHeight` | int |
| `fieldVisibleLines` | int |
| `fieldMeasureFont` | string |
| `fieldLineCount` | int |
| `confirm` | string |
| `confirmText` | string |
| `result` | string |
| `resultKind` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |

Zones:

- `ventana`
- `cuadro`
- `puente`
- `boton`
- `confirmar`
- `cerrar`
- `objeto`

Notes:

- A row's `kind` is `encima` under the mouse, `cerrada` (Blood Castle's, out of the hero's level) or `normal`.
- A row is `open` if the hero's level is one of its levels, in both windows.
- A row's `columns` are the game's measure of its text, as `mu-text` reads them.
- `ventana` is the window: where the game stands its corner and what it counts as the window's. `cuadro` (0 to 5)
  and `puente` (0 to 6) are the rows the game lights and clicks, Devil Square's and Blood Castle's.
- The chips' `type` is `rena`, `piedra`, `serie`, `muto` or `fondo`; `button` is `normal`, `sin-fichas` or
  `apretado`; `confirm` is `normal`, `encima` or `apretado`; `resultKind` is `claro` or `apagado`.
- `texts` are the type's four, `counts` each count with its label, `field`... `mu-edit`'s attributes.
- The chips' `ventana` is what the game counts as the window's; `boton` (the type's button), `confirmar`,
  `cerrar` and `objeto` (0 and 1, where the 3D items stand, their size their own) are what it clicks and places.

## castillo

| Field | Kind |
| --- | --- |
| `page` | string |
| `mode` | string |
| `title` | string |
| `titleColumns` | string |
| `master` | string |
| `masterColumns` | string |
| `guild` | string |
| `guildColumns` | string |
| `tabs` | list of records (text, columns, kind, open, tall) |
| `lines` | list of records (text, columns, kind, slot) |
| `headers` | list of records (text, left, top) |
| `rows` | list of records (top, kind, color, name, nameLeft, bandLeft, bandWidth, first, firstLeft, second, secondLeft, third, thirdLeft) |
| `listBar` | list of records (boxLeft, boxTop, boxWidth, boxHeight, arrowX, upY, downY, upPressed, downPressed, trackX1, trackX2, trackTop, track, thumbX, thumbWidth, thumbTop, thumbHeight, tipY, fillMode) |
| `pageButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `allowed` | bool |
| `fee` | string |
| `edited` | string |
| `unit` | string |
| `editedLeft` | int |
| `unitLeft` | int |
| `commitButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `plusButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `minusButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `enterButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `closeMode` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `dead` | bool |
| `npcs` | list of records (shown, alive, chosen, statue, mode, full, life, defense, recovery) |
| `cells` | list of records (filled, mark) |
| `arrow0` | string |
| `arrow1` | string |
| `arrow2` | string |
| `arrow3` | string |
| `actButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `lifeButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `defenseButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `recoveryButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `applyButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `moneyButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |
| `craftButton` | list of records (width, height, label, labelLeft, labelTop, kind, over, font) |

Zones:

- `ventana`
- `solapa`
- `solapa-clic`
- `boton`
- `lista`
- `casilla`
- `casilla-clic`
- `cerrar`
- `puerta`
- `puerta-clic`
- `estatua`
- `estatua-clic`
- `plano-clic`
- `flecha`
- `grilla`

Notes:

- `page` is the registration's (`estado`, `inscripcion`, `marcas`, `aviso` or `lista`) or Senior's (`puertas`,
  `estatuas`, `impuestos`, `mezcla`, `sin-permiso` or empty), `mode` the hunting ground's (`administrador`,
  `visitante`, `cerrada` or `simple`).
- A line's `slot` is its place: `aviso`, `aviso-2`, `inicio`, `fin`, `estado`, `proximo`, `proximo-fecha`,
  `restante`, `marcas`, `propias` or `inscriptas` in the registration; `cabeza`, `nota-1` to `nota-3`,
  `casilla`, `precio`, `maximo`, `paso-titulo`, `paso`, `entrada-1`, `entrada-2` or `cerrada-1` to `cerrada-4`
  in the hunting ground. Its `kind` is its color and font: `normal`, `titulo` (bold), `alcanza` or
  `no-alcanza` (the visitor's price, which the hero can pay or not; bold).
- A tab's `kind` is `elegida` or `normal`; a row's is `elegida`, `inscripta` or empty. A button's `kind` is
  `normal`, `encima`, `apretado` or `deshabilitado`.
- `closeMode` is the close button's blend: `opaque`, `alpha` or `alpha-notest`, what the draw before it left.
- `columns` are the game's measure of a text, as `mu-text` reads them. The list's `listBar`, `headers` and
  `rows` are in the canvas's units, from the box of `lista`: the headers 12 units above it, the rows inside.
  The list shows 18 rows whatever the box's height.
- `ventana` is the window; `solapa` (0 to 2) the tabs' art and `solapa-clic` what the game clicks; `boton` the
  buttons by their number: register 0 (`pageButton`), apply 8 (`commitButton`), more 9 (`plusButton`), less 10
  (`minusButton`) and enter 11 (`enterButton`); `lista` the guilds' list; `casilla` the checkbox and
  `casilla-clic` what the game clicks; `cerrar` the close button. The game reads nothing from `solapa` and
  `casilla`; a box a document lacks stays the original's.
- Senior's lines: `titulo`, `vida`, `defensa`, `recuperacion`, `mejora`, `mejora-vida`, `mejora-defensa` and
  `mejora-recuperacion` (a gate's or a statue's); `impuesto-caos`, `impuesto-tienda`, `nota-1` to `nota-3`,
  `explicacion-1` to `explicacion-6`, `dinero` and `retiro-1` to `retiro-3` (the taxes); `sin-permiso`, `nota-1`
  to `nota-3` and `aviso-1` to `aviso-6` (the craft). Their kinds also are `rosa` and `negro`.
- A tab of Senior's also says whether it is `open` (`elegida` or `normal`, by the page: a `prohibida` one may be
  open) and `tall` (`si` or `no`: the fourth follows the third).
- `npcs` are the 6 gates or the 4 statues: `shown`, `alive`, `chosen` and `statue` (`si` or `no`), `mode` the
  art's blend and `full`, `life`, `defense` and `recovery` the bars' widths. `dead` says the chosen one is
  destroyed. `cells` are the craft's 32, as the other grids' (`filled` and `mark`). `arrow0` to `arrow3` are
  `normal` or `apretada`.
- Senior's zones: `ventana`; `solapa` and `solapa-clic` (0 to 3); `puerta` and `puerta-clic` (0 to 5), `estatua`
  and `estatua-clic` (0 to 3) and `plano-clic`, which the game asks before them; `flecha` (0 to 3); `boton` by
  their number: repair or buy 1 (`actButton`), life 2, defense 3, recovery 4, taxes 5 (`applyButton`), money 6 and
  craft 7; `grilla`, the craft's cells, and `cerrar`. The craft's window is `ventana` moved 3 units to the right
  and its grid starts 2 units above `grilla`. The game reads nothing from `solapa`, `puerta` and `estatua`.

## asedio

| Field | Kind |
| --- | --- |
| `mode` | int |
| `title` | string |
| `note0` | string |
| `note1` | string |
| `note2` | string |
| `action` | string |
| `actionOn` | bool |
| `font` | string |
| `textColor` | string |
| `background` | string |
| `blend` | string |
| `closeHelpShown` | bool |
| `closeHelpText` | string |
| `choices` | list of records (text, kind) |
| `gateShown` | bool |
| `gateTitle` | string |
| `gateNote0` | string |
| `gateNote1` | string |
| `gateNote2` | string |
| `opened` | bool |
| `lit` | bool |
| `gateAction` | string |
| `gateHelpShown` | bool |
| `gateHelpText` | string |
| `skillShown` | bool |
| `enough` | bool |
| `iconUv` | string |
| `iconCell` | int |
| `points` | int |
| `cost` | int |
| `up` | string |
| `down` | string |
| `helpShown` | bool |
| `helpText` | string |
| `clockShown` | bool |
| `dot` | bool |
| `clockX` | int |
| `clockY` | int |
| `hours` | int |
| `minutes` | int |
| `firstShown` | bool |
| `first` | string |
| `secondShown` | bool |
| `second` | string |
| `panelShown` | bool |
| `x` | int |
| `y` | int |
| `zoom` | int |
| `panelTint` | string |
| `rowTint` | string |
| `mapMode` | string |
| `mapUv` | string |
| `percent` | int |
| `dotPoints` | string |
| `heroLeft` | int |
| `heroTop` | int |
| `heroTurn` | int |
| `memberPoints` | string |
| `hands` | list of records (left, top, number, art, width, height, uv, tint, digits) |
| `marks` | list of records (left, top, number, art, width, height, uv, tint, digits) |
| `commander` | bool |
| `rows` | list of records (number, chosen, width, height, uv) |
| `menuShown` | bool |
| `menuTop` | int |
| `menuLit0` | bool |
| `menuLit1` | bool |
| `menuLit2` | bool |

Zones:

- `ventana`
- `arma`
- `accion`
- `accion-clic`
- `cerrar`
- `barra`
- `icono`
- `subir`
- `bajar`
- `panel`
- `mapa`
- `zoom`
- `opacidad`
- `opacidad-clic`
- `fila`
- `orden`
- `ayuda`

Notes:

- `mode` is the weapon's (1: three small choices and a big one; 2: two and a big one; other: none, and no
  title). A choice's `kind` is `normal`, `encima` or `elegida`; the big one is the last. `actionOn` says the
  weapon's action can be pressed.
- `font`, `textColor` and `background` are what the weapon's notes, labels and an action that is off are written
  with: the title's, or what an earlier piece left when the mode has no title.
- `blend` is the blend that the weapon's window finds (`alpha`, `opaque` or `additive`): what it draws before
  its first choice, and all of it in a mode without choices, goes out with it.
- `opened` is the gate's door and `lit` says the mouse is on its action.
- `enough` says the hero has the skill's points; `up` and `down` are `normal` or `apretada`, or empty for no
  arrows. `iconUv` is the skill's art in its atlas, as `uv` of `mu-img` takes it, and `iconCell` its cell in an
  atlas of 8 columns that starts at the skill 57, for a skin with its own.
- The clock's `clockX` and `clockY` are where the server's clock stands, and `dot` its blinking colon.
- Zones: the weapon's `ventana`, `arma` (0 to 3, each choice's box, the big one last), `accion`, `accion-clic`
  (what the game clicks) and `cerrar`; the gate's `ventana`, `accion`, `accion-clic` (what lights it and the
  game clicks) and `cerrar`; the skill's `barra` (where the wheel and the arrows count), `icono` (its tooltip
  goes 30 to its right and 65 under its top), `subir`, `bajar` and `ayuda` (where the mouse shows the help). A
  box a document lacks stays the original's.
- The minimap: `x` and `y` are its corner and `mapUv` the map's crop. `dotPoints` (the actors and the hero) and
  `memberPoints` are `mu-dots`' points, a dot's colour the number of its kind: `neutral`, `amigo`, `enemigo`,
  `npc`, `heroe`, `miembro`, `miembro-1`, `miembro-2` and `miembro-sin-color` (white at the panel's alpha).
  The hero's is also at `heroLeft` and `heroTop`, and looks `heroTurn` degrees counterclockwise from the
  map's top, as `mu-img`'s `rotated` turns.
  `panelTint` is white at that alpha and `rowTint` a row's that is not chosen. A mark (and
  the one in the hand, `hands`) has its `art`, empty past the order 7, its `uv`, its `tint` and the size of its
  number's `digits`; a row says whether it is `chosen`, with its highlight's size and `uv`.
- Zones of the minimap: `panel` (over it the mouse is on the interface), `mapa` (moved, not resized: its side
  is the map's scale), `zoom`, `opacidad` (the figure), `opacidad-clic`, `fila` (0 to 6) and `orden` (0 to 2).

## avisos

| Field | Kind |
| --- | --- |
| `countdown` | string |
| `points` | string |
| `title` | string |
| `titleTop` | int |
| `time` | string |
| `timeTop` | int |
| `timeKind` | string |
| `eventTime` | string |
| `center` | int |
| `eventKind` | string |
| `blend` | string |
| `tint` | string |
| `outcomeShown` | bool |
| `background` | string |
| `outcomeTitle` | string |
| `versus` | string |
| `name0` | string |
| `name1` | string |
| `nameLeft0` | int |
| `nameLeft1` | int |
| `score0` | string |
| `score1` | string |
| `verdict` | list of records (text, left, kind) |
| `okLit` | bool |

Zones:

- `aceptar`
- `aceptar-clic`

Notes:

- `countdown` is the event's countdown. `points` is empty without a kill target, and `timeKind` is `poco` under
  five minutes, else `normal`.
- `eventTime` is the event time's text, empty without one, centred on `center`, its shadow one unit right and
  down; `eventKind` is `ultimo` in the last minute, else `normal`.
- `blend` is the blend (`alpha`, `opaque` or `additive`) and `tint` the colour the event time and the outcome's
  frame are drawn in: what the HUD left. `background` is what the outcome's texts have behind them.
- Each line of `verdict` stands at `left` with the `kind` `empate`, `primero` or `segundo`.
- Zones: `aceptar` lights the outcome's button, and `aceptar-clic` is what the game clicks.

## crywolf

| Field | Kind |
| --- | --- |
| `resultsShown` | bool |
| `header0` | string |
| `header1` | string |
| `header2` | string |
| `header3` | string |
| `places` | list of records (top, place, name, className, points) |
| `result` | string |
| `line0` | string |
| `line1` | string |
| `resultButton` | string |
| `noticeShown` | bool |
| `bannerArt` | string |
| `bannerLeft` | exact float |
| `bannerTint` | string |
| `rankLeft` | int |
| `rankArrived` | bool |
| `rankArt` | string |
| `digitArts` | list of strings |
| `rankLetter` | string |
| `experience` | string |
| `defense` | bool |
| `decorationTop` | exact float |
| `altar0` | string |
| `altar1` | string |
| `altar2` | string |
| `altar3` | string |
| `altar4` | string |
| `counted` | bool |
| `monsters` | int |
| `count` | string |
| `bossShown` | bool |
| `boss` | string |
| `bossWidth` | exact float |
| `bossUv` | string |
| `minutes` | int |
| `seconds` | int |
| `alarm` | bool |
| `lightWidth` | exact float |
| `lightUv` | string |
| `tips` | list of strings |
| `contractShown` | bool |
| `question` | bool |
| `firstButton` | string |
| `secondButton` | string |
| `first` | string |
| `second` | string |
| `contractText` | int |
| `firstTop` | int |
| `secondTop` | int |
| `contractTint` | string |
| `contractBlend` | string |
| `contractFont` | string |

Zones:

- `aceptar`
- `no`
- `si`

Notes:

- The art fields (`bannerArt`, `rankArt`, `digitArts`, `altar0` to `altar4`) are paths, empty for nothing.
- For a document that writes with its own letters: `rankLetter` and `experience` are what `rankArt` and `digitArts`
  draw, and `monsters` the number inside `count`.
- `result` is `ganado` or `perdido`; `resultButton`, `firstButton` and `secondButton` are `normal`, `encima` or
  `apretado`. `question` is the contract's: the No (`firstButton`) and the Yes (`secondButton`), or the OK alone
  (`firstButton`).
- `contractText` is the number in `Text.bmd` of the contract's first line, for a skin's own words where the game's
  are empty: 2006 asks, 1952 is its No, 1953 signed, 1956 not with a mount, 2002 an altar that has its contract,
  2003 one with no contracts left, and 2004 and 2008 failed, under level 350 and from it. season1 does not read it.
- `contractTint` and `contractBlend` are the color and the blend (`alpha`, `opaque` or `additive`) that the
  piece before the contract left and it draws with, and `contractFont` the font in the DC.
- Zones: the state's `aceptar` (the results' button); the contract's `no`, `si` and `aceptar`. The game tests
  them without their edges, and a box a document lacks stays the original's.

## damage

| Field | Kind |
| --- | --- |
| `glyphs` | string |

Notes:

- `glyphs` is the list a `<mu-glyphs>` draws: the digits and the words of a miss, in the order they are drawn (a later one is over an earlier one), ten numbers each, separated by spaces.
- The ten are left, top, width and height in screen pixels; the digit, 0 to 9; 1 for the word of a miss instead (and 0 as its digit), else 0; and the color's red, green, blue and alpha, 0 to 1, with the fog on it.
- Where each digit and the word of a miss are in the art is the document's (`rect` and `miss-rect`).
- The game cuts what goes past the world's viewport.

## cursor

| Field | Kind |
| --- | --- |
| `kind` | string |
| `left` | exact float |
| `top` | exact float |
| `width` | exact float |
| `talkFrame` | int |

Notes:

- `kind` is one of `normal`, `apretado`, `no-mover`, `recoger`, `hablar`, `apoyarse`, `sentarse`, `atacar`, `atacar-asedio`, `comandos`, `reparar`, `reparar-girado` or `reparar-derecho`.
- `left` and `top` are the art's top left corner, or its centre with `reparar-girado` and `reparar-derecho`; `width` is the art's: 24 units, less on a screen wider than 4:3.
- `talkFrame` is `hablar`'s frame, 0 to 5.

## mapBanner

| Field | Kind |
| --- | --- |
| `shown` | bool |
| `image` | string |
| `name` | string |
| `opacity` | exact float |
| `left` | exact float |
| `top` | exact float |

Notes:

- `image` is the picture that has the map's name painted, 166 x 90 pixels at (`left`, `top`); `name` is the same
  name as text, for a document that writes it with its own letters. A document draws one of the two.

## worldLabels

| Field | Kind |
| --- | --- |
| `texts` | list of records (text, x, y) |
| `monsterShown` | bool |
| `monsterText` | string |
| `monsterCenter` | int |
| `monsterFont` | string |
| `floorNames` | string |
| `lifeBars` | list of records (left, top, fill) |

Notes:

- `texts` and `lifeBars` are lists: a document reads each item one element below its `data-for`.
- `floorNames` is the list a `<mu-labels>` or a `<mu-names>` draws: a line a name, in the order they are drawn, with its kind, font, left, top and text apart by tabs. Each kind's colors are the rules of the element's child with that `kind`.
- Every place is in reference units of the Projected canvas; `monsterCenter` is drawn on the `hud-top` canvas, 10 units from the screen's top edge.
- `kind` is one of `blanco`, `dorado`, `arcangel`, `excelente`, `nivel-0`, `nivel-bajo`, `nivel-medio`, `nivel-alto` or `conjunto`; `font` and `monsterFont` are `normal` or `bold`.
- A bar's `left` and `top` are its frame's corner; `fill` is the lit width, of the bar's 50.
- A `mu-text` or `mu-labels` with `cache="labels"` keeps its letters apart from the other documents' texts: up to 256 different ones.
