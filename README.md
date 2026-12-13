# lorenz

> **AI-assisted project.** This codebase was created with [Claude](https://claude.com/claude-code)
> (Anthropic), directed and reviewed by a human author. It has been run in
> **Resolume Arena 7.29.0 on macOS** once (2026-12-13, driven over REST; see
> [Status](#status)): both plugins register, every control acts in Arena's output,
> Speed and Orbit keep the clock at Arena's ~120 fps, Orbit Sync follows Arena's
> tempo, and the Over at Mix 0 is the clip in every pixel. Never in Avenue. On
> Windows, in Arena 7.27.1 on software rendering (the fleet's gate, on a build of the
> tagged source), both plugins load, register and render. Everything else below is
> measured by an offline harness that drives the real plugin class in a headless
> GL context, and by a host-shaped loader (oxbow) that reads both registrations
> back the way a host does and renders through them. `lztest --rk4` holds one
> point of every system to a double-precision RK4 reference; `--lyapunov`
> measures each attractor's largest exponent from 2048 GPU point pairs and
> holds it to a CPU reference and to the published value; `--measure` requires
> the cloud's density to be the attractor's invariant measure; `--fps` requires
> the same model at 60, 118 and 144 fps, bit for bit; `--count` requires the
> brightness not to change with the number of points; `--camera` puts known
> points on their analytic pixels; `--mix0` requires the Over at Mix 0 to be the
> clip. `lztest --negative` re-runs the checks against deliberately wrong models
> and fails if any of them *passes*; `tools/mutate.sh` changes one character of
> the shipped code at a time and fails if no check notices. A control sweep fails
> if any parameter of either plugin does nothing.

Strange attractors for Resolume Arena/Avenue, as two FFGL plugins from one
core: **SW Lorenz**, a source, and **SW Lorenz Over**, an effect that turns the
attractor into a swarm the clip paints and the performer's movement steers.

![The Lorenz butterfly seen from the front: two ember-orange wings side by side, each with its dark hole, a fine grain of points, cream at the edges where they move fastest, on black](docs/looks/defaults.png)

<sub>SW Lorenz at its defaults: Lorenz from the front, a little to one side,
coloured by speed, the Ember palette, 256k points, 60 model seconds in. Rendered by the plugin's offline harness
(`lztest`), not captured from Resolume.</sub>

<!-- downloads:start -->

## Download

**[v0.1.0](https://github.com/stoatworks-labs/lorenz/releases/tag/v0.1.0)** — prebuilt for macOS and Windows. Pick your platform:

<details>
<summary><b>macOS</b> — Universal (Apple Silicon + Intel)</summary>

| Build | Download | Size |
| --- | --- | --- |
| Universal (Apple Silicon + Intel) · .dmg disk image | [`lorenz-0.1.0-macos-universal.dmg`](https://github.com/stoatworks-labs/lorenz/releases/download/v0.1.0/lorenz-0.1.0-macos-universal.dmg) | 492 KB |
| Universal (Apple Silicon + Intel) · .zip archive | [`lorenz-macos-universal.zip`](https://github.com/stoatworks-labs/lorenz/releases/latest/download/lorenz-macos-universal.zip) | 430 KB |

</details>

<details>
<summary><b>Windows</b> — x64</summary>

| Build | Download | Size |
| --- | --- | --- |
| x64 · .exe installer | [`lorenz-0.1.0-windows-x86_64-setup.exe`](https://github.com/stoatworks-labs/lorenz/releases/download/v0.1.0/lorenz-0.1.0-windows-x86_64-setup.exe) | 263 KB |
| x64 · .zip archive | [`lorenz-windows-x86_64.zip`](https://github.com/stoatworks-labs/lorenz/releases/latest/download/lorenz-windows-x86_64.zip) | 251 KB |

</details>

All builds, checksums and release notes: [github.com/stoatworks-labs/lorenz/releases](https://github.com/stoatworks-labs/lorenz/releases).

macOS builds are signed and notarised and open normally. The Windows builds are unsigned, so SmartScreen warns once.

<!-- downloads:end -->

## Video

> **Photosensitivity warning:** at some settings these plugins can sweep bright shapes past
> fast enough to flash. Measured frame by frame, nothing in the video goes over three
> flashes a second.

[![Lorenz: strange attractors as clouds of points, for Resolume](docs/video-thumb.png)](https://www.youtube.com/watch?v=nCojI4f8lVs)

## The one idea

**A cloud of points, each following the same dynamical system, drawn where they
are.** The system is chaotic and its attractor is ergodic, so the points spread
over the attractor and the density of the cloud *is* its natural (invariant)
measure. Nothing is drawn but the points: the shape, the bright folds and the
dark voids all fall out.

- **Seven flows and two maps.** Lorenz (σ, ρ, β = 10, 28, 8/3), Aizawa, Thomas
  (b = 0.208186), Halvorsen, Rössler (0.2, 0.2, 5.7), Dadras and Chen, each
  stepped by classical RK4 in the shader at a fixed step h; Clifford and
  De Jong, one iteration a step, drawn flat and facing the camera. Each has its
  canonical parameter set and one to three known variants: 23 shapes.
- **The points start in a small ball** (Seed Size) at a point on the attractor,
  and Reset re-seeds them: the cloud blooms out of the seed as chaos separates
  neighbours, at the attractor's own Lyapunov rate.
- **Shape A, Shape B and Morph.** When A and B are the same system, Morph
  blends their parameters and one cloud runs in the blend (Lorenz at ρ = 28
  turning into Lorenz at ρ = 45.92). When they are different systems, both run,
  as two clouds of the same size, and Morph blends the *drawn positions*, each
  normalised to its own attractor: point *i* of Lorenz slides toward point *i*
  of Aizawa. Morph Sync rides it on the bars, ping-pong.
- **Every attractor fills the frame at Zoom 1.** Each shape is normalised by its
  measured bounding sphere (centre and radius from a long double-precision run,
  in `source/Presets.inc`), and the camera's focal length is set so that sphere
  fits the frame from every side. Lorenz alone is framed 1.4x closer: its
  sphere is set by the wing tips on a diagonal, and seen from the side, as the
  orbit about its vertical sees it, it used only 0.65 of the frame height.
  Past a pitch of about 40° its wing tips can leave the frame.
- **Speed is model time a second, never a frame.** Each system has a time scale
  so 1x turns it over at a similar pace on screen (a Lorenz loop is 0.7 time
  units, a Thomas circuit 30). A host at 60, 118 or 144 fps runs the same steps
  in the same time (Arena on this Mac renders at ~120 fps). Orbit is degrees a
  second; Trail fades by exp(−t/τ) a second.
- **The render is additive.** Each point is a soft round splat into a float
  accumulation, the gain divided by Count so a million points and four million
  are equally bright (only smoother). Exposure maps density to cover as
  1 − exp(−E·d), then a palette, an optional glow and fine grain.

![The harness's synthetic portrait through a moving cloud of points, each point the colour of the face, shirt or wall where it lands, on black](docs/looks/over-portrait.png)

<sub>SW Lorenz Over at its defaults, Seed Size 1: 256k points, each the
colour of the clip at the pixel it lands on, on black (Swarm Only), the clip's
motion pushing Lorenz toward Aizawa. The clip is the harness's synthetic
portrait (made in code: no photograph is involved).</sub>

### The Over

**The attractor is a swarm of points (up to 4M) that the clip paints, and that
the performer's movement steers.**

- **Colour By Clip** (the Over's default): each point takes the clip's colour at
  the pixel it lands on this frame, read with `texelFetch` (exact, no
  filtering). A face is seen through a moving swarm; with Trail, the picture
  builds up where the cloud has been.
- **Composite:** *Over* (the cloud over the clip, with Mix), *Reveal* (the clip
  times the tone-mapped density: the clip only where the cloud is, like a
  torch), *Swarm Only* (the cloud on black, painted by the clip: the default,
  because a cloud painted by the clip and laid over the same clip is
  camouflaged by construction, see the gallery).
- **Motion steering.** The clip's motion energy is the mean absolute luma
  change **per second** (a frame's difference divided by its dt, so 60 and 120
  fps agree), smoothed with Motion Lag (seconds). Motion to Morph pushes from
  Shape A toward Shape B, Motion to Speed speeds the flow, Motion Gain sets how
  much movement is full scale. A still clip steers nothing, exactly.
- **Mix 0 is the clip, bit for bit.**

## Looks

Rendered by `tools/looks.sh`, which holds these lines. Each is the defaults plus
the `--set` values shown, `--warm` model seconds in
(`./build/lztest --size 1280x720 --warm T --set "Name=value" ...`).

| look | warm | settings |
| --- | --- | --- |
| [defaults](docs/looks/defaults.png) | 60 | (none: Lorenz, Colour By Speed, Ember) |
| [lorenz](docs/looks/lorenz.png) | 60 | `Seed Size=1` `Palette=Bone` `Colour By=Lobe` |
| [aizawa](docs/looks/aizawa.png) | 400 | `Shape A=Aizawa` `Seed Size=1` `Pitch=0.6` `Palette=Ice` |
| [thomas](docs/looks/thomas.png) | 3000 | `Shape A=Thomas` `Seed Size=1` `Palette=Bone` |
| [thomas-maze](docs/looks/thomas-maze.png) | 20000 | `Shape A=Thomas Maze` `Count=256k` `Seed Size=1` `Palette=Verdigris` `Colour By=Lobe` |
| [halvorsen](docs/looks/halvorsen.png) | 200 | `Shape A=Halvorsen` `Seed Size=1` `Palette=Rose` |
| [rossler](docs/looks/rossler.png) | 400 | `Shape A=Rossler` `Seed Size=1` `Pitch=0.75` `Palette=Ember` |
| [dadras](docs/looks/dadras.png) | 200 | `Shape A=Dadras` `Seed Size=1` `Palette=Ice` |
| [chen](docs/looks/chen.png) | 60 | `Shape A=Chen` `Seed Size=1` `Palette=Mono` |
| [clifford](docs/looks/clifford.png) | 200 | `Shape A=Clifford` `Palette=Ice` |
| [clifford-silk](docs/looks/clifford-silk.png) | 200 | `Shape A=Clifford Veil` `Palette=Bone` `Colour By=Lobe` `Exposure=0.35` |
| [de-jong](docs/looks/de-jong.png) | 200 | `Shape A=De Jong Wing` `Palette=Rose` |
| [colour-depth](docs/looks/colour-depth.png) | 60 | `Seed Size=1` `Colour By=Depth` `Palette=Ice` |
| [colour-lobe](docs/looks/colour-lobe.png) | 60 | `Seed Size=1` `Colour By=Lobe` `Palette=Verdigris` |
| [colour-age](docs/looks/colour-age.png) | 60 | `Colour By=Age` `Palette=Rose` |
| [morph-lorenz-aizawa](docs/looks/morph-lorenz-aizawa.png) | 200 | `Seed Size=1` `Shape B=Aizawa` `Morph=0.5` `Palette=Bone` |
| [trail](docs/looks/trail.png) | 60 | `Seed Size=1` `Shape A=Halvorsen` `Trail=0.5` `Speed=0.6` `Count=64k`, 300 frames |
| [gradient-ground](docs/looks/gradient-ground.png) | 60 | `Seed Size=1` `Shape A=Chen` `Background=Gradient` `Palette=Verdigris` |

The Over, with `--over --frames 120` (two seconds of a moving clip, so the
motion steering is live). On the harness's synthetic portrait
([input](docs/looks/over-portrait-input.png), which is also the Over at Mix 0):

| look | warm | settings |
| --- | --- | --- |
| [over-portrait](docs/looks/over-portrait.png) | 60 | `Seed Size=1` |
| [over-portrait-reveal](docs/looks/over-portrait-reveal.png) | 60 | `Seed Size=1` `Composite=Reveal` `Shape A=Halvorsen` |
| [over-portrait-palette](docs/looks/over-portrait-palette.png) | 60 | `Seed Size=1` `Composite=Over` `Colour By=Speed` `Palette=Ice` |

On a frame of Resolume's own `Shop74/NoHopeJustFear_44.mov` (4 s in, exported
with `ffmpeg -ss 4 -i NoHopeJustFear_44.mov -frames:v 1` to
[docs/clips/NoHopeJustFear_44-4s.png](docs/clips/NoHopeJustFear_44-4s.png),
1280x720; [input](docs/looks/over-skulls-input.png)), with `--clip` naming it.
A still frame, so the motion steering rests:

| look | warm | settings |
| --- | --- | --- |
| [over-skulls](docs/looks/over-skulls.png) | 60 | `Seed Size=1` |
| [over-skulls-reveal](docs/looks/over-skulls-reveal.png) | 200 | `Seed Size=1` `Composite=Reveal` `Shape A=Halvorsen` `Zoom=0.7` |
| [over-skulls-over](docs/looks/over-skulls-over.png) | 60 | `Seed Size=1` `Composite=Over` `Colour By=Speed` `Palette=Ice` |

Values are the host's 0..1 slider positions; options take their names.
`Seed Size=1` is 0.3 of the attractor's box: the slow systems (Thomas's largest
exponent is under 0.01 a time unit, Aizawa's 0.09) take minutes of model time to
spread from the default 0.1 box, so the gallery starts them spread.

### The shapes

| shape | system | parameters |
| --- | --- | --- |
| Lorenz | Lorenz | σ 10, ρ 28, β 8/3 |
| Lorenz Wolf | Lorenz | σ 16, ρ 45.92, β 4 |
| Aizawa | Aizawa | a 0.95, b 0.7, c 0.6, d 3.5, e 0.25, f 0.1 |
| Aizawa Open | Aizawa | e 0.1, the rest as Aizawa |
| Thomas | Thomas | b 0.208186 |
| Thomas 0.18 | Thomas | b 0.18 |
| Thomas Maze | Thomas | b 0.1 (the labyrinth: a walk through a lattice of cells) |
| Halvorsen | Halvorsen | a 1.4 |
| Halvorsen 1.27 | Halvorsen | a 1.27 |
| Rossler | Rössler | a 0.2, b 0.2, c 5.7 |
| Rossler Wolf | Rössler | a 0.15, b 0.2, c 10 |
| Rossler Funnel | Rössler | a 0.3, b 0.2, c 5.7 |
| Dadras | Dadras | a 3, b 2.7, c 1.7, d 2, e 9 |
| Chen | Chen | a 35, b 3, c 28 |
| Chen 40 | Chen | a 40, b 3, c 28 |
| Clifford | Clifford | a −1.4, b 1.6, c 1.0, d 0.7 |
| Clifford Fan | Clifford | a 1.6, b −0.6, c −1.2, d 1.6 |
| Clifford Veil | Clifford | a 1.7, b 1.7, c 0.6, d 1.2 |
| Clifford Knot | Clifford | a 1.5, b −1.8, c 1.6, d 0.9 |
| De Jong | De Jong | a −2.24, b 0.43, c −0.65, d −2.43 |
| De Jong Wing | De Jong | a 1.641, b 1.902, c 0.316, d 1.525 |
| De Jong Scroll | De Jong | a 1.4, b −2.3, c 2.4, d −2.1 |
| De Jong Smoke | De Jong | a 2.01, b −2.53, c 1.61, d −0.33 |

`./build/lztest --presets` prints these with each shape's measured centre and
scale.

## Controls

- **Shape:** Shape A and Shape B (the 23 shapes above), Morph (A to B), Morph
  Sync (*Off, 1, 2, 4, 8 Bars*: Morph runs 0 to 1 and back over that many bars,
  on the host's tempo).
- **Time:** Speed (0–4x, square-law; 1x at the default), Count (*64k, 128k,
  256k, 512k, 1M, 2M, 4M* points; 256k at the default), Reset, Seed Size
  (0.0001–0.3 of the box, geometric; 0.1 at the default).
- **Camera:** Yaw (±180°), Pitch (±85°), Zoom (0.25–4x), Orbit (±90° a second,
  signed square-law; −6°/s at the default, toward Lorenz's widest view first), Orbit Sync (*Off, 1, 2, 4, 8 Bars*:
  one turn in that many bars, landing on the bar).
- **Look:** Colour By (*Speed, Depth, Lobe, Age*; the Over adds *Clip*), Palette
  (*Bone, Ember, Ice, Verdigris, Rose, Mono*), Hue (0–360°), Exposure
  (0.01–10, geometric), Trail (0–10 s, square-law; 0 clears every frame), Point
  Size (1–4 px), Glow and Glow Radius (0.002–0.05 frame heights), Background
  (*Black, Gradient*), Grain.
- **Clip** (the Over only): Composite (*Over, Reveal, Swarm Only*), Mix (0 is
  the clip exactly), Motion to Morph, Motion to Speed, Motion Gain (0.05–50,
  geometric), Motion Lag (0–2 s).

The source's defaults: Lorenz, Yaw −20°, Pitch 10°, Zoom 1, Orbit −6°/s,
256k points, Colour By Speed, Ember, Exposure 0.12, Point Size 1 px, Glow 0,
Trail 0, Grain 0.2. The Over's differ in four places: Colour By Clip,
Composite Swarm Only, Exposure 0.3 (the clip paints the cover, so it wants it
near full) and Trail 0.5 s.

**Why the Lorenz default is grain, not a smooth sheet.** A cloud of points on
the Lorenz attractor is its invariant measure, and in projection that measure
is soft: the fine spiral bands of the textbook pictures are one trajectory's
consecutive samples, which a cloud of independent points does not have (a
double-precision cloud, advanced exactly, projects the same). A million points
at a saturating exposure read as fog; 256k points of 1 px, no glow, an
exposure under saturation, read as a fine grain with a crisp butterfly
outline. Trail stays 0 by default: with this many points the streaks overlap
into the same density, and the gallery's `trail` look shows where they do
read (64k points).

## Status

**v0.1.0, 2026-12-13, and honestly early.** Run in Resolume Arena 7.29.0 on
macOS once (below); on Windows, built by the release workflow (windows-2022, MSVC,
GLEW from vcpkg) and run through the fleet's Arena gate (below); never in Avenue. A host-shaped loader (oxbow) reads both plugins'
names, ids and types from the universal bundles and renders through them.
Everything below was built and measured on macOS (Apple Silicon, Metal-backed
OpenGL 4.1), at 640x360 and 320x180 unless it says otherwise.


### In Resolume Arena 7.29.0, on macOS (2026-12-13)

The build at `76637be`, in Arena 7.29.0 on an Apple M4 Max at about 120 fps (a
120 Hz display), driven over Arena's REST API and read back with full-resolution
(1920x1080) monitor snapshots:

- **Registration.** `SW Lorenz` (LZ01, source) and `SW Lorenz Over` (LZ02,
  effect) load and register. All 27 and 33 parameters arrive as declared (28 and 34 in
  the release, which adds the User guide button), with
  every default as `lztest --list` gives it (the Over gains Arena's own Opacity).
  Nothing from either plugin in Arena's log.
- **The picture is the harness's.** After 20 s, Arena's default and the
  harness's at 1920x1080 are the same two-lobe cloud with its two holes: frame
  mean 9.5 against 8.6 levels, lit cover 0.16 against 0.14 (the orbit angles
  differ), filling 0.89 of the frame height.
- **Frozen is frozen.** At Speed 0 with the orbit stopped, only the grain moves;
  at Grain 0 snapshots are identical, bit for bit. Reset twice gives the same
  seed, bit for bit.
- **Speed is model time a second.** From Reset, 0.5x for 2 s is bit-identical to
  1x for 1 s, and 2x for 0.5 s matches it within the repeat floor (0.50 levels);
  30% more or less time is 6 to 13 times further off.
- **Orbit is degrees a second.** 5.006 s at −6°/s is undone by a Yaw of 30.0°
  (30.04° expected, searched in quarter degrees); undoing it is bit-exact.
- **Orbit Sync follows Arena's tempo.** At 8 Bars, two holds 4.26 s apart are
  95.84° apart at 120 BPM (95.84° expected) and 47.77° at 60 BPM (47.77°).
- **Every control acts in Arena's output**, against a noise floor of exactly
  zero: 17 of the source's 22 at once; Shape B at Morph 1, Glow Radius under
  Glow, Seed Size at the next Reset, Trail by its fade once the motion stops
  (still at once at Trail 0), and Count by the grain after 8 s running (1M
  against 256k: pixel-to-pixel grain 22 against 30, brightness within 6%).
  Count keeps the cloud, so a new Count shows only as the copies spread.
- **The Over at Mix 0 is the clip**: all 2 073 600 pixels identical to the bare
  clip (Resolume's `Shop74/NoHopeJustFear_44.mov`, paused).
- **Colour By Clip lands where the clip is.** On a card white only in its
  top-left quadrant, Swarm Only lights 0.12 of the white quadrant and nothing
  (0.0000) of the three black ones, though the cloud covers all four under
  Colour By Speed; every lit pixel is the card's grey. Palette and Hue act
  under the other Colour Bys, as they should not under Clip.
- **Motion steers.** With the clip playing, Speed 0.125x, a seed speck travels
  145 px in 1 s with Motion to Speed 0, 316 px at 0.5 and 422 px at 1 (4x is
  the ceiling); with the clip paused, 145 px exactly. Motion to Morph moves a
  swarm at Speed 0 only while the clip moves; at Motion Lag 0 it stops at once,
  at 0.30 s it is bit-still 6.1 s later, at 1.62 s still moving after 25 s.
  A high Motion Gain saturates the steer, which holds the Morph still.
- The descriptions Arena showed in that run still said "a million points";
  both now say up to four million, 256k by default.

### In Resolume Arena 7.27.1, on Windows (2026-12-13)

The release workflow's x64 DLLs built from the tagged commit (`6a8de63`, a
workflow_dispatch run: MSVC builds are not byte-identical, so they are not the
release's own files), through the fleet's Arena gate (plugin-bench's arenaprobe, on a
Windows VM with software rendering, 320x240 grabs): 15 checks passed, none failed, two
skipped. The release's own DLLs then loaded, registered and rendered with all 28
controls as declared before the VM dropped off the network mid-run. Both plugins load and register as LZ01 source and LZ02 effect; all 28 and
34 controls (35 with Arena's Opacity) arrive with the declared name, order, type, range
and default; both render. 19 of the source's controls and 21 of the Over's
move the picture, most of them held still (Speed 0, Orbit 0°/s, Grain 0) so the cloud is
bit-still; Speed, Count and Trail are judged on the moving cloud, and the rest read
inconclusive against it (Orbit and Hue on the source, Count, Orbit and Hue on the Over), not dead. Seed Size
(it acts at the next Reset) and the Over's four motion controls (the gate's clip is a
still) were skipped. Arena's log stays clean and Arena survives the run. Nothing on a
Windows GPU, and nothing was timed.

The offline harness:

| check | what is required | measured |
| --- | --- | --- |
| `--offline` | 28 / 34 parameters, names ≤ 16; mappings invert; RK4 stable on every flow (h·‖J‖_F < 2; RK4's limit 2.785) | mappings exact; worst h·‖J‖_F 1.113 (Rössler Funnel); a 1 s stall takes 256 steps and drops 744 |
| `--rk4` | one point of each system within 4× a derived float-rounding bound of double RK4, up to its Lyapunov horizon | worst error / bound: Lorenz 0.23, Aizawa 0.03, Thomas 0.25, Halvorsen 0.03, Rössler 0.24, Dadras 0.25, Chen 0.10, Clifford 0.11, De Jong 0.23; Lorenz's horizon 14.1 model s |
| `--lyapunov` | 2048 GPU pairs (Benettin): the first 256 within 4 standard errors of a CPU float run on the same pairs; published values within their last digit | Lorenz 0.9050 ± 0.0002 (published 0.9056); Lorenz Wolf 1.5012 (1.50); Rössler 0.0714 (0.0714); Rössler Wolf 0.0886 (0.090); Chen 2.0302 (2.0272); Aizawa 0.0951; Thomas 0.0166; Halvorsen 0.6817; Dadras 0.3993; Clifford 0.2911; De Jong 0.3588 |
| `--measure` | the cloud's statistics are the attractor's time averages | Lorenz ⟨z⟩ 23.525 against 23.538 (bound 0.137); ⟨x²⟩ 62.699 against 62.767 = β⟨z⟩ (bound 1.119); z histogram χ² 21.6 on 21 df (bound 59.9); Clifford density L1 0.0287 (noise alone 0.0289, bound 0.0325); De Jong 0.0206 (0.0203, 0.0239) |
| `--bounds` | the table re-measures; every shape in its sphere and filling 0.3–1 of the frame at Zoom 1 | centres within 0.0002, scales 0.00%; all 23 shapes in (Lorenz: 0.951 of its sphere, 0.91 frame heights lit at its 1.4x framing) |
| `--fps` | 10 s at 60, 118 and 144 fps: the same model time, orbit and statistics | model time 6.0000 / 5.9950 / 6.0000 (one step); orbit 59.999985° at all three; equal step counts bit-identical |
| `--count` | the same brightness at 64k, 1M and 4M; noise as 1/√N | mean density 1.00000 / 0.99998 / 0.99997 (bound 0.00093); noise ratios 3.94 (want 4) and 2.01 (want 2) |
| `--morph` | Morph 0 and 1 are A and B alone, bit for bit; the midpoint interpolates | bit-exact at both ends, one system and two; midpoint σ 13, ρ 36.96, β 3.3333 |
| `--camera` | known points on their analytic pixels; Orbit in degrees a second | every point of four poses on its pixel; after 4 s at 30°/s, 130.000000461° at 60 and 144 fps |
| `--trail` | decay by exp(−t/τ) at any fps; a still cloud equally bright at any Trail | 0.606531 / 0.367880 / 0.135335 at 0.25 / 0.5 / 1 s, worst relative 1.6e-6 (bound 1e-4); still cloud 0.9999999 |
| `--sync` | Morph Sync and Orbit Sync land on the bars | Morph 0 1 0 1 0 exactly at bars 0–4; Orbit Sync 0, 90, 180, 270, 360° |
| `--state` | the host's GL state comes back | both plugins, with Trail and Glow |
| `--mix0` | the Over at Mix 0 is the clip | worst 0, every Composite, both rasters |
| `--paint` | every lit pixel of a four-colour card is the card's colour | 22 789 lit pixels, 0 mismatches (worst 6e-8, a divide's rounding) |
| `--reveal` | Reveal of a white clip is the source's cover; of a black clip, black | worst 0 and 0 |
| `--motion` | a moving card's energy per second the same at 60, 118, 144 fps; a still card steers nothing; the lag is exp(−t/τ) | 0.083333/s at all three (analytic 0.083333); still: energy 0, Morph 0.25 and Speed 1 exactly as set; lag worst 1.1e-7 |
| `--negative` | every wrong model fails its check | 18 of 18 |
| `tools/mutate.sh` | every one-character mutant fails a check | 16 of 16 |
| `tools/sweep.py` | no dead control | source 22 of 22 live, Over 28 of 28 |
| `--pipe` | `head -c 1` downstream exits 1, not 141 | both plugins |
| software renderer | the same checks on Apple's software renderer | all pass; `--rk4` holds the six polynomial flows (the renderer's sin/cos are too coarse for the bound on Thomas, Clifford and De Jong: reported, not required) |
| oxbow | a host reads both bundles | `SW Lorenz` LZ01 source, `SW Lorenz Over` LZ02 effect, universal, ad-hoc signed, rendered through |

`--bench`, ms a frame on this Mac (Speed 1x, Glow on), just after Reset / spread:

| | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| source, Lorenz, 1M | 8.30 / 2.33 | 5.79 / 2.16 | 4.64 / 4.29 |
| source, Lorenz, 4M | 32.86 / 9.19 | 22.79 / 9.11 | 12.72 / 12.41 |
| source, Chen, 4M | 12.53 / 8.76 | 10.90 / 8.48 | 11.60 / 14.15 |
| source, Lorenz to Aizawa, 4M | 10.28 / 7.59 | 9.94 / 9.24 | 13.08 / 12.23 |
| Over, 1M | 5.75 / 2.20 | 4.29 / 2.67 | 5.74 / 5.51 |
| Over, 4M | 22.57 / 9.51 | 14.52 / 10.40 | 12.90 / 12.70 |

Count defaults to 256k, for the look (above); 1M fits Arena's ~120 fps on
this Mac (an 8.3 ms frame) with room to spare, and 4M does not. Use 4M for a
60 fps show or an offline render. A Reset
is the expensive moment: every point starts in the seed ball, on a few hundred
pixels, until the cloud spreads.

### Not in 0.1.0

- Audio drive, user-typed equations, a 3-D map, the browser demo.

## Build

C++17 + GLSL 4.10, CMake, FFGL 2.1 (SDK vendored as a submodule). macOS builds
are universal (arm64 + x86_64); Windows needs GLEW via vcpkg.

    git clone --recursive https://github.com/stoatworks-labs/lorenz
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --install build          # both bundles into Resolume's Extra Effects

## Building and testing

    ./build/lztest --out /tmp/frame.png             the source, at its defaults
    ./build/lztest --warm 60 --out /tmp/a.png       ... 60 model seconds in
    ./build/lztest --over --out /tmp/over.png       the Over, on the harness's portrait
    ./build/lztest --over --clip f.png --out o.png  ... on a PNG of your own
    ./build/lztest --list [--over]                  every control, kind and default
    ./build/lztest --presets                        the shapes, centres and scales
    ./build/lztest --offline                        names, mappings, the step plan, RK4 stability (no GL)
    ./build/lztest --rk4                            one point of each system against RK4 in double
    ./build/lztest --lyapunov                       the largest exponent, GPU against CPU and literature
    ./build/lztest --measure                        the cloud is the invariant measure
    ./build/lztest --bounds                         every shape fills the frame at Zoom 1
    ./build/lztest --fps                            the same model at 60, 118 and 144 fps
    ./build/lztest --count                          brightness independent of Count, noise as 1/sqrt(N)
    ./build/lztest --morph                          Morph's ends exact, its midpoint the mean
    ./build/lztest --camera                         analytic pixels; Orbit in degrees a second
    ./build/lztest --trail                          Trail fades by exp(-t/tau)
    ./build/lztest --sync                           Morph Sync and Orbit Sync land on the bar
    ./build/lztest --state                          the host's GL state comes back as it went in
    ./build/lztest --mix0 --paint --reveal --motion the Over
    ./build/lztest --negative                       the checks, against wrong models
    ./build/lztest --bench                          ms a frame, 720p to 4K
    python3 tools/sweep.py                          no control of either plugin is dead
    tools/mutate.sh                                 one-character mutants, each must be caught
    tools/verify.sh                                 all of it, from a fresh universal build

<!-- attributions:start -->
This project is built on other people's work — see [ATTRIBUTIONS.md](ATTRIBUTIONS.md).
<!-- attributions:end -->

## Licence

MIT.

The systems are Lorenz's, Rössler's, Thomas's, Aizawa's, Halvorsen's, Dadras
and Momeni's, Chen's, Clifford Pickover's and Peter de Jong's, in their
published forms; the exponents they are checked against are cited in
`source/Model.cpp`. Nothing is copied from anyone's source.
