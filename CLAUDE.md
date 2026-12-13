# lorenz

Strange attractors for Resolume Arena/Avenue, as FFGL plugins: up to 4M points,
each following the same chaotic system (seven flows by RK4, two maps), drawn
where they are, so the cloud's density is the attractor's invariant measure.
GPU state in ping-pong RGBA32F (xyz + age), additive splats into an RGBA32F
accumulation, an orbiting perspective camera. Two registrations from one core:

| display name | id | type | bundle |
| --- | --- | --- | --- |
| `SW Lorenz` | `LZ01` | source | `Lorenz.bundle`, `com.stoatworks.ffgl.lorenz` |
| `SW Lorenz Over` | `LZ02` | effect | `Lorenz Over.bundle`, `com.stoatworks.ffgl.lorenz-over` |

The Over paints each point with the clip's colour where it lands (`texelFetch`),
composites Over / Reveal / Swarm Only, and lets the clip's motion (per second)
push Morph and Speed. C++17 + GLSL 4.10, CMake MODULE → universal `.bundle`
(macOS) + Windows `.dll`. MIT. **Never loaded into Resolume.**

Read `AGENTS.md` before touching `source/Model.*`, `source/Presets.inc`, the
step shader, the gain or focal-length formulas, or any check's bound.

## Commands (CMake)
- Configure: `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64`
  (fast dev build; the shipped bundle is universal: `tools/verify.sh` builds that)
- Build: `cmake --build build`. `cmake --install build` copies both bundles into
  Resolume's Extra Effects -- don't run it from an agent session.
- Render offline: `./build/lztest --warm 60 --out /tmp/frame.png --set "Shape A=Halvorsen" --set "Seed Size=1"`
  (`--warm T` runs T model seconds after the first frame: without it you see the seed ball)
- The Over: `./build/lztest --over [--clip some.png] --warm 60 --out /tmp/over.png`
- List parameters: `./build/lztest --list [--over]`; the shape table: `--presets`
- State dump: `--dump state.bin` writes slot 0 (float xyzw a point) instead of a PNG
- Video frames (the fleet's format): `./build/lztest [--over] --pipe [--script cues] < clip.rgba > out.rgba`,
  or `--film N`; raw RGBA, top row first, 60 fps, a transport at `--bpm` (120).
- The looks in `docs/looks/`: `tools/looks.sh` (about a minute)
- **`tools/lztest/main.cpp` is generated** by `tools/lztest/build.sh` from
  `tools/lztest/parts/*.cpp` (both kept out of git by `.git/info/exclude` in the
  first checkout). With no parts directory, edit `main.cpp` directly.
- `Presets.inc` is generated: `./build/lztest --table > source/Presets.inc`
  (centres, sphere scales, measured in double; `--bounds` re-measures it).

## Verify
- Everything: `tools/verify.sh` (fresh universal Release build in `build-verify/`,
  oxbow probe, every check at 640x360 and 320x180, the software renderer, --set
  refusals, the pipe, the sweep, negatives, mutants, bench).
  `OXBOW=/path/to/oxbow` for the host probe.
- Model: `--offline --table --presets --rk4 --lyapunov --measure --bounds --fps`
- Picture and host: `--count --morph --camera --trail --sync --state`
- The Over: `--mix0 --paint --reveal --motion`
- `--negative` (18 wrong models, all must fail), `--bench` (720p/1080p/4K)
- `python3 tools/sweep.py` (both plugins; `--no-context` to check the table)
- `tools/mutate.sh` (16 one-character mutants), `tools/glslc.sh` (13 shaders)
- `LZTEST_RENDERER=software ./build/lztest --trail` runs on Apple's software renderer.

## Notes
- Defaults are assigned before any `SetParamInfo` (the SDK pushes declared
  defaults into every instance).
- Speed is model seconds a wall second through `model::PlanSteps` (double
  accumulator, 32 steps a pass, a cap a frame, the rest dropped). The escape
  test and age run every step, so any split of steps into passes is bit-identical.
- Normalisation is to the attractor's bounding sphere (not box): the camera's
  focal length is set so a unit sphere at distance 3.6 fills 0.95 of the half
  height from any side; Lorenz alone is framed 1.4x closer (`model::FrameOf`).
- The clip under a point is `texelFetch`ed at the landed pixel, never filtered.
- GitHub Actions: `ci.yml` and `release.yml` are written but have never run. The
  repo has no remote. If it is ever pushed private, delete them first.

## Not done yet
- Never loaded into Resolume; never built on Windows.
- Audio drive, user-typed equations, a 3-D map, the browser demo (spec: not in 0.1.0).

## Diagnostics
- `~/Library/Logs/lorenz/lorenz.log` (or `LORENZ_LOG_DIR`): GL vendor,
  shader compile failures, the host clock's unit once voted.
