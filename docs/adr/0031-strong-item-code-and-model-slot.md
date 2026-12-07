# 0031. Item codes and model slots as types of their own

**Status** · Accepted on 2026-12-07: Emanuel chose the opaque enum, as `Maps::MapId`, on a decision card ("Enum opaco,
como MapId"). That choice replaces the form of his yes of 2026-12-04 ("Sí, al final, con ADR", strong types over
`Core::Id` with an `int16` representation) and, for these two spaces, the types review's A5 ("no single strong
`ItemType`"). It closes the last open decision of the
[item abstraction analysis](../superpowers/plans/2026-11-23-item-vocabulary.md#decisions-for-emanuel) and the type
match that Task 9 of the [named values plan](../superpowers/plans/2026-11-23-named-values.md#task-9-the-sweeps-ar6-and-the-end-of-the-baseline-ar7)
left.

## Context

An item has two numbers, and before this ADR both were plain integers:

- **The item code** is the `Item.bmd` row: `group * 512 + index`, `0` to `0x1fff`. The in-memory item stores it as an
  unsigned word, `0xffff` when the slot is empty (`ItemState::id`).
- **The model slot** is the row of the model table: `0x212` plus the code for an item (`0x60ff50`), the slots past
  `0x2212` that the item loader also fills, and every other model (the player's skeleton `0x20a`, monsters, NPCs, the
  world's objects).

Measured at `main` `fc259d40`:

- `Tables/ItemCode.h` names the codes and the item models as `std::int16_t`, `Assets/ModelIds.h` and
  `Tables/PlayerModels.h` the other models as `std::uint16_t`, and the engine asks its model library by
  `Models::ModelId`, a `Core::Id<ModelIdTag, std::uint16_t>`. Nothing keeps a code from being compared with a model:
  `0x1c15` is the Rena's code and the Horn of Dinorant's model.
- The game switches on them: 249 `case` labels name a model and 60 a code, in 11 files. It compares them by range
  (`IsCodeIn`, `IsBowModel`, a scepter range in `MonsterDrawing.cpp`) and does arithmetic on them (`group * 512 +
  index`, `model - 0x212` to read the `Item.bmd` row, a model plus the item's level).
- The same number is read two ways. A stored id is read signed (`MOVSX`, 41 `static_cast<std::int16_t>` of an `id`)
  or unsigned (`MOVZX`), and a model field is an `int16` in one struct (`WorldObject` `+0x2`) and a `uint16` in
  another (`ActorState` `+2`, `HelperTable` `+2`). The original extends the word into a 32-bit register and compares
  there. The types review refused a single `ItemType` because a class would have to choose one of the two readings
  (A5).
- [CODING_RULES §7](../CODING_RULES.md#types-and-aliases-2026-11-23), rule 5: an open space that is only compared for
  equality is a `Core::Id`, which has `==` alone; an open id that is switched on is a scoped enum without enumerators
  (`MapId`, the opcodes).

## Decision

1. **Two opaque scoped enums in `game/Tables`:** `enum class ItemCode : std::int32_t {}` in `Tables/ItemCode.h`, and
   `enum class ModelSlot : std::int32_t {}` in `Tables/ModelSlot.h` for every model slot, the items' and the others'.
   A range compare reads as before, and a code and a model do not compare with each other or with an integer. A
   switch goes on `Number(x)` with `case Number(Name):`, as the opcodes do with `ByteOf`: MSVC rejects every case of a
   switch on an enum without enumerators (C4063).
2. **`std::int32_t`, the register the original compares in.** Both readings fit, so the type does not pick one: the
   site picks it where it reads the stored word, as it did. `ModelSlot{object.type}` and `ItemCode{item.id}` extend the
   field as the integral promotion of the old comparison did: an `int16` with its sign, a `uint16` with zeros. A signed
   read of a stored unsigned word is `SignedItemCode(id)` or `SignedModelSlot(word)`, the `MOVSX`. A value of a wider
   or unsigned 32-bit type is not braced into one (it would not fit): that site keeps its comparison in its type,
   against `Number(constant)`. The empty slot has a name in each reading: `NoItem` and `NoModel` are `0xffff`,
   `SignedNoItem` and `SignedNoModel` are `-1`.
3. **Out of the type only by name.** `Number(code)` and `Number(slot)` give the integer, as `Maps::Number` does, where
   the original does arithmetic. `Word(x)` and `SignedWord(x)` give the stored word back, its low 16 bits, where a
   site stores a value into a field or hands it to an interface that keeps words. `Tables::ModelIdOf(slot)` gives the
   engine's `Models::ModelId`, the low word the callers cast to before. The engine keeps its `Models::ModelId`: it is
   the key of its library, and the engine names no game id.
4. **From one space to the other only by name.** `ModelOf(code)` adds `0x212` (`0x60ff50`) in 32 bits, so a signed
   `-1` gives `0x211` as the original's `ADD` does, and `ItemCodeOfModel(slot)` takes it away, for the sites that read
   the `Item.bmd` row of a model they hold. `ItemCodeOf(group, index)` builds a code; the group bounds, the predicates
   (`IsCodeIn`, `IsModelIn`) and `InClosedRange(code, first, last)`, the one home of the tooltips' range compares,
   take and return the types. `FirstItemModel` and `ItemModel(group, index)` stay integer words: they are the base the
   loader and the stored equipment count from.
5. **Stored state and layouts keep their integers.** Fields (`ItemState::id`, `WorldObject::type`, `ActorState::type`)
   keep the width and the sign the port reproduces (rule 6), and packet and file layouts keep theirs (A7). So do the
   interfaces that hold a stored word (`ModelTable::SkeletonOf`, `RecordAnimation`, `CreateTheHelper`, the pose and
   cloth callbacks, the body part bases of `CharacterAppearance`, `Assets::FirstMonsterModel`): the caller passes
   `Word(slot)`. The types are for the named constants, the functions of `ItemCode.h` and `ModelSlot.h`, and the locals,
   parameters and public functions that hold one space and nothing else: `ConstructActor`, `CreateActor`,
   `CreateHelper`, `ItemNameOf`, `MissingQuestItems`, `FindInventoryItem`, `IsAnEventTicket`, `PetBasePrice`, the
   fauna predicates and the glow colors by model take the type.
6. **What stays an integer:** the effect, particle and joint `type` and `subtype` (A3, even where an effect's type is
   a model number, as `0x117`), the sound, skill and text spaces (their own rows of the named values plan), and the
   model ids a table row of the research keeps as data (`MonsterKindTable.cpp`).
7. **One home per slot.** The riders' helpers that five files numbered on their own (`0xc6`, `0x110`, `0x14a` to
   `0x14c`) are `Rider01Model`, `Rider02Model` and the three Fenrir slots of `Assets/ModelIds.h`.
8. **The check finds them by type.** `named-values.tsv`'s `item-code` and `model` rows match `ItemCode` and
   `ModelSlot` by type, and keep their name patterns for a definition written with a plain integer, so a new literal
   of either space is found by its type or by its name. `item-model` keeps its name pattern: an item's model is a
   `ModelSlot`, and the name is what tells it from the other models.

## Consequences

- **Gained.** A code cannot be passed where a model is expected, nor compared with one; `0x1c15` has one meaning per
  type. A switch keeps its named `case` labels. The check sees every typed definition whatever its name.
- **Paid.** A read of an integer field is wrapped (`ModelSlot{object.type}`), a store goes through `Word`, arithmetic
  through `Number`, and the call into the engine through `ModelIdOf`. A function that holds the value several times names it once, typed.
- **The same behavior.** No value changes: every conversion is the extension the old comparison already did, and no
  site moves a cast. `ItemCodeTest` fixes the two readings (`SignedItemCode(0xffff)` is `ItemCode{-1}`,
  `ItemCode{std::uint16_t{0xffff}}` is `ItemCode{65535}`), the bridges over every group and index, and, by
  `static_assert`, that a code and a model neither convert nor compare. The behavior golden does not change.
