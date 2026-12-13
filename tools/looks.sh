#!/usr/bin/env bash
#
# Render the looks in docs/looks/ with the harness: the real plugin, offline.
# The --set lines here are the ones the README lists. Each runs the model
# --warm model seconds past the first frame, so the picture is the attractor
# filled, not its seed.
#
#     tools/looks.sh [BUILD_DIR]
#
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LZTEST="${1:-$REPO/build}/lztest"
OUT="$REPO/docs/looks"
CLIP="$REPO/docs/clips/NoHopeJustFear_44-4s.png"
mkdir -p "$OUT"

look() {
	local name="$1" size="$2" warm="$3"
	shift 3
	local args=( --warm "$warm" )
	local setting
	for setting in "$@"; do
		case "$setting" in
			--*|/*) args+=( "$setting" ) ;;
			[0-9]*) args+=( "$setting" ) ;;
			*)      args+=( --set "$setting" ) ;;
		esac
	done
	"$LZTEST" --size "$size" --frames 3 --out "$OUT/$name.png" "${args[@]}" >/dev/null
	printf '   %-28s %s\n' "$name.png" "$size"
}

# SW Lorenz, the source: its defaults (Lorenz, Colour By Speed, Ember).
look defaults                1280x720 60

# Every system, from a Seed Size of 0.3 so the slow ones fill in the warm-up.
look lorenz                  1280x720 60   "Seed Size=1" "Yaw=0.5" "Pitch=0.5" "Palette=Bone"
look aizawa                  1280x720 400  "Shape A=Aizawa" "Seed Size=1" "Pitch=0.6" "Palette=Ice"
look thomas-maze             1280x720 20000 "Shape A=Thomas Maze" "Count=256k" "Seed Size=1" "Palette=Verdigris" "Colour By=Lobe"
look thomas                  1280x720 3000 "Shape A=Thomas" "Seed Size=1" "Palette=Bone"
look halvorsen               1280x720 200  "Shape A=Halvorsen" "Seed Size=1" "Palette=Rose"
look rossler                 1280x720 400  "Shape A=Rossler" "Seed Size=1" "Pitch=0.75" "Palette=Ember"
look dadras                  1280x720 200  "Shape A=Dadras" "Seed Size=1" "Palette=Ice"
look chen                    1280x720 60   "Shape A=Chen" "Seed Size=1" "Palette=Mono"
look clifford-silk           1280x720 200  "Shape A=Clifford Veil" "Palette=Bone" "Colour By=Lobe" "Exposure=0.35"
look clifford                1280x720 200  "Shape A=Clifford" "Palette=Ice"
look de-jong                 1280x720 200  "Shape A=De Jong Wing" "Palette=Rose"

# Colour By, on Lorenz.
look colour-depth            1280x720 60   "Seed Size=1" "Colour By=Depth" "Palette=Ice"
look colour-lobe             1280x720 60   "Seed Size=1" "Colour By=Lobe" "Palette=Verdigris"
look colour-age              1280x720 60   "Colour By=Age" "Palette=Rose"

# The Morph halfway, Lorenz to Aizawa; a Trail; the gradient ground.
look morph-lorenz-aizawa     1280x720 200  "Seed Size=1" "Shape B=Aizawa" "Morph=0.5" "Palette=Bone"
look trail                   1280x720 60   "Seed Size=1" "Shape A=Halvorsen" "Trail=0.5" "Speed=0.6" "Count=64k" --frames 300
look gradient-ground         1280x720 60   "Seed Size=1" "Shape A=Chen" "Background=Gradient" "Palette=Verdigris"

# SW Lorenz Over, on the harness's synthetic portrait (made in code, see
# portrait() in tools/lztest/main.cpp), then on a frame of Resolume's own
# Shop74/NoHopeJustFear_44.mov (4 s in, exported with ffmpeg to
# docs/clips/NoHopeJustFear_44-4s.png).
look over-portrait-input     1280x720 60   --frames 120 --over "Mix=0"
look over-portrait           1280x720 60   --frames 120 --over "Seed Size=1"
look over-portrait-reveal    1280x720 60   --frames 120 --over "Seed Size=1" "Composite=Reveal" "Shape A=Halvorsen"
look over-portrait-palette   1280x720 60   --frames 120 --over "Seed Size=1" "Composite=Over" "Colour By=Speed" "Palette=Ice"
look over-skulls-input       1280x720 60   --frames 120 --over --clip "$CLIP" "Mix=0"
look over-skulls             1280x720 60   --frames 120 --over --clip "$CLIP" "Seed Size=1"
look over-skulls-reveal      1280x720 200  --frames 120 --over --clip "$CLIP" "Seed Size=1" "Composite=Reveal" "Shape A=Halvorsen" "Zoom=0.7"
look over-skulls-over        1280x720 60   --frames 120 --over --clip "$CLIP" "Seed Size=1" "Composite=Over" "Colour By=Speed" "Palette=Ice"
