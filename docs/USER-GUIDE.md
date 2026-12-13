# Lorenz user guide

Lorenz is **strange attractors for [Resolume](https://resolume.com) Arena and Avenue**, as two
FFGL plugins in one download: **SW Lorenz**, a source that draws a cloud of up to four million
points, each following the same chaotic system, and **SW Lorenz Over**, an effect that turns
the cloud into a swarm your clip paints and your clip's movement steers.

Nothing in it is a stored picture or a drawn curve. Every point is moved by the system's own
equations, on the GPU, every frame, and drawn where it is. The system is chaotic, so
neighbouring points separate and the cloud spreads over the attractor; once it has, the
density of the cloud *is* the attractor's natural measure. The wings, the bright folds and
the dark holes all fall out of that.

![The Lorenz butterfly seen from the front: two ember-orange wings side by side, each with its dark hole, a fine grain of points, cream at the edges where they move fastest, on black](looks/defaults.png)

*SW Lorenz at its defaults: Lorenz from the front, a little to one side, coloured by speed in
the Ember palette, 256k points, 60 model seconds in, from the offline harness, not captured
from Resolume.*

> **Before you rely on this:** it's at **v0.1.0**, the first release, and early days. Both
> plugins have been loaded into **Resolume Arena 7.29.0 on a Mac** and driven there over
> Arena's REST API: both register with the right name, id and type, every control is as
> declared with its default, every control changes Arena's own output, Speed runs in model
> time a second and Orbit in degrees a second at Arena's ~120 fps, Orbit Sync follows Arena's
> tempo, the Over at Mix 0 is the clip exactly, and Colour By Clip lands where the clip is.
> On Windows, in Arena 7.27.1 with software rendering (the fleet's test rig), both plugins
> load, register and render, every control is as declared, and the controls move the
> picture. Everything else is measured offline on an Apple Silicon Mac, by a harness
> that drives the plugins' own classes in a headless GL context: one point of every system
> against a double-precision reference, each attractor's Lyapunov exponent against the
> published value, the cloud's statistics against the attractor's own, the same model at 60,
> 118 and 144 fps, and the same brightness at any Count. Eighteen models that are wrong on
> purpose and sixteen one-character changes to the shipped code are all caught, and every
> control of both plugins changes the picture. It hasn't been in front of a live camera, in
> Avenue, or through a whole show. Try it on a spare layer before you put it in a show.
>
> This codebase was created with AI assistance, directed and reviewed by a human author.

---

## Installing

Every download carries both plugins: **SW Lorenz**, a source (`Lorenz.bundle` on macOS,
`Lorenz.dll` on Windows), and **SW Lorenz Over**, an effect (`Lorenz Over.bundle`,
`Lorenz Over.dll`). Drop them into Resolume's effects folder and restart Resolume:

```
macOS    ~/Documents/Resolume Arena/Extra Effects/
Windows  %USERPROFILE%\Documents\Resolume Arena\Extra Effects\
```

Avenue uses the same layout under its own folder name. SW Lorenz appears among the sources
and SW Lorenz Over in the effects browser.

The macOS download is a universal build (Apple silicon and Intel), as a `.dmg` or a `.zip`.
It's **Developer ID-signed and notarised**, so the bundles just load. The Windows download is
an x64 installer or a `.zip`. The installer offers Arena's folder above; change it on the
folder page if you use Avenue. It isn't code-signed, so it trips SmartScreen once: **More
info** → **Run anyway**. Or skip the installer and copy the two `.dll` files out of the `.zip`
into the folder by hand.

---

## Start here

1. Put **SW Lorenz** in a clip slot and play it. The points start in a small ball and bloom
   out over the first few seconds into the Lorenz butterfly, turning slowly.
2. Press **Reset** to watch the bloom again. Then raise **Seed Size** and Reset: a bigger
   ball spreads faster.
3. Try **Shape A**. Each of the 23 shapes fills the frame at Zoom 1. The slow ones, Aizawa
   and Thomas above all, take a while to spread from a small seed: raise Seed Size first.
4. Pick a different **Shape B** and slide **Morph**: the cloud slides from one attractor to
   the other, point for point. **Morph Sync** does it on the bars.
5. Try **Colour By** and **Palette**, and a touch of **Glow**.
6. For your own footage, put **SW Lorenz Over** on a clip. Each point takes the clip's colour
   where it lands, so you see the clip through a moving swarm. Move in front of the camera, or
   play a moving clip, and the movement pushes the cloud toward Shape B and speeds it up.

The source's defaults: Shape A Lorenz, Shape B Aizawa, Morph 0, Morph Sync Off, Speed 1x, Count
256k, Seed Size 0.1 of the box, Yaw −20°, Pitch 10°, Zoom 1x, Orbit −6° a second, Orbit Sync
Off, Colour By Speed, Palette Ember, Hue 0°, Exposure 0.12, Trail 0, Point Size 1 px, Glow 0,
Glow Radius 0.01 frame heights, Background Black, Grain 0.2. SW Lorenz Over differs in four:
Colour By Clip, Exposure 0.3, Trail 0.5 s and Composite Swarm Only, with Mix 1, Motion to Morph
0.5, Motion to Speed 0.3, Motion Gain 1 and Motion Lag 0.3 s.

---

## The Shape group

- **Shape A**: the attractor. Seven flows, each stepped by classical fourth-order Runge–Kutta,
  and two maps, each in its classic parameter set and a few known variants:
  - *Lorenz* (σ 10, ρ 28, β 8/3), the butterfly, and *Lorenz Wolf*.
  - *Aizawa*, a sphere with a tube through it, and *Aizawa Open*.
  - *Thomas*, *Thomas 0.18* and *Thomas Maze*, a walk through a lattice of cells.
  - *Halvorsen* and *Halvorsen 1.27*, three-fold symmetric.
  - *Rossler*, *Rossler Wolf* and *Rossler Funnel*: a band that folds over itself.
  - *Dadras*, *Chen* and *Chen 40*.
  - *Clifford* (and *Fan*, *Veil*, *Knot*) and *De Jong* (and *Wing*, *Scroll*, *Smoke*): two
    maps, drawn flat and facing the camera, one iteration a step.
- **Shape B** and **Morph**: Morph 0 is Shape A, 1 is Shape B. When A and B are the same
  system, their parameters blend and one cloud runs in the blend (Lorenz turning into Lorenz
  Wolf). When they are different systems, both run, and Morph blends where each point is
  drawn: point *i* of Lorenz slides toward point *i* of Aizawa.
- **Morph Sync**: *Off*, or *1, 2, 4* or *8 Bars*. Morph runs 0 to 1 and back over that many
  bars of Resolume's tempo.

## The Time group

- **Speed**: model time a second, 0 to 4x, 1x in the middle (the slider is squared, so the
  slow speeds sit near the bottom). **It's time a second, never a frame**: a host at 60, 120 or
  144 fps runs the same cloud in the same time. At 0 the cloud is frozen. Each system has its
  own time scale, so 1x turns any of them over at a similar pace.
- **Count**: *64k, 128k, 256k, 512k, 1M, 2M* or *4M* points. The brightness doesn't change with
  Count, only the smoothness: 256k is fine grain, 4M is close to a smooth sheet. A new Count
  copies the points already there, so it shows as the copies spread apart.
- **Reset**: starts the cloud again from the seed ball. A Reset is the same every time.
- **Seed Size**: the seed ball's size, 0.0001 to 0.3 of the attractor's box (geometric), taking
  effect at the next Reset. A small ball blooms; a big one starts spread.

## The Camera group

- **Yaw** (±180°) and **Pitch** (±85°): where you look from. Past a pitch of about 40°,
  Lorenz's wing tips can leave the frame.
- **Zoom**: 0.25 to 4x. At 1x every shape fills the frame from any side.
- **Orbit**: turns the view about the vertical, ±90° a second (signed, squared slider). The
  default, −6° a second, swings toward Lorenz's widest view first.
- **Orbit Sync**: *Off*, or one full turn in *1, 2, 4* or *8 Bars* of Resolume's tempo,
  landing on the bar. While it's on, it sets the turn, and Orbit only gives the
  direction (left of the middle turns one way, right the other).

## The Look group

- **Colour By**: *Speed* (how fast each point moves), *Depth* (near to far), *Lobe* (which side
  of the attractor), *Age* (time since the point last respawned). The Over adds *Clip*.
- **Palette**: *Bone*, *Ember*, *Ice*, *Verdigris*, *Rose* or *Mono*. **Hue** turns it round
  the colour wheel, 0–360°.
- **Exposure**: 0.01 to 10 (geometric). How much density it takes to light a pixel fully.
  Low keeps the grain; high saturates the folds into a solid shape.
- **Trail**: 0 to 10 s (squared slider). The picture fades over that time instead of clearing
  every frame, so moving points leave streaks. 0 clears every frame.
- **Point Size**: 1 to 4 pixels.
- **Glow** and **Glow Radius** (0.002–0.05 frame heights): a soft bloom round the bright parts.
  Glow Radius does nothing while Glow is 0.
- **Background**: *Black* or a dark *Gradient*.
- **Grain**: a fine film grain over the picture, 0 to 1.

**Why the Lorenz default is grain, not a smooth sheet.** A cloud of points on the attractor is
its natural measure, and in projection that measure is soft: the fine spiral bands of textbook
pictures are one trajectory's consecutive samples, which a cloud of independent points doesn't
have. 256k points at 1 px, no glow, an exposure under saturation, read as a fine grain with a
crisp butterfly outline. For a bolder picture on a big screen, try Count 1M with a little Glow,
or Count 64k with Trail.

## SW Lorenz Over: your clip paints the swarm

Everything above works the same on the Over; the **Clip** group adds:

- **Composite**: *Swarm Only* (the default: the cloud on black, painted by the clip), *Over*
  (the cloud laid over the clip, with Mix) or *Reveal* (the clip only where the cloud is, like a
  torch).
- **Colour By Clip** (the Over's default): each point takes the clip's colour at the pixel it
  lands on this frame. Palette and Hue don't apply to it; pick another Colour By to use them.
  Swarm Only is the default because a cloud painted by the clip and laid over that same clip
  blends into it.
- **Mix**: 0 is your clip exactly; 1 is all Composite.
- **Motion to Morph** and **Motion to Speed**: how far the clip's movement pushes Morph toward
  Shape B, and speeds the flow (up to 4x). A still clip steers nothing.
- **Motion Gain**: 0.05 to 50 (geometric). How much movement counts as full scale. Too high,
  and any movement saturates the steer, which then holds still.
- **Motion Lag**: 0 to 2 s. How smoothly the steer follows the movement.

The movement is measured per second, so a clip at 30 fps and one at 60 steer alike.

### Flashing

Broadcast and web guidance for photosensitive epilepsy draws the line at three flashes a
second over a large part of the picture. At the defaults Lorenz is well under it, on both
plugins, and so is every shape at any Speed, any Orbit or Orbit Sync, any Count and any
Trail, as long as the cloud isn't saturated. **The risk is a saturated, glowing cloud that
moves fast**: with Exposure at the top, Glow full and Speed at 4x, the bright folds of
Rössler, Lorenz and Clifford sweep past a point four to six times a second over a
third of the frame, and a Reset on every beat at those settings does the same. Exposure and
Glow at the top with Speed at 1x stayed under the line, and so did Speed 4x at the default
Exposure. On the Over, the defaults stayed under the line on all of Resolume's demo clips, and
so did Reveal and Over at full Speed, Exposure and Glow (where they came near it, the clip did
on its own). If your audience might include people with photosensitive epilepsy, keep Exposure and
Glow well short of the top when Speed is high.

---

## Recipes

These are the looks the README shows, each the defaults plus the settings named. **Seed Size
1** (the slider at the top) starts the cloud spread, so you don't wait for the bloom; press
Reset after setting it.

- **Lorenz in bone**: Seed Size 1, Palette Bone, Colour By Lobe.
- **Aizawa**: Shape A Aizawa, Seed Size 1, Pitch 0.6 on the slider, Palette Ice.
- **Thomas**: Shape A Thomas, Seed Size 1, Palette Bone. It's slow: give it a minute.
- **Thomas Maze**: Shape A Thomas Maze, Seed Size 1, Palette Verdigris, Colour By Lobe.
- **Halvorsen**: Shape A Halvorsen, Seed Size 1, Palette Rose.
- **Rössler**: Shape A Rossler, Seed Size 1, Pitch 0.75 on the slider, Palette Ember.
- **Silk**: Shape A Clifford Veil, Palette Bone, Colour By Lobe, Exposure 0.35 on the slider.
- **De Jong wing**: Shape A De Jong Wing, Palette Rose.
- **Halfway**: Seed Size 1, Shape B Aizawa, Morph 0.5, Palette Bone.
- **Streaks**: Seed Size 1, Shape A Halvorsen, Trail 0.5 and Speed 0.6 on the sliders,
  Count 64k.
- **Torch** (the Over): Seed Size 1, Composite Reveal, Shape A Halvorsen.
- **Ice over the clip** (the Over): Seed Size 1, Composite Over, Colour By Speed, Palette Ice.

---

## How it works

Every point is a position in a floating-point texture. Each frame, a shader advances every
point by the system's equations: classical fourth-order Runge–Kutta at a fixed step for the
flows, one iteration a step for the maps. Speed says how much model time is owed; it's
counted on the CPU in double precision and taken in whole steps, up to a cap a frame, and
anything over the cap is dropped, so a slow host runs slower instead of stalling to catch up.
A point that wanders off (more than 50 attractor radii out, or no longer a number) respawns
in the seed ball.

Each shape is normalised by its bounding sphere, measured from a long double-precision run,
and the camera's focal length is set so that sphere fills the frame from any side. Lorenz is
framed 1.4x closer, because its sphere is set by the wing tips on a diagonal.

The points are drawn as soft round splats into a floating-point picture, additively, with the
gain divided by Count, so any Count is equally bright. Exposure maps density to cover as
1 − exp(−E·d), then the palette, the glow and the grain.

For the Over, each point reads the clip at the pixel it lands on with an exact texel fetch.
The clip's movement is the mean absolute change of its luma per second, smoothed by Motion
Lag.

---

## Performance

Measured by the offline harness on an Apple M4 Max, GPU milliseconds a frame at Speed 1x with
Glow on, just after a Reset and once spread:

| | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| SW Lorenz, Lorenz, 1M | 8.30 / 2.33 | 5.79 / 2.16 | 4.64 / 4.29 |
| SW Lorenz, Lorenz, 4M | 32.86 / 9.19 | 22.79 / 9.11 | 12.72 / 12.41 |
| SW Lorenz, Lorenz to Aizawa, 4M | 10.28 / 7.59 | 9.94 / 9.24 | 13.08 / 12.23 |
| SW Lorenz Over, 1M | 5.75 / 2.20 | 4.29 / 2.67 | 5.74 / 5.51 |
| SW Lorenz Over, 4M | 22.57 / 9.51 | 14.52 / 10.40 | 12.90 / 12.70 |

1M points fit a 120 fps frame on that Mac with room to spare; 4M doesn't, so use 4M for a
60 fps show or an offline render. A Reset is the expensive moment: every point starts in the
seed ball, on a few hundred pixels, until the cloud spreads. Nothing was timed inside Resolume, and nothing
was timed on Windows.

---

## If it looks wrong

**Just a dot, or a small blob that hardly grows.** The cloud is still in its seed ball. The
slow shapes (Thomas, Aizawa) take minutes of model time to spread from a small seed. Raise
Seed Size and press Reset, or raise Speed.

**Nothing moves.** Speed is 0 and Orbit is at its middle. (Grain still moves.)

**It looks like fog.** Exposure is too high for the Count: lower Exposure, or lower Count.

**It looks thin and grainy.** That's the Lorenz default's grain. Raise Count, Exposure or Glow.

**Palette and Hue do nothing on the Over.** Colour By is Clip, which takes the clip's colours.
Pick Speed, Depth, Lobe or Age.

**The Over's swarm is invisible over the clip.** Composite Over with Colour By Clip paints the
cloud in the clip's own colours, on the clip. Use Swarm Only or Reveal, or another Colour By.

**Changing Count did nothing.** It copies the points already there; the difference shows as
the cloud runs. At Speed 0 it never shows.

**The frame rate drops after a Reset, or at 4M.** See Performance above.

**The plugin draws nothing.** That's what a shader that won't compile looks like. The log has
the error:

```
macOS    ~/Library/Logs/lorenz/lorenz.YYYY-MM-DD.log
Windows  %LOCALAPPDATA%\lorenz\logs\lorenz.YYYY-MM-DD.log
```

---

## Known limits

- **Nine systems and 23 parameter sets**, fixed: no typed-in equations, no 3-D maps, no
  audio drive.
- **Speed drops steps past its cap a frame**, so a host that stalls runs slower, not faster.
- **A long run diverges with frame timing**: two runs of the same settings agree in shape and
  statistics, not point for point. A Reset is the same every time.
- **The motion steering is measured** (per second, and the lag's curve), but not tuned on a
  live camera.
- **Never in front of a live camera**, never in Avenue, never through a whole show.
- **No presets, no browser demo**, and no OpenFX version.
- **The inspector shows slider positions** for some controls; this guide gives the ranges.

---

## About

The last group, **About**, has the plugin's name, version, licence and maker, and buttons that
open the project page, this user guide, the source on GitHub and the support page in your
browser.

## Links

- Project page: [stoatworks-labs.com/software/lorenz](https://stoatworks-labs.com/software/lorenz/)
- Source: [github.com/stoatworks-labs/lorenz](https://github.com/stoatworks-labs/lorenz)
- User guide: [stoatworks-labs.com/software/lorenz/guide](https://stoatworks-labs.com/software/lorenz/guide/)

## Reporting something

If something's wrong, shout at
[github.com/stoatworks-labs/lorenz/issues](https://github.com/stoatworks-labs/lorenz/issues).
A screenshot, which plugin, the Shape, Count, Colour By and Palette, and the log are usually
enough.
