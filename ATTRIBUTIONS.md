# Attributions

Lorenz is built on other people's work. This file lists what that work is, who did
it, and what it is doing here.

It is generated — the master lists live in the `stoatworks-backend` repo and are
pushed out by `scripts/sync-attributions.py`. Edit it there, not here.

## Code we derived from other people's work

Someone else solved this first, and this project would not exist in its current form without their work.

### The plugins' shape, the harness and the tooling — Stoatworks coralline, fanfold, honeydew and isohypse

<https://github.com/stoatworks-labs/coralline>  
Licence: MIT  
Copyright: Stoatworks Labs

The pass buffers, GL state guard, log, About block, the harness plumbing (PNG writer, rig, --list/--set, --pipe/--film/--script), tools/sweep.py, tools/verify.sh, tools/mutate.sh, tools/glslc.sh, the CMake, the CI and release workflows and scripts/release-lib.sh come by way of coralline and fanfold; the fixed-step accumulator and the host-clock unit vote from coralline (honeydew's before it); two registrations on one core from isohypse and coralline. All adapted.

## Third-party code this project uses

Libraries, SDKs and frameworks the project is built on or bundles.

### Resolume FFGL SDK

<https://github.com/resolume/ffgl>  
Licence: BSD-3-Clause  
Copyright: FreeFrame

Vendored as a git submodule at external/ffgl (third_party/ffgl in oxbow).

The plugin ABI itself. An FFGL effect or source is defined by this SDK's headers — there is no other way to be loadable by Resolume Arena and Avenue.

### GLEW — the OpenGL Extension Wrangler Library

<https://github.com/nigels-com/glew>  
Licence: BSD-3-Clause (with Mesa 3-D and Khronos components)  
Copyright: Milan Ikits, Marcelo E. Magallon and Lev Povalahev

Arrives inside the FFGL submodule at external/ffgl/deps/glew-2.1.0. Not fetched separately.

Resolves OpenGL entry points on Windows, where the system headers stop at OpenGL 1.1.

### libpng

<http://www.libpng.org/pub/png/libpng.html>  
Licence: PNG Reference Library License (libpng)  
Copyright: the PNG Reference Library authors

Arrives inside the FFGL submodule, under the SDK's CustomThumbnail sample.

Part of the upstream SDK tree rather than something these plugins call directly — listed because it is present in the checkout.

## Data this project ships

Measurements made by other people and carried inside the product. Each is credited the way its publisher asks, and where a licence requires its attribution to travel with the data, that text is reproduced here.

### Shop74/NoHopeJustFear_44.mov, from Resolume Arena 7's demo media — Shop74, as bundled with Resolume Arena

<https://resolume.com>  
Licence: Demo media shipped with Resolume Arena; used here only to show the effect on real footage  
Copyright: Its authors

One frame, 4 s in, exported to docs/clips/NoHopeJustFear_44-4s.png (1280x720), is the clip under SW Lorenz Over in four of the README's gallery images.

## Inspirations

What this set out to be. No code, assets or binaries from any of these were used or examined — the debt is to the idea.

### Paul Bourke's catalogue of the Clifford and Peter de Jong maps

<https://paulbourke.net/fractals/>

The maps' equations and the named parameter sets (Fan, Veil, Knot; Wing, Scroll, Smoke) were read from the catalogue's descriptions and pictures. No source was consulted.

## Standards and published specifications

What the implementation is measured against.

- **The attractors, in their published forms** — E. N. Lorenz, "Deterministic Nonperiodic Flow", J. Atmos. Sci. 20 (1963); O. E. Rössler, Phys. Lett. A 57 (1976); R. Thomas, Int. J. Bifurcation and Chaos 9 (1999); Aizawa's system in Langford's form; Halvorsen's cyclically symmetric system; Dadras and Momeni, Phys. Lett. A 373 (2009); Chen and Ueta, Int. J. Bifurcation and Chaos 9 (1999). lztest --rk4 holds one point of each to a double-precision reference.
- **Classical fourth-order Runge-Kutta** — Every flow is stepped by RK4 at a fixed step; lztest --offline requires h·‖J‖_F < 2 against RK4's stability limit of 2.785 for every shape.
- **Largest Lyapunov exponents (Benettin et al. 1980) and their published values** — lztest --lyapunov measures each attractor's exponent from 2048 GPU point pairs and holds it to a CPU run and to J. C. Sprott, Chaos and Time-Series Analysis (2003), Wolf, Swift, Swinney and Vastano, Physica D 16 (1985), and Lü and Chen (2002).
- **Rec. ITU-R BT.709 luma** — The Over's motion energy, the clip's luma change a second.
- **PCG hashing (M. E. O'Neill, 2014)** — The seed ball's points, a hashed counter rather than rand().

## Getting this wrong

If your work is here and the description is inaccurate, the licence is wrong, or you would rather not be listed — open an issue and it will be fixed.
