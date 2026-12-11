# The crowd scene

A fixed scene to measure what a frame costs: Lorencia, the hero (a level 1 Dark Knight at the entry cell 133, 127)
and 150 of Lorencia's monsters around it (eight types, one per cell of a square of radius 9 with the hero's cell left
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
Client/tools/crowd/crowd_stats.sh build/linux-x64-release/Client keys crowd-out
```

`main` and `CrowdServer` have to be in the same folder (the first argument). The keys are the server side of the
client's `Enc1.dat` and `Dec2.dat`: the server decrypts with the client's encryption key's inverse and the other way
around. `SIZE`, `STATS_SECONDS`, `DATA` and `FONT_FILE` change the script's defaults.

## Run it in CI

`.github/workflows/crowd.yml` runs on every push to a `claude/skin-*` branch and by hand (`workflow_dispatch`). It
builds `Main` and `CrowdServer` in Release, derives the keys, runs `crowd_stats.sh` and prints the stats lines in the
log of the step "Frame costs"; the same lines and the per-run folders go in the artifact `crowd-stats`. The runner has
no GPU: OpenGL is llvmpipe and SDL GPU's Vulkan is lavapipe, both on the CPU, so the milliseconds are for comparing
two commits on the same kind of runner, not absolute frame costs.
