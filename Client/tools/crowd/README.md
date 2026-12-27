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

`CrowdServer <keys> <port> --floor-items <n>` also drops `n` items on the floor around the hero (zen piles of
different amounts, jewels and swords), to measure the names that Alt shows: hold Alt in the client once it is in the
world.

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

## Before and after GPU skinning

Both in one run, on one runner (ruling R6: runner speed varies between runs; run `48683900131` above gave 26 FPS on
`opengl` for the code that gives 22 here). Run `48724175694` of `crowd.yml` built commit `01a4e4e` (before: the crowd
tools, no GPU skinning) and commit `e8c55ad` of `claude/skin-cpu-skip` (after: every task of the GPU skinning plan,
with the CPU skinning only what reads it) and ran `opengl` before and after, then `gpu` before and after, on 4 CPUs of
an AMD EPYC 7763 (Linux, Release, 1280x720, 20 s, VSync off). Each cell is the last three stats intervals of its run,
per presented frame; the stage times are ms per frame.

| | `opengl` before | `opengl` after | `gpu` before | `gpu` after |
| --- | --- | --- | --- | --- |
| FPS | 22.3 to 22.7 | 22.0 to 22.5 | 8.25 to 8.29 | 8.23 to 8.58 |
| Frame time (`dibujo`; in the swap) | 42.4 to 43.1 ms (14.0 to 14.9) | 42.9 to 43.7 ms (12.4 to 12.9) | 115.8 to 116.5 ms (104.7 to 105.1) | 112.2 to 116.7 ms (102.4 to 107.5) |
| 3D vertices | 424,394 to 424,482 | 222,508 to 223,495 | 424,133 to 424,841 | 222,559 to 223,089 |
| 3D vertex bytes (vertices x 36) | 15.28 MB | 8.01 to 8.05 MB | 15.27 to 15.29 MB | 8.01 to 8.03 MB |
| 3D draws | 1,516 to 1,536 | 1,526 to 1,542 | 1,341 to 1,354 | 1,348 to 1,356 |
| Skinned draws | not printed (no skinning) | 704 | not printed (no skinning) | 704 |
| Palette bytes | not printed (no skinning) | 277,200 | not printed (no skinning) | 277,200 |
| world pass (0x637410) | 26.4 to 26.9 | 28.3 to 28.9 | 7.3 | 5.5 to 5.6 |
| tail (0x63750d) | 20.7 to 21.3 | 23.4 to 23.8 | 2.3 to 2.4 | 1.3 |
| characters (0x6374dd) | 3.6 | 2.9 | 3.7 | 2.9 to 3.0 |

- **Vertices and bytes.** The 3D vertices a frame fall by 47% on both renderers, about 201,000 fewer: 7.2 MB less
  uploaded, with 0.28 MB of palettes in their place (5,775 bones of 48 bytes), so a frame sends about 8.3 MB instead
  of 15.3 MB. Of the 223,000 left, the monsters' shadows can be up to as many as their bodies were, about 201,000: a
  shadow is its body's triangles flattened on the ground on the CPU, which keeps each crowd monster skinned on the CPU
  too. They are the next upload to move.
- **Milliseconds.** On `gpu`, the stages that build the frame take about 3.5 ms less (world pass, tail and characters:
  13.3 to 13.4 ms before, 9.7 to 9.9 after), and lavapipe's swap still sets the frame time. On `opengl` the frame time
  does not move, and the same stages rose from 50.7 to 51.8 ms to 54.6 to 55.6 ms, about 3.8 ms more. Why is not
  verified: that llvmpipe runs the vertex shaders on the same CPU cores is a hypothesis, and `crowd.yml` always runs
  "before" first, so the order is not ruled out either.

The runner has no GPU (OpenGL is llvmpipe and SDL GPU's Vulkan is lavapipe, both on the CPU), so these milliseconds only
compare the two commits on one runner; the real FPS come from Emanuel's Windows machine.
