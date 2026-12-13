#!/usr/bin/env python3
"""Move every parameter of both plugins and fail if any made no difference.

**This is the only thing in the repo that catches a dead control**, and it is
not a theoretical risk. A GLSL uniform whose name does not match the C++ is
silently ignored -- `glGetUniformLocation` returns -1 and `glUniform` on -1 is
a documented no-op -- so a slider can be stone dead while everything compiles,
links, loads and renders. The measurement checks will not catch it: they only
exercise the settings they set themselves.

Both registrations are swept: SW Lorenz on its own defaults, SW Lorenz Over
on the harness's portrait (a lit head and shoulders against a graded wall --
structure at three scales, so Colour By Clip and Reveal have something to
show).

## The frozen context

Every render starts from the same place: 64k points warmed 20 model seconds
past their seed (`--warm 20`), then 3 frames at 60 fps with Speed 0 and Orbit
0.
Nothing moves unless the control under test moves it, so the noise floor is
zero and "the same picture" means bit for bit -- the harness is
deterministic, chaos and all.

## The context table

Some controls only act when something else is true, by design: the Morph
needs two different Shapes, Shape B acts through the Morph, the syncs need a
host's beat and frames to cross a bar, Orbit and Trail need time to pass (and
Trail a moving cloud), Glow Radius needs Glow, the Over's motion controls need
a clip that moves, and Mix needs the Composite that mixes. In the Over,
whose points take the clip's colour and whose ground is the clip, Palette and
Hue need Colour By Speed and Background needs Swarm Only. The table says
what each needs. It was checked by emptying it once (`--no-context`): the
controls that then go dead are exactly the ones the table names, and AGENTS.md
lists them.

Usage::

    tools/sweep.py [--build BUILD_DIR] [--verbose] [--no-context]
"""

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile
import zlib

REPO = pathlib.Path(__file__).resolve().parent.parent

BASE = ["--warm", "20", "--set", "Speed=0", "--set", "Orbit=0.5", "--set", "Count=64k"]

# What else has to be true for a parameter to be able to do anything: --set
# lines, then raw harness arguments.
CONTEXT = {
    "Shape B":     (["Morph=0.5"], []),
    "Morph":       (["Shape A=Lorenz", "Shape B=Aizawa"], []),
    # A bar every 2 s at 120 BPM: 150 frames cross one.
    "Morph Sync":  (["Shape B=Aizawa"], ["--beat", "--frames", "150"]),
    "Orbit Sync":  ([], ["--beat", "--frames", "150"]),
    "Orbit":       ([], ["--frames", "30"]),
    "Trail":       (["Speed=0.5"], ["--frames", "30"]),
    "Glow Radius": (["Glow=0.6"], []),
}

OVER_CONTEXT = {
    # The clip's motion: the portrait sways once a second.
    "Motion to Morph": (["Shape B=Aizawa", "Motion Gain=0.9"], ["--moving", "--frames", "30"]),
    "Motion to Speed": (["Speed=0.5", "Motion Gain=0.9"], ["--moving", "--frames", "30"]),
    "Motion Gain":     (["Shape B=Aizawa", "Motion to Morph=1"], ["--moving", "--frames", "30"]),
    "Motion Lag":      (["Shape B=Aizawa", "Motion to Morph=1", "Motion Gain=0.9"], ["--moving", "--frames", "30"]),
    "Mix":             (["Composite=Over"], []),
    # The Over paints by the clip: the palette and its hue act when the
    # points take a palette colour, and the ground shows only without a clip.
    "Palette":         (["Colour By=Speed"], []),
    "Hue":             (["Colour By=Speed"], []),
    "Background":      (["Composite=Swarm Only"], []),
}

# The values every non-option parameter is swept across. The awkward numbers
# are load-bearing: a parameter the picture is periodic in (an angle) can
# land 0, 0.5 and 1 on identical frames and report a working slider as dead.
SWEEP_VALUES = [0.0, 0.137, 0.611, 1.0]

# Option parameters are swept across their elements; --list names them.
SKIP_KINDS = {"event", "text"}


def read_png(path):
    """Decode our own writer's PNG to raw bytes: 8-bit RGBA, filter 0."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat = 8, b""
    while pos < len(data):
        length = int.from_bytes(data[pos:pos + 4], "big")
        if data[pos + 4:pos + 8] == b"IDAT":
            idat += data[pos + 8:pos + 8 + length]
        pos += 12 + length
    return zlib.decompress(idat)


def render(harness, out, over, settings, raw, verbose):
    args = [str(harness), "--out", str(out), "--size", "320x180"] + BASE
    if over:
        args.append("--over")
    args += raw
    for setting in settings:
        args += ["--set", setting]
    if verbose:
        print("   ", " ".join(args))
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"lztest failed: {result.stderr.strip()}")
    return read_png(out)


LIST_LINE = re.compile(r"^(\d+)\s+(.{16})\s+(\S+)\s+(\S+)(?:\s+.*?)?(?:\s+\((.*)\))?$")


def parameters(harness, over):
    """(name, kind, option count) for every parameter, in host order, up to
    the About block (a text line and link buttons that never touch a pixel)."""
    args = [str(harness), "--list"] + (["--over"] if over else [])
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"lztest --list failed: {result.stderr.strip()}")
    found = []
    for line in result.stdout.splitlines()[1:]:
        m = LIST_LINE.match(line)
        if not m:
            raise RuntimeError(f"cannot read --list line: {line!r}")
        name, kind = m.group(2).strip(), m.group(3)
        if name == "About":
            break
        options = len(m.group(5).split(", ")) if m.group(5) else 0
        found.append((name, kind, options))
    return found


def sweep(harness, over, use_context, verbose, tmp):
    label = "SW Lorenz Over" if over else "SW Lorenz"
    dead, checked = [], 0
    for name, kind, options in parameters(harness, over):
        if kind in SKIP_KINDS:
            continue
        settings, raw = [], []
        if use_context:
            table = dict(CONTEXT)
            if over:
                table.update(OVER_CONTEXT)
            settings, raw = table.get(name, ([], []))
        if kind == "option":
            values = list(range(options))
        else:
            values = SWEEP_VALUES
        frames = [render(harness, tmp / "sweep.png", over, settings + [f"{name}={v}"], raw, verbose)
                  for v in values]
        checked += 1
        if all(f == frames[0] for f in frames[1:]):
            dead.append(f"{name} ({kind})")
            print(f"  DEAD {label}: {name}")
        elif verbose:
            print(f"  ok   {label}: {name}")
    return checked, dead


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--no-context", action="store_true",
                        help="sweep with the context table emptied, to check the table")
    args = parser.parse_args()

    harness = pathlib.Path(args.build)
    harness = (harness if harness.is_absolute() else REPO / harness) / "lztest"
    if not harness.exists():
        print(f"no lztest at {harness} -- build first", file=sys.stderr)
        return 2

    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for over in (False, True):
            label = "SW Lorenz Over" if over else "SW Lorenz"
            checked, dead = sweep(harness, over, not args.no_context, args.verbose, tmp)
            if dead:
                failed = True
                print(f"sweep {label}: {checked} parameters, {len(dead)} made no difference:")
                for entry in dead:
                    print(f"  - {entry}")
            else:
                print(f"sweep {label}: {checked} parameters, all live")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
