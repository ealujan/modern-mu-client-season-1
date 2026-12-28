# 0039. The version and the serial come from the config

**Status** · Accepted, asked by Emanuel (2026-12-28).

## Context

- **What the original does.** `main.exe` carries its version (`0x6c8284`, `10209`) and its serial (`0x6c828c`,
  `MULORDSVERSAO102`) inside the executable. The GameServer's hello (`F1 00`) must bring the same version, and the login
  (`F1 01`, `0x641bf0`) and the map server's `B1 01` (`0x412bb0`) send both
  ([04 § El flujo de conexión](../../Client/docs/research/04-protocolo.md#el-flujo-de-conexión)).
- **What the server does.** The GameServer reads its own pair from its config, `ClientExeVersion` and `ClientExeSerial`.
  A login with another version or another serial gets the result 6 and the connection closes (`CSPJoinIdPassRequest`,
  `0x416a40`, in the server research).
- **What was missing.** The address of the server was in `muret-client.ini`, and the pair it accepts was in the code: a
  server with another pair needed another build of the client.

## Decision

1. **Two optional keys**, `[Server] Version` and `Serial`. Without them the client sends the original's pair, byte for
   byte as before.
2. **One pair for the whole session** (`Protocol::Session::ClientBuild`): the version the hello must bring, and what the
   login and the `B1 01` carry. The command line gives only the address, so it keeps the config's pair.
3. **The version** is 5 ASCII characters. The dots do not count: `ClientExeVersion` can be copied as the server writes
   it (`1.02.09` is `10209`), and the server drops them too.
4. **The serial** is 1 to 16 ASCII characters, padded with `\0`. The server compares the 16 bytes as text.

## Consequences

- **Gained:** the same executable enters servers with different pairs.
- **Limit:** the keys change only these two values. The packets are still the 1.02 client's, so a server of another
  version may take the login and fail later.
- **Tests:** `ConfigTest.ReadsTheServersVersionAndSerial`, `LoginTest.CarriesTheBuildItIsGiven`,
  `MapServerMoveTest.TheAuthCarriesTheBuildItIsGiven` and
  `ServerSessionTest.TheConfiguredBuildEntersAServerOfThatBuild`. `LoginTest.WritesTheLoginOfMuClient` still fixes the
  original's bytes.
