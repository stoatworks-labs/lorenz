#include "Shaders.h"

namespace lorenz::shaders
{
const char* const kVersion = "#version 410 core\n";

const char* const kOverDefine = "#define LORENZ_OVER 1\n";

const char* const kQuadVertex = R"(
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 uv;
void main()
{
	gl_Position = vPosition;
	uv          = vUV;
}
)";

//===========================================================================
// Integer hashing (the PCG output mix): exact in 32 bits on any GPU, never
// fract( sin( ... ) ). ball() is a uniform point in the unit ball (a disc for
// a map), from three hashes of the point's index and a salt.
//===========================================================================
const char* const kHash = R"(
uint pcg( uint v )
{
	uint state = v * 747796405u + 2891336453u;
	uint word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}

float hash01( uint index, uint salt )
{
	return float( pcg( index + pcg( salt ) ) ) * ( 1.0 / 4294967296.0 );
}

//Rejection from the cube (the square), so the seed is built of adds,
//multiplies and compares only: Apple's software renderer evaluates sin, cos
//and pow differently from one draw to the next (the same seed into two
//textures differed in the last bit), and a seed must be the same anywhere.
//Sixteen tries miss with probability 0.48^16 = 8e-6 (a disc 0.21^16); a miss
//takes the last try halved, still inside.
vec3 ball( uint index, uint salt, bool disc )
{
	vec3 q = vec3( 0.0 );
	for( uint k = 0u; k < 16u; ++k )
	{
		uint s = ( salt * 16u + k ) * 3u;
		q      = 2.0 * vec3( hash01( index, s + 1u ), hash01( index, s + 2u ), disc ? 0.5 : hash01( index, s + 3u ) ) - 1.0;
		if( dot( q, q ) <= 1.0 )
			return q;
	}
	return 0.5 * q;
}

//A seed: a ball (a map: a disc) about the start point. With Spin, turned
//to a random angle about the system's z axis as well: Aizawa turns every
//point about z at the same rate d, so a cloud seeded in a ball keeps its
//angle for ever, a lump going round, and never draws the sphere. Its seed
//is spread round the axis instead, its own (near) symmetry. The angle is a
//uniform direction in the disc, by rejection again (no sin or cos).
vec3 seedPoint( uint index, uint salt, vec3 start, float radius, bool disc, bool spin )
{
	vec3 p = start + radius * ball( index, salt, disc );
	if( spin )
	{
		vec3 d = ball( index, salt ^ 0x5bd1e995u, true );
		float r = length( d.xy );
		vec2 cs = r > 1.0e-3 ? d.xy / r : vec2( 1.0, 0.0 );
		p.xy    = vec2( cs.x * p.x - cs.y * p.y, cs.y * p.x + cs.x * p.y );
	}
	return p;
}
)";

//===========================================================================
// The systems: the same equations as Model.h's Evaluate(), in float. A flow
// returns f(x); a map returns F(x) with z = 0.
//
//   0 Lorenz    sigma rho beta
//   1 Aizawa    a b c d e f
//   2 Thomas    b
//   3 Halvorsen a
//   4 Rossler   a b c
//   5 Dadras    a b c d e
//   6 Chen      a b c
//   7 Clifford  a b c d   (a map)
//   8 De Jong   a b c d   (a map)
//===========================================================================
const char* const kSystems = R"(
vec3 evaluate( int s, float p[ 6 ], vec3 x )
{
	float X = x.x, Y = x.y, Z = x.z;
	if( s == 0 )
		return vec3( p[ 0 ] * ( Y - X ), X * ( p[ 1 ] - Z ) - Y, X * Y - p[ 2 ] * Z );
	if( s == 1 )
	{
		float r2 = X * X + Y * Y;
		return vec3( ( Z - p[ 1 ] ) * X - p[ 3 ] * Y,
		             p[ 3 ] * X + ( Z - p[ 1 ] ) * Y,
		             p[ 2 ] + p[ 0 ] * Z - Z * Z * Z * ( 1.0 / 3.0 ) - r2 * ( 1.0 + p[ 4 ] * Z ) + p[ 5 ] * Z * X * X * X );
	}
	if( s == 2 )
		return vec3( sin( Y ) - p[ 0 ] * X, sin( Z ) - p[ 0 ] * Y, sin( X ) - p[ 0 ] * Z );
	if( s == 3 )
		return vec3( -p[ 0 ] * X - 4.0 * Y - 4.0 * Z - Y * Y,
		             -p[ 0 ] * Y - 4.0 * Z - 4.0 * X - Z * Z,
		             -p[ 0 ] * Z - 4.0 * X - 4.0 * Y - X * X );
	if( s == 4 )
		return vec3( -Y - Z, X + p[ 0 ] * Y, p[ 1 ] + Z * ( X - p[ 2 ] ) );
	if( s == 5 )
		return vec3( Y - p[ 0 ] * X + p[ 1 ] * Y * Z, p[ 2 ] * Y - X * Z + Z, p[ 3 ] * X * Y - p[ 4 ] * Z );
	if( s == 6 )
		return vec3( p[ 0 ] * ( Y - X ), ( p[ 2 ] - p[ 0 ] ) * X - X * Z + p[ 2 ] * Y, X * Y - p[ 1 ] * Z );
	if( s == 7 )
		return vec3( sin( p[ 0 ] * Y ) + p[ 2 ] * cos( p[ 0 ] * X ), sin( p[ 1 ] * X ) + p[ 3 ] * cos( p[ 1 ] * Y ), 0.0 );
	return vec3( sin( p[ 0 ] * Y ) - cos( p[ 1 ] * X ), sin( p[ 2 ] * X ) - cos( p[ 3 ] * Y ), 0.0 );
}

bool isMapSystem( int s )
{
	return s >= 7;
}

//How fast a point moves: |f(x)| for a flow, |F(x) - x| for a map.
float speedOf( int s, float p[ 6 ], vec3 x )
{
	vec3 f = evaluate( s, p, x );
	return length( isMapSystem( s ) ? f - x : f );
}

//The drawn frame: Rx( tilt ) x, less the centre, times the scale.
vec3 normalised( vec3 x, vec4 norm, vec2 tiltCS )
{
	vec3 t = vec3( x.x, tiltCS.x * x.y - tiltCS.y * x.z, tiltCS.y * x.y + tiltCS.x * x.z );
	return ( t - norm.xyz ) * norm.w;
}
)";

//===========================================================================
// Seed: every point in the seed ball about the preset's start point. The
// salt is FIXED: a Reset is the same seed every time, so a Reset followed by
// a fixed model time is reproducible (coralline's lesson).
//===========================================================================
const char* const kSeedFragment = R"(
uniform ivec2 Grid;
uniform vec3 Start;
uniform float SeedRadius;  //system units
uniform int IsMap;
uniform int Spin;
out vec4 fragColour;

void main()
{
	ivec2 c    = ivec2( gl_FragCoord.xy );
	uint index = uint( c.y * Grid.x + c.x );
	fragColour = vec4( seedPoint( index, 0u, Start, SeedRadius, IsMap != 0, Spin != 0 ), 0.0 );
}
)";

//===========================================================================
// Step: Steps steps of classical RK4 at H (or iterations of a map), the same
// arithmetic order as Model.h's Step(). The age (w) counts model time. A
// point that leaves fifty boxes, or stops being a number, is reborn in the
// seed ball with a salt from the step count.
//===========================================================================
const char* const kStepFragment = R"(
uniform sampler2D State;
uniform ivec2 Grid;
uniform int System;
uniform float P[ 6 ];
uniform float H;
uniform float HalfH;
uniform float SixthH;
uniform int Steps;
uniform int Euler;       //the --negative model: forward Euler
uniform vec3 Start;
uniform float SeedRadius;
uniform vec4 Norm;
uniform vec2 TiltCS;
uniform uint StepSalt;
uniform int Spin;
out vec4 fragColour;

void main()
{
	ivec2 c = ivec2( gl_FragCoord.xy );
	vec4 s  = texelFetch( State, c, 0 );
	vec3 x  = s.xyz;
	float age = s.w;
	bool map  = isMapSystem( System );
	//Step by step, the escape test and the age too, so a frame's steps
	//cut into passes any way give the same state bit for bit.
	for( int i = 0; i < Steps; ++i )
	{
		if( map )
			x = evaluate( System, P, x );
		else if( Euler != 0 )
			x = x + H * evaluate( System, P, x );
		else
		{
			vec3 k1 = evaluate( System, P, x );
			vec3 k2 = evaluate( System, P, x + HalfH * k1 );
			vec3 k3 = evaluate( System, P, x + HalfH * k2 );
			vec3 k4 = evaluate( System, P, x + H * k3 );
			x       = x + SixthH * ( k1 + 2.0 * k2 + 2.0 * k3 + k4 );
		}
		age += H;
		vec3 n = normalised( x, Norm, TiltCS );
		//Written so a NaN fails it: every comparison with NaN is false.
		if( !( dot( n, n ) < 2500.0 ) )
		{
			uint index = uint( c.y * Grid.x + c.x );
			x          = seedPoint( index, StepSalt + uint( i ), Start, SeedRadius, map, Spin != 0 );
			age        = 0.0;
		}
	}
	fragColour = vec4( x, age );
}
)";

//===========================================================================
// Recount: a new Count keeps the cloud. Point i of the new grid is point i
// of the old one while there is one; beyond it, a copy of point (i mod old),
// nudged by Nudge in a hashed direction: chaos separates the copies.
//===========================================================================
const char* const kRecountFragment = R"(
uniform sampler2D Old;
uniform ivec2 OldGrid;
uniform ivec2 Grid;
uniform float Nudge;
uniform int IsMap;
out vec4 fragColour;

void main()
{
	ivec2 c    = ivec2( gl_FragCoord.xy );
	int index  = c.y * Grid.x + c.x;
	int count  = OldGrid.x * OldGrid.y;
	int from   = index % count;
	vec4 s     = texelFetch( Old, ivec2( from % OldGrid.x, from / OldGrid.x ), 0 );
	if( index >= count )
		s.xyz += Nudge * ball( uint( index ), 7u, IsMap != 0 );
	fragColour = s;
}
)";

//===========================================================================
// Point: one vertex a point, no attributes (gl_VertexID). The drawn
// position is the slot's normalised position, or with Blend the mix of both
// slots' (each in its own box); then the camera, a pinhole at Distance on
// +z looking at the origin, Focal the focal length in half frame heights.
// The colour value t is chosen by ColourMode and mixed the same way.
//===========================================================================
const char* const kPointVertex = R"(
uniform sampler2D StateA;
uniform sampler2D StateB;
uniform ivec2 Grid;
uniform int Blend;
uniform float MorphT;
uniform int SystemA;
uniform int SystemB;
uniform float PA[ 6 ];
uniform float PB[ 6 ];
uniform vec4 NormA;
uniform vec4 NormB;
uniform vec2 TiltA;
uniform vec2 TiltB;
uniform float MeanSpeedA;
uniform float MeanSpeedB;
uniform float AgeScaleA;  //model time a wall second, for Age
uniform float AgeScaleB;
uniform mat3 View;
uniform float Distance;
uniform float Focal;
uniform vec2 Raster;
uniform int ColourMode;   //0 Speed, 1 Depth, 2 Lobe, 3 Age, 4 Clip
uniform vec3 Low;
uniform vec3 Mid;
uniform vec3 High;
uniform mat3 HueTurn;
uniform float SpriteSize;
uniform int Exact;        //the --paint view: one pixel, at its centre
#ifdef LORENZ_OVER
uniform sampler2D ClipIn;
uniform int ClipFiltered; //the --negative model: a filtered read, off-centre
#endif

flat out vec2 vCentre;
flat out vec3 vColour;

float lobeOf( vec3 n, bool map )
{
	vec2 q = map ? n.xy : n.xz;
	float r = length( q );
	return r > 0.0 ? 0.5 + 0.5 * q.x / r : 0.5;
}

float colourT( int s, float p[ 6 ], vec3 x, float age, vec3 n, float meanSpeed, float ageScale )
{
	if( ColourMode == 0 )
		return clamp( speedOf( s, p, x ) / ( 2.0 * meanSpeed ), 0.0, 1.0 );
	if( ColourMode == 2 )
		return lobeOf( n, isMapSystem( s ) );
	if( ColourMode == 3 )
		return 1.0 - exp( -age / ( 8.0 * ageScale ) );
	return 0.0;
}

vec3 palette( float t )
{
	vec3 c = t < 0.5 ? mix( Low, Mid, 2.0 * t ) : mix( Mid, High, 2.0 * t - 1.0 );
	return max( HueTurn * c, vec3( 0.0 ) );
}

void main()
{
	ivec2 c = ivec2( gl_VertexID % Grid.x, gl_VertexID / Grid.x );
	vec4 sa = texelFetch( StateA, c, 0 );
	vec3 na = normalised( sa.xyz, NormA, TiltA );
	float t = colourT( SystemA, PA, sa.xyz, sa.w, na, MeanSpeedA, AgeScaleA );
	vec3 w  = na;
	if( Blend != 0 )
	{
		vec4 sb  = texelFetch( StateB, c, 0 );
		vec3 nb  = normalised( sb.xyz, NormB, TiltB );
		float tb = colourT( SystemB, PB, sb.xyz, sb.w, nb, MeanSpeedB, AgeScaleB );
		w        = ( 1.0 - MorphT ) * na + MorphT * nb;
		t        = ( 1.0 - MorphT ) * t + MorphT * tb;
	}
	vec3 eye = View * w;
	eye.z -= Distance;
	if( !( eye.z < -0.05 ) )
	{
		gl_Position  = vec4( 2.0, 2.0, 2.0, 1.0 );
		gl_PointSize = 1.0;
		vCentre      = vec2( -1.0e6 );
		vColour      = vec3( 0.0 );
		return;
	}
	vec2 ndc = Focal * eye.xy / -eye.z;
	ndc.x *= Raster.y / Raster.x;
	vec2 px = ( 0.5 * ndc + 0.5 ) * Raster;
	if( Exact != 0 )
	{
		px  = floor( px ) + 0.5;
		ndc = 2.0 * px / Raster - 1.0;
	}
	if( ColourMode == 1 )
		t = clamp( 0.5 + 0.5 * ( eye.z + Distance ), 0.0, 1.0 );
	vec3 colour = palette( t );
#ifdef LORENZ_OVER
	if( ColourMode == 4 )
	{
		ivec2 at = ivec2( floor( px ) );
		if( at.x >= 0 && at.y >= 0 && float( at.x ) < Raster.x && float( at.y ) < Raster.y )
		{
			if( ClipFiltered != 0 )
				colour = texture( ClipIn, ( px + 0.5 ) / Raster ).rgb;//half a pixel off
			else
				colour = texelFetch( ClipIn, at, 0 ).rgb;
		}
		else
			colour = vec3( 0.0 );
	}
#endif
	gl_Position  = vec4( ndc, 0.0, 1.0 );
	gl_PointSize = Exact != 0 ? 1.0 : SpriteSize;
	vCentre      = px;
	vColour      = colour;
}
)";

//===========================================================================
// Splat: a soft round bump (1 - r^2/R^2)^2 of radius R pixels, whose
// integral is pi R^2 / 3; Gain divides by it and by the Count, so the
// accumulation's alpha is a density whose mean over the frame does not
// depend on Count, Point Size or the raster. rgb carries colour times weight:
// the composite divides it back out.
//===========================================================================
const char* const kSplatFragment = R"(
flat in vec2 vCentre;
flat in vec3 vColour;
uniform float Radius;
uniform float Gain;
uniform int Exact;
out vec4 fragColour;

void main()
{
	if( Exact != 0 )
	{
		fragColour = vec4( vColour, 1.0 );
		return;
	}
	vec2 d   = gl_FragCoord.xy - vCentre;
	float r2 = dot( d, d ) / ( Radius * Radius );
	if( r2 >= 1.0 )
		discard;
	float k    = ( 1.0 - r2 ) * ( 1.0 - r2 ) * Gain;
	fragColour = vec4( vColour * k, k );
}
)";

//===========================================================================
// Decay: the accumulation times exp( -dt / Trail ), by the blend constant
// (GL_ZERO, GL_CONSTANT_COLOR). The fragment's value does not matter.
//===========================================================================
const char* const kDecayFragment = R"(
//The trail's fade, multiplied in by the blend (GL_ZERO, GL_SRC_COLOR). The
//factor comes from the shader as a float uniform rather than glBlendColor:
//the spec lets an implementation hold the blend constant at the colour
//buffer's precision, and the steady state of a still cloud is off by that
//error over 1 - f (1/72 at 144 fps with a 0.5 s Trail).
uniform float Decay;
out vec4 fragColour;
void main()
{
	fragColour = vec4( Decay );
}
)";

//===========================================================================
// Tone: the accumulation as a layer, premultiplied: colour times cover,
// cover = 1 - exp( -Exposure * density ). Only for the glow, which blurs it.
//===========================================================================
const char* const kToneFragment = R"(
uniform sampler2D Acc;
uniform float Exposure;
out vec4 fragColour;

void main()
{
	vec4 a      = texelFetch( Acc, ivec2( gl_FragCoord.xy ), 0 );
	float cover = 1.0 - exp( -Exposure * a.a );
	vec3 colour = a.a > 0.0 ? a.rgb / a.a : vec3( 0.0 );
	fragColour  = vec4( colour * cover, cover );
}
)";

//===========================================================================
// Blur: one axis of a separable Gaussian, Step apart in uv, Radius taps each
// side; the source is sampled linearly (the glow is a soft thing).
//===========================================================================
const char* const kBlurFragment = R"(
uniform sampler2D Source;
uniform vec2 Step;
uniform int Radius;
uniform float Sigma;
in vec2 uv;
out vec4 fragColour;

void main()
{
	vec4 sum   = vec4( 0.0 );
	float norm = 0.0;
	for( int i = -Radius; i <= Radius; ++i )
	{
		float w = exp( -0.5 * float( i * i ) / ( Sigma * Sigma ) );
		sum += w * texture( Source, uv + float( i ) * Step );
		norm += w;
	}
	fragColour = sum / norm;
}
)";

//===========================================================================
// Composite: the cloud over its ground. The density and colour come from the
// accumulation, read with texelFetch; the glow (when Glow > 0) is added over
// it; grain is integer-hashed per pixel and per 1/24 s of the clock. The
// Over puts it over the clip, or reveals the clip through it, and Mix 0 is
// the clip, exactly.
//
// TestView: 1 the density, 2 the cover, 3 the mean colour (the harness).
//===========================================================================
const char* const kCompositeFragment = R"(
uniform sampler2D Acc;
uniform sampler2D Glow;
uniform vec2 ViewOrigin;
uniform vec2 Raster;
uniform float Exposure;
uniform float GlowAmount;
uniform int Gradient;
uniform vec3 GroundBottom;
uniform vec3 GroundTop;
uniform float Grain;
uniform uint GrainSeed;
uniform int TestView;
#ifdef LORENZ_OVER
uniform sampler2D ClipIn;
uniform int CompositeMode;  //0 Over, 1 Reveal, 2 Swarm Only
uniform float MixAmount;
uniform int RawReveal;      //the --negative model: Reveal without the tone map
#endif
out vec4 fragColour;

void main()
{
	ivec2 p     = ivec2( gl_FragCoord.xy - ViewOrigin );
	vec4 a      = texelFetch( Acc, p, 0 );
	float d     = a.a;
	float cover = 1.0 - exp( -Exposure * d );
	vec3 colour = d > 0.0 ? a.rgb / d : vec3( 0.0 );
	if( TestView == 1 )
	{
		fragColour = vec4( d );
		return;
	}
	if( TestView == 2 )
	{
		fragColour = vec4( cover );
		return;
	}
	if( TestView == 3 )
	{
		fragColour = vec4( colour, d > 0.0 ? 1.0 : 0.0 );
		return;
	}
	vec3 cloud  = colour * cover;
	float alpha = cover;
	if( GlowAmount > 0.0 )
	{
		vec4 g = texture( Glow, ( vec2( p ) + 0.5 ) / Raster );
		cloud += GlowAmount * g.rgb;
		alpha = min( 1.0, alpha + GlowAmount * g.a );
	}
	vec3 ground = Gradient != 0 ? mix( GroundBottom, GroundTop, ( float( p.y ) + 0.5 ) / Raster.y ) : vec3( 0.0 );
	float grain = 0.0;
	if( Grain > 0.0 )
	{
		uint index = uint( p.y ) * 65536u + uint( p.x );
		grain      = 0.12 * Grain * ( float( pcg( index + pcg( GrainSeed ) ) ) * ( 1.0 / 4294967296.0 ) - 0.5 );
	}
	vec3 fx = ground * ( 1.0 - alpha ) + cloud;
#ifdef LORENZ_OVER
	vec4 clip = texelFetch( ClipIn, p, 0 );
	if( CompositeMode == 0 )
		fx = clip.rgb * ( 1.0 - alpha ) + cloud;
	else if( CompositeMode == 1 )
		fx = RawReveal != 0 ? clip.rgb * min( d, 1.0 ) : clip.rgb * alpha;
	fx = max( fx + grain, vec3( 0.0 ) );
	fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgb + MixAmount * fx, ( 1.0 - MixAmount ) * clip.a + MixAmount );
#else
	fragColour = vec4( max( fx + grain, vec3( 0.0 ) ), 1.0 );
#endif
}
)";

//===========================================================================
// Luma (the Over): the clip's Rec. 709 luma as exact box means over a
// MotionGrid partition of the frame, every texel counted once. Read back
// to the CPU, where the frame difference becomes motion energy a second.
//===========================================================================
const char* const kLumaFragment = R"(
uniform sampler2D ClipIn;
uniform ivec2 ClipSize;
uniform ivec2 MotionGrid;
out vec4 fragColour;

void main()
{
	ivec2 c  = ivec2( gl_FragCoord.xy );
	ivec2 lo = ( c * ClipSize ) / MotionGrid;
	ivec2 hi = ( ( c + 1 ) * ClipSize ) / MotionGrid;
	float sum = 0.0;
	for( int y = lo.y; y < hi.y; ++y )
		for( int x = lo.x; x < hi.x; ++x )
			sum += dot( texelFetch( ClipIn, ivec2( x, y ), 0 ).rgb, vec3( 0.2126, 0.7152, 0.0722 ) );
	fragColour = vec4( sum / float( ( hi.x - lo.x ) * ( hi.y - lo.y ) ), 0.0, 0.0, 1.0 );
}
)";

std::string Assemble( bool over, std::initializer_list< const char* > pieces )
{
	std::string text = kVersion;
	if( over )
		text += kOverDefine;
	for( const char* piece : pieces )
		text += piece;
	return text;
}

} // namespace lorenz::shaders
