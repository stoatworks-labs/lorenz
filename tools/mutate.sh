#!/usr/bin/env bash
#
# Mutation testing: change ONE character of the shipped code and require that
# a check fails. A check that still passes against a mutant was not looking
# at the code it claims to cover -- and a harness that compiled its own copy
# of the shaders would pass every GLSL mutant here.
#
# Each mutant is a copy of the tree in a temporary directory (the FFGL SDK is
# symlinked, not copied), built arm64-only, with only the named check run,
# under a time limit: a mutant that hangs the GPU or loops is a failure of the
# mutant run, reported, never a pass.
#
#     tools/mutate.sh
#
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# A time limit per check. GNU timeout is not on stock macOS; coreutils'
# gtimeout (Homebrew or MacPorts) is, and without either the checks run
# unbounded and say so.
LIMIT=180
TIMEOUT=""
for candidate in timeout gtimeout /opt/homebrew/bin/gtimeout /opt/local/bin/gtimeout; do
	if command -v "$candidate" >/dev/null 2>&1; then
		TIMEOUT="$candidate"
		break
	fi
done
[[ -n "$TIMEOUT" ]] || printf 'no timeout/gtimeout: the mutants run without a time limit\n'

# file | the exact text | its one-character mutant | the check that must fail | what it is
MUTANTS=(
	"source/Shaders.cpp|X * ( p[ 1 ] - Z ) - Y|X * ( p[ 1 ] + Z ) - Y|--rk4|GLSL: Lorenz's dy/dt with z added, - -> +"
	"source/Shaders.cpp|vec3 k2 = evaluate( System, P, x + HalfH * k1 );|vec3 k2 = evaluate( System, P, x - HalfH * k1 );|--rk4|GLSL: RK4's second stage stepped backwards, + -> -"
	"source/Shaders.cpp|return ( t - norm.xyz ) * norm.w;|return ( t + norm.xyz ) * norm.w;|--bounds|GLSL: the centre added, not taken away, - -> +"
	"source/Shaders.cpp|ndc.x *= Raster.y / Raster.x;|ndc.x *= Raster.y / Raster.y;|--camera|GLSL: no aspect correction, x -> y"
	"source/Shaders.cpp|float k    = ( 1.0 - r2 ) * ( 1.0 - r2 ) * Gain;|float k    = ( 1.0 - r2 ) * ( 2.0 - r2 ) * Gain;|--count|GLSL: the splat kernel's mass wrong, 1 -> 2"
	"source/Shaders.cpp|colour = texelFetch( ClipIn, at, 0 ).rgb;|colour = texelFetch( ClipIn, at, 0 ).rbb;|--paint|GLSL: the clip's green read from its blue, g -> b"
	"source/Shaders.cpp|fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgb|fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgg|--mix0|GLSL: the clip's blue read from its green, b -> g"
	"source/Shaders.cpp|( hi.x - lo.x ) * ( hi.y - lo.y )|( hi.x - lo.x ) * ( hi.y + lo.y )|--motion|GLSL: the luma cell's area wrong, - -> +"
	"source/Lorenz.cpp|out[ i ] = ( 1.0 - t ) * a.p[ i ] + t * b.p[ i ];|out[ i ] = ( 1.0 + t ) * a.p[ i ] + t * b.p[ i ];|--morph|C++: the same-system morph overshoots, - -> +"
	"source/Lorenz.cpp|const double step = now - lastNow;|const double step = now + lastNow;|--fps|C++: the frame's time a sum, not a difference, - -> +"
	"source/Lorenz.cpp|: mean / dt;|: mean * dt;|--motion|C++: motion energy times the frame time, not over it, / -> *"
	"source/Lorenz.cpp|( 1.0 - std::exp( -dt / lag ) )|( 1.0 - std::exp( +dt / lag ) )|--motion|C++: Motion Lag's smoothing grows, - -> +"
	"source/Lorenz.cpp|std::fmod( whole, 2.0 ) == 0.0 ? f : 1.0 - f;|std::fmod( whole, 2.0 ) != 0.0 ? f : 1.0 - f;|--sync|C++: the ping-pong starts at B, = -> !"
	"source/Lorenz.cpp|orbitTotal += dt * orbitRate;|orbitTotal -= dt * orbitRate;|--camera|C++: the orbit runs backwards, + -> -"
	"source/Lorenz.cpp|std::exp( -dt / trail )|std::exp( +dt / trail )|--trail|C++: the trail grows instead of fading, - -> +"
	"source/Model.cpp|owed += seconds * stepsPerSecond;|owed -= seconds * stepsPerSecond;|--fps|C++: the steps owed run down, + -> -"
)

caught=0
for entry in "${MUTANTS[@]}"; do
	IFS='|' read -r file original mutant check what <<<"$entry"
	tree="$WORK/tree"
	rm -rf "$tree"
	mkdir -p "$tree/external"
	cp -R "$REPO/source" "$REPO/tools" "$REPO/cmake" "$REPO/CMakeLists.txt" "$tree/"
	ln -s "$REPO/external/ffgl" "$tree/external/ffgl"

	python3 - "$tree/$file" "$original" "$mutant" <<'PY'
import sys, pathlib
path, original, mutant = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3]
text = path.read_text()
if text.count(original) != 1:
    sys.exit(f"mutation target found {text.count(original)} times in {path}: '{original}'")
if sum(a != b for a, b in zip(original, mutant)) != 1 or len(original) != len(mutant):
    sys.exit("a mutant must differ by exactly one character")
path.write_text(text.replace(original, mutant))
PY

	printf '\n== mutant: %s\n' "$what"
	cmake -S "$tree" -B "$tree/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 >/dev/null
	if ! cmake --build "$tree/build" --target lztest -j"$(sysctl -n hw.ncpu)" >"$WORK/build.log" 2>&1; then
		# A mutant the compiler refuses is not one a check caught.
		printf '   FAIL  the mutant does not build -- pick one the compiler accepts\n'
		continue
	fi
	status=0
	if [[ -n "$TIMEOUT" ]]; then
		"$TIMEOUT" "$LIMIT" "$tree/build/lztest" "$check" >"$WORK/log" 2>&1 || status=$?
	else
		"$tree/build/lztest" "$check" >"$WORK/log" 2>&1 || status=$?
	fi
	if [[ "$status" -eq 0 ]]; then
		printf '   FAIL  %s still PASSES -- the check does not cover this code\n' "$check"
	elif [[ "$status" -eq 124 ]]; then
		printf '   FAIL  %s ran past %d s against the mutant -- a hang, not a catch\n' "$check" "$LIMIT"
	else
		printf '   ok    %s fails against the mutant:\n' "$check"
		{ grep -E '^  FAIL' "$WORK/log" || true; } | head -2 | cut -c1-160 | sed 's/^/        /'
		caught=$(( caught + 1 ))
	fi
done

printf '\nmutants: %d, caught: %d\n' "${#MUTANTS[@]}" "$caught"
[[ "$caught" -eq "${#MUTANTS[@]}" ]]
