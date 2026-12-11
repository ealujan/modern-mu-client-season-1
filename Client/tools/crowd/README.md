# The crowd scene

A fixed scene to measure what a frame costs: Lorencia, the hero (a level 1 Dark Wizard at the entry cell 133, 127: the character list's class byte is 0, which
`CharacterClassOf` reads as class 0, no second class) and 150 of Lorencia's monsters around it (eight types, one per cell of a square of radius 9 with the hero's cell left
free, each facing another way). It is the scene the GPU skinning work compares against: the client's `--stats` lines
for `--renderer opengl` and `--renderer gpu`, at 1280x720 for 20 s, VSync off and no FPS cap.

It has three parts:

- `CrowdServer.cpp`: a ConnectServer and a GameServer that take the client through the server list, the login, the
  character list and the world entry, and then send the 150 monsters as one C2 13. It links the client's Network,
  Protocol and Crypto code (`Game`), follows the script of `tests/support/FakeServers.cpp` and uses POSIX sockets, so
  it is Linux only. It is built with `-DMURET_CROWD_SERVER=ON` (default OFF).
- `main --auto-login --auto-enter`: the client picks the first server, logs in with `MU_CLIENT_ACCOUNT` and
  `MU_CLIENT_PASSWORD`, and enters the world with the first character 120 steps after the list arrives.
- `crowd_stats.sh <bin> <keys> <out>`: starts Xvfb and `CrowdServer`, runs the client for each renderer and prints its
  `--stats` lines (`FPS`, `dibujo` with the 3D vertices and draws per frame, `GPU` when the backend times it, and
  `etapas`). They are also written to `<out>/stats-opengl.txt` and `<out>/stats-gpu.txt`.

## Run it here

Linux with Xvfb, Mesa's llvmpipe (OpenGL) and lavapipe (Vulkan, for `gpu`):

```
cmake --preset linux-x64-release -DMU_BUILD_TESTS=OFF -DMURET_CROWD_SERVER=ON
cmake --build --preset linux-x64-release --target Main CrowdServer
mkdir keys
python3 -I Client/tools/crowd/derive_server_keys.py Client/assets/Data/Enc1.dat keys/Dec1.dat
python3 -I Client/tools/crowd/derive_server_keys.py Client/assets/Data/Dec2.dat keys/Enc2.dat
Client/tools/crowd/crowd_stats.sh build/linux-x64-release/bin keys crowd-out
```

`main` and `CrowdServer` have to be in the same folder (the first argument). The keys are the server side of the
client's `Enc1.dat` and `Dec2.dat`: the server decrypts with the client's encryption key's inverse and the other way
around. `SIZE`, `STATS_SECONDS`, `DATA` and `FONT_FILE` change the script's defaults, and `RENDERERS` the runs, in
order (`opengl gpu`).

## Run it in CI

`.github/workflows/crowd.yml` runs on every push to a `claude/skin-*` branch and by hand (`workflow_dispatch`). It
builds `Main` and `CrowdServer` in Release twice on the same runner, for the pushed commit and for the commit before GPU
skinning (`BEFORE_COMMIT`, `01a4e4e`, checked out in `before/`), derives the keys and runs `crowd_stats.sh` with
`opengl` before and after, then `gpu` before and after. The step "Frame costs, before and after" prints the stats lines
under a `=== before` or `=== after` line; the same lines and the per-run folders (`crowd-out/before`,
`crowd-out/after`) go in the artifact `crowd-stats`. The runner has no GPU: OpenGL is llvmpipe and SDL GPU's Vulkan is
lavapipe, both on the CPU, so the milliseconds are for comparing two commits on the same runner, not absolute frame
costs.

## The "before" numbers

Before any GPU skinning: commit `917a188` of `claude/skin-crowd`, run `48683900131` of `crowd.yml` (Linux, Release,
llvmpipe and lavapipe, 1280x720, 20 s, VSync off). Each line is the last three stats intervals of the run (the first one
of each run, still loading, is left out). Frame time is `dibujo`, the swap's share in brackets; the 3D figures are per
presented frame.

| Renderer | FPS | Frame time | 3D vertices | 3D vertex bytes | 3D draws | Stages that cost most (ms per frame) |
| --- | --- | --- | --- | --- | --- | --- |
| `opengl` | 26.0 to 26.9 | 36.0 to 37.3 ms (11.4 to 12.0 in the swap) | about 424,000 | about 15.3 MB | 1,514 to 1,548 | world pass 23.4 to 23.9, tail 18.5 to 18.8, characters 3.3 |
| `gpu` | 13.6 to 13.8 | 69.3 to 70.6 ms (57.7 to 58.9 in the swap) | about 423,500 | about 15.2 MB | 1,338 to 1,351 | world pass 7.8, tail 3.5, characters 3.4 |

The vertex count is the same for both: the skinning runs on the CPU in both backends today, which is what the next
tasks move. On `gpu` the swap is where the llvmpipe-lavapipe cost lands, so the stage times are not comparable between
the two rows.

The vertex bytes are derived, not measured: the vertices per frame times `sizeof(Render::ModelVertex)`, 36 bytes (a
`glm::vec3` position, a `glm::vec2` uv and a `Color` of four floats: 12 + 8 + 16), so about 424,000 x 36 = 15.26 MB and
423,500 x 36 = 15.25 MB per frame. The skinning palette's bytes come with the stats of the palette work (Task 3).
