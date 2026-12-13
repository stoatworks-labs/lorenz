#pragma once

#include <initializer_list>
#include <string>

/**
    The passes, as GLSL source.

    The state is a pair of RGBA32F textures per SLOT, ping-ponged: one texel a
    point, xyz its position in the system's own coordinates, w its age (model
    time since it was born). Slot 0 runs Shape A's system (with the morphed
    parameters when B is the same system); slot 1 runs Shape B's system when
    it is a different one.

        seed      every point in the seed ball about the preset's start point
        step      Steps steps of RK4 (or iterations of a map) a point, in a
                  loop; a point that escapes or goes non-finite is reborn
        recount   the state into a new Count: old points kept, new ones copies
                  of old ones, nudged (chaos separates them in a second)
        point     the vertex shader of the splat: a point's drawn position
                  (normalised, morphed), the camera, its colour, its centre
        splat     the soft round splat, additive, gain-normalised to Count
        decay     nothing: the accumulation times a blend constant (Trail)
        tone      the accumulation tone-mapped into a layer, for the glow
        blur      a separable Gaussian, at half resolution (Glow)
        composite the layer over the ground (the source) or the clip (Over)
        luma      the Over: the clip's luma, exact box means, for motion

    The Over compiles point and composite with `LORENZ_OVER` defined.
    Every literal is under 15,000 bytes (MSVC C2026).
*/
namespace lorenz::shaders
{
extern const char* const kVersion;
extern const char* const kOverDefine;
extern const char* const kQuadVertex;
extern const char* const kHash;
extern const char* const kSystems;
extern const char* const kSeedFragment;
extern const char* const kStepFragment;
extern const char* const kRecountFragment;
extern const char* const kPointVertex;
extern const char* const kSplatFragment;
extern const char* const kDecayFragment;
extern const char* const kToneFragment;
extern const char* const kBlurFragment;
extern const char* const kCompositeFragment;
extern const char* const kLumaFragment;

/// kVersion, the Over's define when asked, then the pieces.
std::string Assemble( bool over, std::initializer_list< const char* > pieces );

} // namespace lorenz::shaders
