# Attributions

lorenz is built on other people's work. This file lists what that work is,
who did it, and what it is doing here.

> **Provisional.** Across the fleet this file is generated from master lists in
> `stoatworks-backend` by `scripts/sync-attributions.py`. lorenz is not yet
> registered there, so this copy is hand-written. Registering it and re-running
> the sync is the fix.

## Third-party code this project uses

### Resolume FFGL SDK

<https://github.com/resolume/ffgl>
Licence: BSD-3-Clause
Copyright: FreeFrame

Vendored as a git submodule at `external/ffgl`, pinned to `b1afaf9`.

The plugin ABI itself. An FFGL plugin is defined by this SDK's headers -- there
is no other way to be loadable by Resolume Arena and Avenue.

### GLEW -- the OpenGL Extension Wrangler Library

<https://github.com/nigels-com/glew>
Licence: BSD-3-Clause (with Mesa 3-D and Khronos components)
Copyright: Milan Ikits, Marcelo E. Magallon and Lev Povalahev

Windows only, from vcpkg, statically linked. macOS uses the system OpenGL
framework instead.

### zlib

<https://zlib.net>
Licence: zlib
Copyright: Jean-loup Gailly and Mark Adler

Ships with macOS. The offline harness links it to deflate and inflate PNGs.
Nothing in the shipped plugins uses it.

## Work from elsewhere in the fleet

### coralline, fanfold, honeydew, isohypse

<https://github.com/stoatworks-labs>
Licence: MIT
Copyright: Stoatworks Labs

`PassBuffer`, `GLState.h`, `Diag`, the About block, the harness plumbing (PNG
writer, rig, `--list`/`--set`, `--pipe`/`--film`/`--script`), `tools/sweep.py`,
`tools/verify.sh`, `tools/mutate.sh`, `tools/glslc.sh`, the CMake, the
workflows and `scripts/release-lib.sh`, by way of coralline and fanfold; the
fixed-step accumulator (`PlanSteps`) and the host-clock unit vote from
coralline; the two-registration shape from isohypse and coralline.

## Test material

### Shop74/NoHopeJustFear_44.mov

Ships with Resolume Arena 7 in its `media/Shop74` folder. One frame, 4 s in,
exported with ffmpeg to `docs/clips/NoHopeJustFear_44-4s.png` (1280x720), is
the clip under SW Lorenz Over in four gallery images. Copyright its authors;
used here only to show the effect on real footage.

## Method

Described in papers and on public pages, not copied from anyone's source:

- **The systems.** E. N. Lorenz, "Deterministic Nonperiodic Flow", *J. Atmos.
  Sci.* 20 (1963); O. E. Rössler, *Phys. Lett. A* 57 (1976); R. Thomas, *Int. J.
  Bifurcation and Chaos* 9 (1999); Y. Aizawa's system in Langford's standard
  form; Halvorsen's cyclically symmetric system; the Dadras
  (S. Dadras and H. R. Momeni, *Phys. Lett. A* 373, 2009) and Chen (G. Chen and
  T. Ueta, *Int. J. Bifurcation and Chaos* 9, 1999) systems in their standard
  parameter sets; the Clifford and Peter de Jong maps as catalogued by Paul
  Bourke (<https://paulbourke.net/fractals/>), with the parameter sets named in
  the README.
- **The checks.** Classical fourth-order Runge-Kutta as the reference; the
  Benettin et al. (1980) renormalisation for the largest Lyapunov exponent, and
  the variational (tangent-space) method as a second reference; published
  exponents from J. C. Sprott, *Chaos and Time-Series Analysis* (2003), Wolf,
  Swift, Swinney and Vastano, *Physica D* 16 (1985), and Lü and Chen, *Int. J.
  Bifurcation and Chaos* 12 (2002). The Lorenz identity β⟨z⟩ = ⟨x²⟩ on the
  attractor.
- **The render.** Additive splats with a (1 − r²/R²)² kernel; the tone map
  1 − exp(−E·d); Rec. 709 luma; separable Gaussian blur; PCG hashing
  (M. E. O'Neill, 2014) for the seeds; Rodrigues' rotation about the grey axis
  for Hue.

## Getting this wrong

If your work is here and the description is inaccurate, the licence is wrong, or
you would rather not be listed -- open an issue and it will be fixed.
