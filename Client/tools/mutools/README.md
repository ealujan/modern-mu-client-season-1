# mutools

Read, check and edit MU Online's `.bmd` files byte-exact. A file read and written without changes comes back
identical, and an edited file is read by the client as the tool showed it.

- **For agents:** a CLI that prints JSON, with stable error and exit codes and a JSON description of itself. The
  project skill [`muret-bmd`](../../../.claude/skills/muret-bmd/SKILL.md) teaches it.
- **For people:** the same operations in a console UI (`mutools tui`), and a studio for the 3D models in the browser
  (`mutools web`).

This version reads every `.bmd` of the game: its tables, 29 files in 14 formats ([the list](#the-tables)), and its
1,962 3D models ([what a model holds](#the-models)). The design is in
[`docs/superpowers/specs/2026-11-25-bmd-editor-design.md`](../../../docs/superpowers/specs/2026-11-25-bmd-editor-design.md).

## Install

Python 3.12 or newer.

```bash
python3 -m venv .venv && . .venv/bin/activate
pip install -e "Client/tools/mutools[dev]"
mutools --version
```

`[dev]` brings everything. To use the tool and not change it, `pip install -e Client/tools/mutools` has the commands and
the console UI, `pip install -e "Client/tools/mutools[web]"` adds the studio (NiceGUI: 39 packages, about 89 MB) and
`pip install -e "Client/tools/mutools[gltf]"` the export to Blender (pygltflib and 8 small packages).

## The working copy

`Client/assets/Data` is the reference: a folder with a `.sha256` manifest beside it is never written. Edit a copy:

```bash
mutools workspace init ~/mu/Data            # copies Client/assets/Data (about 370 MB) and checks every file
mutools tui ~/mu/Data
```

Any `Data` folder without a manifest beside it works as a working copy. The client runs it with
`Main --data ~/mu/Data`.

`workspace init` on a working copy that already exists keeps it and says how many files were edited; `--yes` copies
the reference over it, edits included. A write keeps the file as it was before its first write beside it, as
`<name>.orig` (the `.bak` files in the folder are the game's own), and writers take turns on a `.mutools.lock` file in
the folder, so several people and agents can edit the same working copy: the one whose file changed under it writes
nothing and is told so (`STALE_FILE`).

## The tables

The files are in `Data/Local`, except the gates, which are in `Data`. A record's number is the game's own, from 0.

| Format | Files | Records | A record is |
| --- | --- | ---: | --- |
| `text` | `Text.bmd`, `Texttest.bmd`, `TKOU.bmd` | 2,048 | a text of up to 300 bytes |
| `item` | `item.bmd`, `itemtest.bmd`, `n380.bmd` | 8,192 | an item, at `section * 512 + index` |
| `skill` | `skill.bmd`, `Skilltest.bmd` | 256 | a skill |
| `gate` | `Gate.bmd`, `Gatetest.bmd` | 256 | a gate between maps |
| `filter`, `filter_name` | `Filter.bmd`, `FilterName.bmd` | 1,000 | a forbidden word |
| `item_set_type` | `itemsettype.bmd`, `itemsettypetest.bmd` | 8,192 | the sets of the item with that number |
| `item_set_option` | `itemsetoption.bmd`, `itemsetoptiontest.bmd` | 64 | a set: its name and options |
| `credit` | `credit.bmd`, `credittest.bmd` | 400 | a line of the credits |
| `slide` | `slide.bmd`, `slidetest.bmd` | 1 | the whole file: the notices by level |
| `move_requirement` | `movereq.bmd`, `movereqtest.bmd`, `TKOUREQ.bmd` | the file's count | a `/move` destination |
| `monster_skill` | `MonsterSkill.bmd`, `MonsterSkilltest.bmd` | the file's count | a monster type and its skills |
| `dialog` | `Dialog.bmd`, `Dialogtest.bmd` | 200 | an NPC's line and its answers |
| `quest` | `quest.bmd`, `questtest.bmd` | 200 | a quest: name, entries, conditions |

The client reads the first file of each row; the others are other editions, most of them in Korean (cp949) or Chinese
(gb2312).
`mutools formats` lists every file with its encoding and `mutools schema <format>` every field with its type and size.
`Data/Item/item.bmd`, `Data/Item/Itemtest.bmd` and `Data/skill/skill.bmd` are named like a table and are neither a
table nor a model: inside a folder called `Item` or `skill`, a file with the table's name that is smaller than the
table answers `UNKNOWN_FORMAT`.
The client reads the two filters from record 0 up to their first empty record and nothing after it.

## The models

Every other `.bmd` is a 3D model, known by its first bytes (`BMD` and a version) and not by its name: 1,962 files in
`Data/Item`, `Data/player`, `Data/skill`, `Data/NPC`, `Data/Monster` and the `Object` folders. The same commands read
and edit them.

| Part | One pointer | It is |
| --- | --- | --- |
| The version | `/version` | 12 is the K16 cipher, any other is plain; only `build` changes it |
| A mesh | `/meshes/0` | `texture_name`, `vertices`, `normals`, `uvs` and `triangles` |
| An action | `/actions/0` | an animation: its number of `keys` and its `lock` |
| A bone | `/bones/3` | `name`, `parent` (a bone's number, -1 for a root) and a position and a rotation per key of every action |

An action moves between models as a file of its own, the action file: `mutools action export` writes one, with the
action's `keys` and `lock` and, for each bone, its name, its parent and its position and rotation in each key;
`mutools action import` puts it into any model with the same skeleton (as many bones, the same names and parents),
after its last action or over another one. That is how a new movement is made: export one, change its poses with a
script, and import it as a new action. A new action of `player/Player.bmd` is number 205. To make one in Blender, see
[Blender](#blender).

A texture's name decides three things in the client: the file it opens (`sword02.jpg` opens `sword02.OZJ`, and a name
whose extension starts with `t` an `.OZT`), the mesh's slot on a character (a name that starts with `ski`, `level`,
`hid` or `hair`) and its effect (capitals after the first `_`, as in `hair_R.jpg`). A write that changes any of them,
or names a file the model's folder does not have, says so in `warnings` (`TEXTURE_ROLE_CHANGED`, `TEXTURE_ELSEWHERE`,
`TEXTURE_NOT_FOUND`). A number that points outside its list is `OUT_OF_RANGE`, and a bone that hangs from a later one
is `PARENT_AFTER_CHILD`. The skill has the rules in full.

## Commands

| Command | What it does |
| --- | --- |
| `mutools` or `mutools --help` | Describes every command as JSON: parameters, an example, the output's JSON Schema, exit and error codes |
| `mutools --brief` | One paragraph on how to use the tool |
| `mutools formats` | The formats this version reads and their files |
| `mutools schema <format>` | The fields of a format |
| `mutools workspace init <dest>` | Copy the reference `Data` folder and check it |
| `mutools info <file>` | Format, encoding, cipher, a table's records or a model's parts, findings |
| `mutools find <file> <query>` | Texts that contain the query (`--regex`, `--field`, `--limit`, `--offset`, `--fields`) |
| `mutools get <file> <pointer>` | One value, or a page of a list (`--limit`, `--offset`) |
| `mutools set <file> <pointer> <value>` | One edit |
| `mutools apply <file> <patch>` | Several edits, all or none (JSON Patch `test` and `replace`) |
| `mutools validate <file or folder>` | Findings (`--ndjson`) |
| `mutools diff <a> <b>` | Differences between two files, or a file and a JSON view (`--limit`, `--offset`) |
| `mutools dump <file> --output <json>` | The whole file as JSON |
| `mutools build <json> --output <file>` | The reverse: a table to its own file name, a model to any `.bmd` name |
| `mutools action export <model> <N> --output <json>` | One action of a model, as an action file |
| `mutools action import <model> <json> [--at N]` | An action file into a model with the same skeleton, after its last action or over action N |
| `mutools action remove <model> <N> [--yes]` | Take an action out; any but the last needs `--yes` |
| `mutools gltf export <model> --output <glb> [--part <model>]... [--action N]...` | The model for Blender: its skeleton, its actions as animations and its meshes |
| `mutools gltf import <model> <glb> [--animation <name or N>] [--at N]` | An animation of a `.glb` from Blender into a model with the same skeleton, as a new action or over action N |
| `mutools emote add <data> <N> --trigger <word>... [--elf-action N] [--keys-per-step K] [--once] [--replace]` | A new emote in `Data/MuRet/Emotes.txt`: action N of `player/Player.bmd`, played when the chat has a trigger |
| `mutools emote list <data>` | The new emotes, with a warning for each trigger one of the original's takes |
| `mutools emote remove <data> <N>` | Take action N's emote out; the action stays in `Player.bmd` |
| `mutools text export-pot <Text.bmd> [<Dialog.bmd>] [<slide.bmd>] [<quest.bmd>] [--literals] --out <file.pot>` | Their texts as one gettext template ([translations](#translations)) |
| `mutools text make-po <file.pot> <json> --language <es\|en> --out <file.po>` | A language's `.po` from `{"<msgctxt>": "text"}` |
| `mutools text check-po <file.po> [--pot <file.pot>]` | The rules of `make-po` over a finished `.po` |
| `mutools skin export-pot <skin> --out <file.pot>` | The words of a skin's documents as a gettext template ([a skin's words](#a-skins-words)) |
| `mutools skin check <skin>` | A skin's words against its translations |
| `mutools roundtrip <folder>` | Decode and encode every file and report any that changes |
| `mutools tui [<folder or file>]` | The console UI |
| `mutools web [<folder or model>] [--port N] [--no-browser] [--edit]` | The studio of models, in the browser; `--edit` lets it change a working copy's actions |

`set`, `apply`, `build`, `dump`, the `action` and `gltf` commands, `emote add` and `remove`, `text export-pot` and
`make-po`, `skin export-pot` and `workspace init` take `--dry-run`. `--human` anywhere prints tables instead of JSON.
Every list pages the same way: 50 items by default, with `total` and `next_offset` (`null` on the last page).

Output is one JSON object on stdout, `{"ok": true, "schema": 1, "command", "data", "warnings"}`. An error is one JSON
object on stderr, `{"ok": false, "schema": 1, "error": {"code", "message", "suggestion", "input", "pointer"}}`.

| Exit code | Meaning |
| ---: | --- |
| 0 | Done |
| 1 | Done, with findings (`validate`) or differences (`diff`, `roundtrip`) |
| 2 | Bad usage, or a value that does not fit its field |
| 20 | A file, format or pointer that does not exist |
| 30 | A precondition failed: read-only reference, corrupt file, file changed since it was read, a `test` that did not hold |
| 70 | A bug in the tool (`INTERNAL_ERROR`): report the command |

Use JSON Pointers (RFC 6901) in `get`, `set`, and `apply`. `/texts/500` addresses text 500, `/records/1/mana` the
mana of skill 1, `/records/53/answers/0` the first answer of dialog 53 and `/meshes/0/texture_name` the texture of a
model's first mesh. On `set`, a value for a text is taken as written and any other value is JSON (`45`, `2.5`,
`{"hex": "00"}`).

`get` shows the value at the pointer and the lists directly inside it, `--limit` items of each, and a list of objects
further in as `{"count": n}`: `mutools get <model> '' --limit 3` is a model's header and its first parts, under 1 KB
even for `player/Player.bmd`, whose dump is 9 MB. The `changes` of `diff`, `set`, `apply` and `build` count such
lists the same way, and `set` and `apply` show their first 50 changes with the `total`. A write's `warnings` hold
every finding it caused, wherever it is in the file.

## The JSON view

```json
{
  "format_version": 1,
  "format": "text",
  "encoding": "windows-1252-xp",
  "texts": ["", "Atencao !!! Hack detectado, ...", "..."]
}
```

Every record is there, so an index in `texts` is the text's number in the client. A record its encoding cannot read is
kept as `{"hex": "<600 hex digits>"}`, and so is one with bytes after its first 0, which the client never shows. A text
holds up to 300 bytes in the file's encoding. `format_version`, `format` and `encoding` describe the file and are not
edited.

Every other table is a list of `records`, each an object with the names the research gives its fields:

```json
{
  "format_version": 1,
  "format": "dialog",
  "encoding": "windows-1252-xp",
  "records": [
    {
      "text": {"text": "Aew! Precisa de alguma coisa?", "tail": "643f"},
      "answer_count": 0,
      "next": [-1, 0, 0, 0, 0, 0, 0, 0, 0, 0],
      "actions": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
      "answers": ["", "", "", "", "", "", "", "", "", ""]
    }
  ],
  "trailing": ""
}
```

- **A text field has three shapes.** A string is the usual one. `{"text": "...", "tail": "<hex>"}` is a text with
  leftover bytes after the 0 that ends it, which the client never shows: the tool keeps them, and writing a plain
  string clears them. `{"hex": "..."}` is a text the file's encoding cannot read, or one with no 0 to end it.
- **A text field holds one byte less than its size**, for the 0 that ends it: a 32-byte name holds 31.
- **Numbers are JSON numbers.** One outside its field is refused (`INVALID_VALUE`); one the field holds and the
  client does not handle, such as an `answer_count` over 10, is written and reported as `OUT_OF_RANGE`.
- **Lists have a fixed length**, and a group of fields is a nested object: `/records/0/entries/0/dialogs/3` in a
  quest. The bytes the research has not named yet are `raw_0xNN` fields, kept as `{"hex": "..."}`.
- **A table with a checksum** (items, skills, filters, item sets) also has `records_sha256` and `stored_checksum`:
  keep them when editing a dump. An unchanged table keeps its stored checksum, even a wrong one, and a changed one
  gets a new one. `trailing` is what the file has after its records, kept as it is.
- **A counted table** (move requirements, monster skills) starts with its number of records, so `build` takes a
  list of any length and writes the count.

A model's view follows the file. This is its shape, with each list cut to one item:

```json
{
  "format_version": 1,
  "format": "model",
  "encoding": "cp949",
  "version": 10,
  "name": "Data2\\Item\\Sword\\Sword02.smd",
  "meshes": [
    {
      "texture": 0,
      "texture_name": "sword02.jpg",
      "vertices": [{"bone": 0, "position": [-1.417384, -1.0287832, -10.2511]}],
      "normals": [{"bone": 0, "normal": [0.0, 4.3312576e-07, -1.0], "vertex": 0}],
      "uvs": [[0.9868, 0.45740002]],
      "triangles": [
        {"polygon": 3, "vertices": [0, 1, 2, -12851], "normals": [0, 0, 0, -12851], "uvs": [0, 1, 2, -12851],
         "raw_0x01": {"hex": "cd"}, "raw_0x1a": {"hex": "cdcd..."}}
      ]
    }
  ],
  "actions": [{"keys": 1, "lock": 0}],
  "bones": [
    {"name": "Box01", "parent": -1,
     "actions": [{"positions": [[0.049219, 0.0, -0.078563]], "rotations": [[1.570796, 0.811578, 0.0]]}]},
    {"dummy": 1}
  ],
  "trailing": ""
}
```

- **Counts are the lengths of the lists.** An action with `lock` 0 has no `positions`, and every bone has one entry
  per action, each with that action's `keys` positions and rotations: a view where they disagree is refused
  (`INVALID_VALUE`). A bone that is only a place is `{"dummy": 1}`.
- **A float is the shortest number that reads back to the same 4 bytes** (`0.1`), and one that is not a number is
  `{"f32": "<8 hex digits>"}`.
- **`raw_0x...` are bytes the client does not use**, shown only when they are not zero: a triangle carries 38 of them
  that the exporter left. Names are texts in cp949 with the three shapes above; the model's own `name` is the path
  its exporter read, which the client ignores.
- **`dump` writes a list or an object on one line when it fits in 120 columns**, so a vertex or a gate takes one
  line. `build` reads any layout.
- **To decrypt or encrypt a model**, `dump` it, change `version` (10 is plain, 12 is K16) and `build` it over itself.

## Translations

`Client/assets/Interface/lang/game.pot` holds the texts of `Local/Text.bmd`, `Local/Dialog.bmd`, `Local/slide.bmd`,
`Local/quest.bmd` and the client's own Korean texts (`Client/src/game/Tables/Literals.h`) as one gettext template. The `msgctxt` is the place where the client looks a text up, with every number from 0:

| `msgctxt` | It is | In the table |
| --- | --- | --- |
| `text:<n>` | a text | `Text.bmd`, `/texts/<n>` |
| `dialog:<n>` | what an NPC says | `Dialog.bmd`, `/records/<n>/text` |
| `dialog:<n>:answer:<k>` | one of the player's answers | `Dialog.bmd`, `/records/<n>/answers/<k>` |
| `slide:<group>:<k>` | a banner that crosses the screen, by group of levels | `slide.bmd`, `/records/0/groups/<group>/texts/<k>` |
| `quest:<n>` | a quest's name | `quest.bmd`, `/records/<n>/name` |
| `literal:<name>` | a Korean text of the client's code (`--literals`) | no table |

Only what the client shows has an entry: no empty text, and no answer or banner from the record's `answer_count` or the
group's `count` on. The `msgid` is the whole text in UTF-8, up to its first 0, with `c-format` where it has printf
marks. Text 800, an error of GameGuard with a person's e-mail address, has none. The file has no date, so the same
tables give the same bytes. A dialog's box has 7 rows of 37 letters, and an answer one row with its number: 34 letters
at most.

A text's two characters `\n` and a real line end stay different (`\\n` and `\n` in the file). A write leaves a lock
file in its folder, so make the files elsewhere and copy them; a test compares the committed template with a fresh
export:

```bash
LOCAL=Client/assets/Data/Local
mutools text export-pot $LOCAL/Text.bmd $LOCAL/Dialog.bmd $LOCAL/slide.bmd $LOCAL/quest.bmd \
  --literals --out /tmp/game.pot
mutools text make-po /tmp/game.pot en.json --language en --out /tmp/en.po
cp /tmp/game.pot /tmp/en.po Client/assets/Interface/lang/
mutools text check-po Client/assets/Interface/lang/en.po --pot Client/assets/Interface/lang/game.pot
```

A translation keeps its text's printf marks, the same ones in the same order, and its number of `\n`. Two marks are the
same when `sprintf` takes the same argument for both: flags, widths and precisions may change (`%02d` and `%d`), and
`% d` and `% s`, which many of the original's texts have by mistake, are `%d` and `%s`. `% ` before any other letter is
a loose percent (`150% attack`), which findings show as `%?`: where the msgid has a conversion the text goes through
`sprintf`, so the translation has it in the same place among the marks; where it has none, loose percents do not count,
and a `%%` may stand for one: the client gives some of those texts to `sprintf` too (the items' options), which leaves a
loose percent out.
The client's `I18n::Catalog` drops a translation by the same rule. `make-po` refuses the whole file (`INVALID_VALUE`, or
`POINTER_NOT_FOUND` for a `msgctxt` with no entry) and names each text. `check-po` reports `PO_PRINTF_MISMATCH`,
`PO_NEWLINE_MISMATCH`, `PO_BAD_CONTEXT`, `PO_DUPLICATE` and, with `--pot`, `PO_NOT_IN_TEMPLATE`, and exits 1. An empty
translation is not an error: both commands count it in `missing`, and `check-po` counts a `fuzzy` entry there too, as
the client does not use it.

## A skin's words

An interface skin writes its own words in English in its `.rml`, inside `tr('...')`, and their translations in
`lang/<language>.po` ([the skins' guide](../../assets/Interface/README.md)):

```bash
mutools skin export-pot Client/assets/Interface/skins/ejemplo --out /tmp/ejemplo.pot
mutools skin check Client/assets/Interface/skins/ejemplo
```

`export-pot` writes each word once, in alphabetical order, with the `<file>:<line>` of every place, no `msgctxt` and no
date. Only a literal in `tr`'s first argument is a word: `tr(item.name)` exports nothing. `check` reads every language
that the skin or the `season1` beside it has, and exits 1 with findings, each with its file and line:

| Finding | What it means |
| --- | --- |
| `BARE_WORD` | Letters that the document shows outside `tr`: in a text, in `text="..."`, or in a literal of a `{{...}}` or a `data-attr-text`. A literal compared with `==` or `!=` is not shown, and one capital letter alone is a key's name. `Macro Time`, `vs`, `AG`, `FPS` and a number with `FPS` are allowed: they stay in English in every language |
| `MISSING_TRANSLATION` | A word that neither the skin's `.po` nor `season1`'s translates; an empty `msgstr` does not count as one |
| `UNUSED_TRANSLATION` | A warning: an entry of the skin's `.po` that no document uses |
| `MARK_MISMATCH` | A translation without the same `{0}` to `{9}`, in any order, or the same percents as its word |

## The console UI

`mutools tui ~/mu/Data` opens the folder: the `.bmd` files on the left (`≡` a text table, `▤` a record table, `△` a
model, dimmed what this version does not read), the open file on the right, and the editor below. A record table also
shows the fields of the selected record between the two. A model shows a tree of its parts instead of rows: its
meshes with their texture and sizes, its actions, and its bones, each under its parent, with the selected part's
fields below.

| Key | Action |
| --- | --- |
| `/` | Search every text of the rows (tables only) |
| `f` | Filter the rows: all, used, changed, with findings (tables only) |
| `enter` | On a text, edit it. On a record or a model's part, go to its fields, and on a field, edit it; on a group of a model's tree, fold it. `enter` again keeps the edit, `escape` drops it and goes back one step. The editor counts the bytes and warns (`⚠`) of a value the client would misread |
| `ctrl+z`, `ctrl+y` | Undo, redo |
| `ctrl+s` | Show the changes and their warnings, and write them after `y` |
| `d` | Show the unsaved changes |
| `r` | Read the file again and keep the unsaved edits, after someone else wrote it |
| `t` | Switch between the dark and the light theme |
| `ctrl+p` | Every action, by name |
| `q` | Quit |

The editor takes a text as written and a number as a number. A field kept as `{"hex": "..."}` is not edited
there: use `mutools set`. In a model the UI edits the names, a mesh's `texture` and a bone's `parent`; the counts beside
them are shown, and geometry and keys are edited with `mutools set`, `mutools apply` or a dump. A file inside the
reference folder opens read-only: it can be searched, not edited.

## The studio

`mutools web ~/mu/Data` serves a page from this machine and opens it in the browser: the studio. It needs the `web`
extra. A model instead of a folder opens its folder with that model chosen.

- **The library**, on the left, shows one folder at a time as plates with a picture of each model, eight to a page,
  with the pages above them; the chosen model opens on its page. `Folders` opens the index of folders with their
  counts; the search finds a model by name in every folder and starts on its first page.
- **The vitrine**, in the middle, holds the chosen model: it turns, moves and zooms with the mouse, and its glow takes
  the color of the model's textures. Above it are the views (`Textured`, `Lit`, `Wire`) and the switches: `Bones`
  draws the skeleton, `Additive` draws the model as light on black, for the effects, and a piece of a character (a
  helm, an armor, pants, gloves, boots) has `On Player.bmd's skeleton`, which moves it with the 205 actions of the
  `Player.bmd` of its folder. The two round buttons frame the model and save a picture of it.
- **The actions**, below, are laid end to end, each as wide as it lasts. They play at the client's own speed when the
  client gives one (the player, every `Monster/MonsterNN.bmd`, the NPCs), at half or double that speed, or at 8 keys
  a second when the client's speed is not known, and the line under the ruler says which. Actions the client plays
  once, like a monster's `Die`, stop on their last key.
- **The inspector**, on the right, lists the meshes with their texture and triangles; a mesh chosen there is tinted in
  the vitrine, and its card says where its texture is or why it is not shown, and how many of its triangles are not
  drawn. `Model` has the parts tree with each part's facts and fields; `Findings` has the checks' findings, and one
  chosen leads to its part. A chosen bone is marked on the skeleton.
- **`Ctrl K`** finds a model or runs a command; `Space` plays and pauses; `F` frames the model. The address keeps the
  model and the action, so a link opens the same view.

It draws only when something changes: a still model costs no frames, an action plays at 30 frames a second at most,
and the pictures of the library are drawn once by a single hidden renderer and kept by the browser until the file
changes. It is a viewer, not the client's renderer: textures are drawn unlit and on both sides (or lit, in `Lit`),
with none of the client's blend rules per model. Without `--edit` it writes nothing, so it can open the reference
folder as it is (`mutools web Client/assets/Data`), and it reads a model again each time it is opened, so a working
copy is shown as it is on disk.

### Editing actions

`mutools web ~/mu/Data --edit` opens the studio on a working copy and lets it change the model's own actions; on the
reference folder it is `REFERENCE_READ_ONLY`, as every other write there. The header says `Working copy, editing`, and
an `Edit` panel sits under the actions:

- **A bone** is picked in the inspector's list of bones, and a gizmo sits on it in the vitrine. `Turn` turns it in its
  own space and `Move` moves it. A drag pauses the action on the key under the playhead and changes that key only; the
  turn is written as the file's three angles (Rz · Ry · Rx, as the client reads them), rounded to float32, and a move
  as the bone's position. A dummy bone has no pose. A locked action holds its first bone at the x and y of key 0, as
  the client does, so a move of that bone at another key shows only in z.
- **`Copy key`** puts a copy of the key under the playhead after it, and **`Remove key`** takes it out (an action
  keeps at least one). **`Copy action`** adds a copy of the action after the last one and plays it: that is where a
  new movement starts.
- **`Undo`** and **`Redo`** (`Ctrl+Z`, `Ctrl+Shift+Z` or `Ctrl+Y`) walk the edits, and **`Save`** (`Ctrl+S`) writes
  the model with the checks of every other write: it is encoded and read back, a file that changed on disk since it
  was opened is not overwritten, and the first save keeps the file as it was in `<name>.orig`. The edits live in the
  server until they are saved, so a reload keeps them, and a model with edits stays open. `Ctrl+C` on the server
  drops what was not saved.
- A part shown on `Player.bmd`'s skeleton shows the player's actions, which are edited in `Player.bmd` itself.

The server answers only its own pages: a request that carries another site's `Origin` is refused, so a page of
another site open in the same browser cannot edit through it.

The server listens on 127.0.0.1 only, and refuses a request that reaches it under another host name. `--port` picks
the port (8765 by default, `0` for a free one) and `--no-browser` leaves the browser closed: the address is on
stderr. `Ctrl+C` stops it, and then it prints its JSON object like any other command.

## Blender

`mutools gltf export` writes a model as a glTF binary file (`.glb`), which Blender opens with File > Import > glTF 2.0:

- **The skeleton** is an armature with one bone per real bone of the model, named after it; a name that repeats gets
  the bone's number after it, as `Box02 (40)`. Dummy bones are left out. Blender shows the model standing, in MU's own
  numbers: a bone at height 106.9 in the file is at 106.9 in Blender.
- **Every action** is an animation named after its number and the studio's name for it, as `001 Action 1` or
  `003 Attack 1`, and one key is one frame at 24 frames a second, so frame 3 is key 3. `--action N` exports only some.
- **The meshes** stand in the pose of key 0 of action 0, as the studio frames a model, with their textures inside the
  file. `player/Player.bmd` has none of its own: `--part player/ArmorMale01.bmd --part player/HelmMale01.bmd` adds the
  meshes of models that borrow its skeleton. A texture that is not found leaves its mesh white, and `untextured` says
  which.

To make a movement, pose the bones in Blender, keyframe them, and export with File > Export > glTF 2.0 as `glTF Binary
(.glb)`. `mutools gltf import <model> <glb> --animation '001 Action 1'` puts that animation into the model after its
last action, or over action N with `--at N`. It reads one key per frame: the smallest step between the frames the file
holds, at most a frame at 24 frames a second, since Blender leaves out the frames that change nothing. Each bone of the
model needs a joint of its name under the same parent, or the file is for another skeleton (`INVALID_VALUE`); a bone
the animation does not move keeps its pose of the file at every key. Over an action, a key that comes back as it was
keeps its stored numbers, so an action exported and imported over itself leaves the model byte for byte as it was, and
the action keeps its `lock`. Every action of `player/Player.bmd` makes that round trip through Blender 5.3 unchanged.

## Emotes

The original starts 22 animations from what a player says: 95 triggers, texts 270 to 348 and 783 of `Local/Text.bmd`
and 15 strings of `main.exe`. MuRet adds its own in `Data/MuRet/Emotes.txt`, a file the original does not have, which
MuRet's client reads when it starts:

1. Put the movement into `player/Player.bmd` after its 205 actions, with `mutools gltf import` from Blender or
   `mutools action import` from an action file. The first new one is action 205, and 255 is the last, because the
   client sends an action in one byte.
2. `mutools emote add ~/mu/Data 205 --trigger wave --trigger /wave` gives it a row. When what the player says holds a
   trigger, anywhere and with the same capitals, MuRet's client plays the action at `--keys-per-step` (0.32 by
   default, the original's emotes' speed) in a loop, or once with `--once`, and sends it to the server in `C1 18` as
   the original's emotes are sent. An elf plays `--elf-action` instead, the same action by default.
3. `mutools emote list ~/mu/Data` shows the rows, and `mutools emote remove ~/mu/Data 205` takes one out.

The chat tries the original's triggers first, so a trigger that holds one of them starts the original's emote
instead: `Thanks` holds `T`, text 279 of the Spanish `Text.bmd`. `emote add` and `emote list` warn of each one with
`TRIGGER_TAKEN` and write the row all the same.

The file is text. Its first line is `MuRet emotes 1`, and each row after it has tab-separated columns: the action, the
elf's action, the keys per step, `loop` or `once`, and one or more triggers, in Windows-1252 as the chat sends them
(`windows-1252-xp`, every byte 80..9F read as Windows XP reads it; `--encoding cp1252` for Python's). The client reads
one of at most 64 KiB, and a row it cannot read stops it at start-up, with the line's number in its log. Whether GS 1.02
passes action 205 on to the players around, and what the original client does with it, is still to be checked in the VM.

## Development

```bash
cd Client/tools/mutools
ruff check . && ruff format --check . && mypy src tests && pytest
```

The layers are `core` (formats, documents, checks; standard library only), `app` (use cases) and `adapters` (file
system, CLI, console UI, studio, glTF); `tests/test_layers.py` keeps them apart, keeps NiceGUI inside
`adapters/web` and pygltflib inside `adapters/gltf/writer.py`. The snapshot tests compare the console UI against `tests/adapters/tui/__snapshots__/`; after a change
that is meant to be seen, look at `snapshot_report.html` and run `pytest --snapshot-update`.

The studio's page is tested without a browser, through NiceGUI's test user. Its JavaScript (the Vue components in
`adapters/web/*.js` and the modules in `adapters/web/studio/`) runs only in a browser, so the tests marked `browser`
drive a headless Chromium with Playwright, and `pytest` alone leaves them out:

```bash
python -m playwright install chromium     # once
pytest -m browser
```

`MUTOOLS_CHROMIUM=/path/to/chromium` makes them use a Chromium that is already installed.

The tests marked `blender` run Blender's own glTF importer and exporter on a file `mutools gltf export` wrote, and
import the result back. They need Blender as a Python module, which runs on Python 3.13 and weighs about 1 GB, so CI
leaves them out:

```bash
pip install bpy==5.3.0    # in a Python 3.13 environment, with mutools[dev]
pytest -m blender
```

pygltflib writes the `.glb`. It reads one too, but it took 16 s on Blender's export of `player/Player.bmd` (it turns
130,000 objects into dataclasses), so `adapters/gltf/reader.py` reads the file with the standard library, in 0.3 s.

`adapters/web/studio/vendor/three/TransformControls.js` is three 0.187.0's, byte for byte, with three's MIT license
beside it; `tests/adapters/web/test_vendored.py` pins both. It is the one piece of three.js not inside NiceGUI's
wheel.

## Stages

Stages 1 to 9 are done, and stage 10 is this version.

1. Design and skills.
2. Texts end to end.
3. Every table: items, skills, gates, filters, item sets, credits, the slide, move requirements, monster skills,
   dialogs and quests.
4. Models, with the K16 cipher.
5. The web viewer of models.
6. The studio: the library with pictures, the vitrine, the actions at the client's speed, and a page that draws
   only when something changes.
7. Actions as files: `mutools action export`, `import` and `remove`, the base of the action editor.
8. Editing actions in the studio: `mutools web --edit`, a gizmo on a bone, keys and actions copied and removed, undo
   and save.
9. The Blender bridge: `mutools gltf export` and `import`.
10. New emotes: `mutools emote add`, `list` and `remove`, and MuRet's client plays them.
