# Godot lab: Lorencia in Godot and in MuRet's engine

The lab of the [engine upgrade spec](../../docs/superpowers/specs/2026-12-08-engine-upgrade-design.md) (§ The engine,
route E4 "as a lab first"): the same Lorencia walk rendered twice, once by MuRet's own client and once by Godot 4.7,
from the same `Client/assets/Data`, so Emanuel can judge what Godot would give MU by looking. It is not part of the
client and changes nothing in it.

| Video | What draws it | How |
| --- | --- | --- |
| `muret.mp4` | MuRet's `main`, as it is: OpenGL 3.3, 60 FPS pacing, its HUD | The client logs into `GodotMuFakeServer`, enters Lorencia at (133, 127) and walks where `muret_clicks.txt` clicks; ffmpeg records the screen |
| `godot.mp4` | Godot 4.7.2, Forward+ on Vulkan | The project loads what `GodotMuExport` and `mutools` exported and replays the cells the client walked, with MU's game camera; 6 s at the end leave that camera |

## What goes through MuRet's code

- **`export/GodotMuExport.cpp`** links `Game` and reads Lorencia with the client's own readers: `EncTerrain1.map`
  (the two tile layers and their alpha), `TerrainHeight.OZB`, `TerrainLight.OZJ`, `EncTerrain1.obj` (2,870 objects),
  the tile OZJs and the grass OZT, and names each object's model with the client's list (`Assets/LorenciaModelFiles`).
  It writes plain arrays and `lorencia.json`.
- **`mutools gltf export`** (Client/tools/mutools) writes the 109 object models and the Dark Knight (`Player.bmd` with
  the class's own parts, actions 1 and 13) as `.glb`, which Godot loads at run time with `GLTFDocument`.
- **`muret/FakeLorenciaServer.cpp`** links `Game` for the packets, `Network` and `Crypto`: the ConnectServer and
  GameServer script of `Client/tests/support/FakeServers.cpp`, plus the world entry, and it prints every walk the client sends
  (main.exe's `D3`, `A3` on the lab's wire). Those walks become `route.json`, which the Godot video replays at the speed the client
  walked (3.29 cells a second).

The spec pictured a GDExtension. It was not built: cloud sessions cannot fetch `godot-cpp`'s sources, and vcpkg's port
is 4.4 while Godot is at 4.7. Exported files keep MuRet's readers in charge and Godot needs no plugin; a GDExtension that
reads `Data` live is the step after this, if the lab leads anywhere.

## What Godot adds in its video

Sun with soft shadows (8K shadow map), a procedural sky, AgX tone mapping, SSAO, fog to the horizon instead of the
2,000-unit far plane, glow, anisotropic mipmapped tiles, rippled water that reflects the sky, about 8,000 grass tufts
swaying in the wind (MultiMesh), and a lit, flickering flame on each torch model. The terrain keeps MU's two layers and
alpha (`terrain.gdshader`), with the painted light as a tint under the sun. Godot has none of MU's effects, birds, leaves
or interface: those are the "content" the spec says is the cost.

## Run it

Linux with Xvfb, xdotool, ffmpeg and Mesa (llvmpipe and lavapipe are enough), the client built
(`main`, `GodotMuExport`, `GodotMuFakeServer`), `mutools` with its `[gltf]` extra, Godot 4.7.2 and the GameServer's
`Enc2.dat` and `Dec1.dat` (`gameserver/evidence/keyfiles` in the research repo).

```bash
bin=build/linux-x64-release/bin
labs/godot-mu/scripts/export_lorencia.sh $bin /tmp/godot-mu                        # about 30 s
labs/godot-mu/scripts/record_muret.sh $bin <keyfiles> /tmp/godot-mu-videos         # muret.mp4 and route.json
labs/godot-mu/scripts/record_godot.sh <Godot binary> /tmp/godot-mu /tmp/godot-mu-videos/route.json /tmp/godot-mu-videos
```

`record_godot.sh` uses Movie Maker mode: Godot renders every 1/30 s of game time however long a frame takes (about a
second on lavapipe), so the video is smooth on a machine without a GPU. MuRet's video is a screen recording, so its
smoothness is whatever the machine gave (about 30 FPS on llvmpipe at 1280 × 720). Neither number says anything about
speed on real hardware. To look around instead of recording, open the project in Godot's editor and pass the same
`--data` and `--route` after `--` in the run settings.
