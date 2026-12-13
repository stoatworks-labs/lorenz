#pragma once

#include "StoatworksAboutLinks.h"

#include <string>
#include <vector>

/**
    The host's parameters, and what they mean in the model's units.

    Every ranged parameter the host sees is 0..1, because `SetParamInfo` clamps
    an `FF_TYPE_STANDARD` default into 0..1 before `SetParamRange` could widen
    it. The conversions live in Controls.cpp, one function per control, and
    both plugins use the same ones. Option parameters hold the element's index
    (an option's range reads back 0..1 whatever its count, so nothing here
    trusts the range).

    Units. A BOX is the unit box every attractor is normalised into (its
    largest half-side is 1). Time is WALL time: every rate here (Speed, Orbit,
    Trail, Motion Lag, the syncs) is per second of the host's clock, never per
    frame. Arena on this Mac renders at ~120 fps.
*/
namespace lorenz
{
/**
    Every control either plugin has, by what it is -- NOT by the index a host
    sees. Each plugin declares its own subset, densely, in the order of
    `HostOrder()`, with the About block LAST in both.

    Resolume stores a saved parameter by NAME, so the order here may change; a
    NAME may not. Option ELEMENTS are stored by index and are append-only.
*/
enum ParamId : unsigned int
{
	// -- Shape ---------------------------------------------------------------
	PT_SHAPE_A = 0,
	PT_SHAPE_B,
	PT_MORPH,
	PT_MORPH_SYNC,

	// -- Motion --------------------------------------------------------------
	PT_SPEED,
	PT_COUNT,
	PT_RESET,
	PT_SEED_SIZE,

	// -- Camera --------------------------------------------------------------
	PT_YAW,
	PT_PITCH,
	PT_ZOOM,
	PT_ORBIT,
	PT_ORBIT_SYNC,

	// -- Look ----------------------------------------------------------------
	PT_COLOUR_BY,
	PT_PALETTE,
	PT_HUE,
	PT_EXPOSURE,
	PT_TRAIL,
	PT_POINT_SIZE,
	PT_GLOW,
	PT_GLOW_RADIUS,
	PT_BACKGROUND,
	PT_GRAIN,

	// -- Clip (the Over only) ------------------------------------------------
	PT_COMPOSITE,
	PT_MIX,
	PT_MOTION_MORPH,
	PT_MOTION_SPEED,
	PT_MOTION_GAIN,
	PT_MOTION_LAG,

	// -- The Stoatworks About block: a text line, then one button per link.
	PT_ABOUT_TEXT,
	PT_COUNT_ALL = PT_ABOUT_TEXT + 1 + stoatworks::about::kButtonCount
};

/// The ids a plugin declares, in the order the host sees them.
const std::vector< unsigned int >& HostOrder( bool effect );
const char* GroupOf( unsigned int id );
const char* NameOf( unsigned int id );

//---------------------------------------------------------------------------
// The options. Append-only: a composition stores the element's index.
//---------------------------------------------------------------------------

/// Shape A and Shape B: the presets of Model.cpp, by name.
int ShapeCount();
const char* ShapeName( int index );

enum class Sync
{
	Off = 0,
	Bars1,
	Bars2,
	Bars4,
	Bars8,
	Count
};
const char* SyncName( int index );
/// The period in bars (0 for Off).
int SyncBars( int index );

enum class ColourBy
{
	Speed = 0,///< |f(x)| along the flow, against the attractor's mean
	Depth,    ///< nearness to the camera
	Lobe,     ///< the angle about the vertical axis (a map: in its plane)
	Age,      ///< model time since the point was (re)born
	Clip,     ///< the Over only: the clip's colour at the landed pixel
	Count
};
int ColourByCount( bool effect );
const char* ColourByName( int index );

enum class Palette
{
	Bone = 0,
	Ember,
	Ice,
	Verdigris,
	Rose,
	Mono,
	Count
};
const char* PaletteName( int index );
struct Rgb
{
	float r, g, b;
};
/// Three stops for the points (t = 0, 0.5, 1) and two for a gradient ground.
struct PaletteStops
{
	Rgb low, mid, high;
	Rgb groundBottom, groundTop;
};
PaletteStops Stops( int palette );

enum class Background
{
	Black = 0,
	Gradient,///< the palette's two ground tones, bottom to top
	Count
};
const char* BackgroundName( int index );

enum class Composite
{
	Over = 0,  ///< the cloud over the clip
	Reveal,    ///< the clip times the cloud's tone-mapped density: a torch
	SwarmOnly, ///< the cloud alone, on the ground
	Count
};
const char* CompositeName( int index );

/// Count: points, as power-of-two textures.
int CountOptions();
const char* CountName( int index );
void CountGrid( int index, int& width, int& height );

int OptionIndex( float value, int count );

//---------------------------------------------------------------------------
// The mappings. Each Param... is the inverse of its ...FromParam, for the
// defaults and the harness.
//---------------------------------------------------------------------------

/// Morph: 0 (Shape A) to 1 (Shape B).
double MorphFromParam( float v );
/// Speed: 0 to 4x, square-law (1x at 0.5). Model time a second is this times
/// the system's own time scale (Model.h).
constexpr double kMaxSpeed = 4.0;
double SpeedFromParam( float v );
float ParamFromSpeed( double speed );
/// The most steps one frame takes, per state; the rest is dropped.
constexpr int kMaxStepsPerFrame = 256;
/// Seed Size: the seed ball's radius, 1e-4 to 0.3 box units, geometric.
double SeedSizeFromParam( float v );
float ParamFromSeedSize( double box );
/// Yaw: -180 to 180 degrees. Pitch: -85 to 85 degrees.
double YawFromParam( float v );
float ParamFromYaw( double degrees );
double PitchFromParam( float v );
float ParamFromPitch( double degrees );
/// Zoom: 0.25 to 4, geometric: the focal length's multiple.
double ZoomFromParam( float v );
float ParamFromZoom( double zoom );
/// Orbit: -90 to 90 degrees a second, signed square-law (0 at 0.5).
constexpr double kMaxOrbit = 90.0;
double OrbitFromParam( float v );
float ParamFromOrbit( double degreesPerSecond );
/// Hue: 0 to 360 degrees of hue rotation.
double HueFromParam( float v );
/// Exposure: 0.01 to 10, geometric. out = 1 - exp( -Exposure * density ).
double ExposureFromParam( float v );
float ParamFromExposure( double exposure );
/// Trail: 0 to 10 seconds, square-law: the accumulation's time constant.
constexpr double kMaxTrail = 10.0;
double TrailFromParam( float v );
float ParamFromTrail( double seconds );
/// Point Size: 1 to 4 pixels.
double PointSizeFromParam( float v );
float ParamFromPointSize( double pixels );
/// Glow: 0 to 1. Glow Radius: 0.002 to 0.05 frame heights, geometric.
double GlowFromParam( float v );
double GlowRadiusFromParam( float v );
float ParamFromGlowRadius( double heights );
/// Grain: 0 to 1, film grain's amplitude (0.12 in levels at 1).
double GrainFromParam( float v );
/// Mix: 0 (the clip, exactly) to 1.
double MixFromParam( float v );
/// Motion to Morph, Motion to Speed: 0 to 1.
double MotionAmountFromParam( float v );
/// Motion Gain: the steering is clamp( energy * gain, 0, 1 ), energy in mean
/// luma change a SECOND. 0.05 to 50, geometric.
double MotionGainFromParam( float v );
float ParamFromMotionGain( double gain );
/// Motion Lag: 0 to 2 seconds, square-law: the energy's time constant.
double MotionLagFromParam( float v );
float ParamFromMotionLag( double seconds );

/// What the host shows in the slider instead of a bare 0..1, where the value
/// has a unit. Empty when it has none.
std::string DisplayOf( unsigned int id, float value );

} // namespace lorenz
