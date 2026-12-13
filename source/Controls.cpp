#include "Controls.h"

#include "Model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lorenz
{
namespace
{
double clamp01( float v )
{
	return std::clamp( static_cast< double >( v ), 0.0, 1.0 );
}
double linear( float v, double low, double high )
{
	return low + ( high - low ) * clamp01( v );
}
float unlinear( double x, double low, double high )
{
	return static_cast< float >( std::clamp( ( x - low ) / ( high - low ), 0.0, 1.0 ) );
}
double geometric( float v, double low, double high )
{
	return low * std::pow( high / low, clamp01( v ) );
}
float ungeometric( double x, double low, double high )
{
	return static_cast< float >( std::clamp( std::log( x / low ) / std::log( high / low ), 0.0, 1.0 ) );
}
double squared( float v, double top )
{
	return top * clamp01( v ) * clamp01( v );
}
float unsquared( double x, double top )
{
	return static_cast< float >( std::sqrt( std::clamp( x / top, 0.0, 1.0 ) ) );
}
} // namespace

const std::vector< unsigned int >& HostOrder( bool effect )
{
	auto build = []( bool over ) {
		std::vector< unsigned int > order;
		for( unsigned int id = PT_SHAPE_A; id <= PT_GRAIN; ++id )
			order.push_back( id );
		if( over )
			for( unsigned int id = PT_COMPOSITE; id <= PT_MOTION_LAG; ++id )
				order.push_back( id );
		for( unsigned int id = PT_ABOUT_TEXT; id < PT_COUNT_ALL; ++id )
			order.push_back( id );
		return order;
	};
	static const std::vector< unsigned int > source = build( false ), over = build( true );
	return effect ? over : source;
}

const char* GroupOf( unsigned int id )
{
	if( id <= PT_MORPH_SYNC )
		return "Shape";
	if( id <= PT_SEED_SIZE )
		return "Motion";
	if( id <= PT_ORBIT_SYNC )
		return "Camera";
	if( id <= PT_GRAIN )
		return "Look";
	if( id <= PT_MOTION_LAG )
		return "Clip";
	return "About";
}

const char* NameOf( unsigned int id )
{
	switch( id )
	{
	case PT_SHAPE_A: return "Shape A";
	case PT_SHAPE_B: return "Shape B";
	case PT_MORPH: return "Morph";
	case PT_MORPH_SYNC: return "Morph Sync";
	case PT_SPEED: return "Speed";
	case PT_COUNT: return "Count";
	case PT_RESET: return "Reset";
	case PT_SEED_SIZE: return "Seed Size";
	case PT_YAW: return "Yaw";
	case PT_PITCH: return "Pitch";
	case PT_ZOOM: return "Zoom";
	case PT_ORBIT: return "Orbit";
	case PT_ORBIT_SYNC: return "Orbit Sync";
	case PT_COLOUR_BY: return "Colour By";
	case PT_PALETTE: return "Palette";
	case PT_HUE: return "Hue";
	case PT_EXPOSURE: return "Exposure";
	case PT_TRAIL: return "Trail";
	case PT_POINT_SIZE: return "Point Size";
	case PT_GLOW: return "Glow";
	case PT_GLOW_RADIUS: return "Glow Radius";
	case PT_BACKGROUND: return "Background";
	case PT_GRAIN: return "Grain";
	case PT_COMPOSITE: return "Composite";
	case PT_MIX: return "Mix";
	case PT_MOTION_MORPH: return "Motion to Morph";
	case PT_MOTION_SPEED: return "Motion to Speed";
	case PT_MOTION_GAIN: return "Motion Gain";
	case PT_MOTION_LAG: return "Motion Lag";
	default: return "?";
	}
}

int ShapeCount()
{
	return model::PresetCount();
}

const char* ShapeName( int index )
{
	return model::PresetAt( index ).name;
}

const char* SyncName( int index )
{
	static const char* const names[] = { "Off", "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
	return names[ std::clamp( index, 0, static_cast< int >( Sync::Count ) - 1 ) ];
}

int SyncBars( int index )
{
	static const int bars[] = { 0, 1, 2, 4, 8 };
	return bars[ std::clamp( index, 0, static_cast< int >( Sync::Count ) - 1 ) ];
}

int ColourByCount( bool effect )
{
	return effect ? static_cast< int >( ColourBy::Count ) : static_cast< int >( ColourBy::Clip );
}

const char* ColourByName( int index )
{
	static const char* const names[] = { "Speed", "Depth", "Lobe", "Age", "Clip" };
	return names[ std::clamp( index, 0, static_cast< int >( ColourBy::Count ) - 1 ) ];
}

const char* PaletteName( int index )
{
	static const char* const names[] = { "Bone", "Ember", "Ice", "Verdigris", "Rose", "Mono" };
	return names[ std::clamp( index, 0, static_cast< int >( Palette::Count ) - 1 ) ];
}

namespace
{
constexpr Rgb hex( unsigned value )
{
	return { ( ( value >> 16 ) & 255 ) / 255.0f, ( ( value >> 8 ) & 255 ) / 255.0f, ( value & 255 ) / 255.0f };
}
} // namespace

PaletteStops Stops( int palette )
{
	//In sRGB as a designer writes them: flat graphic tones, two or three to a
	//palette, on a near-black ground.
	static const PaletteStops palettes[] = {
		{ hex( 0x5c5248 ), hex( 0xb9ad98 ), hex( 0xf6f1e6 ), hex( 0x0b0a09 ), hex( 0x24201b ) },//Bone
		{ hex( 0x7a1408 ), hex( 0xe0521c ), hex( 0xffd58a ), hex( 0x0a0302 ), hex( 0x2a0c06 ) },//Ember
		{ hex( 0x123a6b ), hex( 0x3fa7d6 ), hex( 0xeaf8ff ), hex( 0x02060c ), hex( 0x0c1f36 ) },//Ice
		{ hex( 0x174c3f ), hex( 0x3f9e8a ), hex( 0xd8f2e4 ), hex( 0x050c0a ), hex( 0x10261f ) },//Verdigris
		{ hex( 0x5b1a4a ), hex( 0xe0607e ), hex( 0xffe1d6 ), hex( 0x0b0409 ), hex( 0x2b0d22 ) },//Rose
		{ hex( 0xffffff ), hex( 0xffffff ), hex( 0xffffff ), hex( 0x000000 ), hex( 0x1c1c1c ) },//Mono
	};
	static_assert( sizeof( palettes ) / sizeof( palettes[ 0 ] ) == static_cast< size_t >( Palette::Count ), "one row per palette" );
	return palettes[ std::clamp( palette, 0, static_cast< int >( Palette::Count ) - 1 ) ];
}

const char* BackgroundName( int index )
{
	static const char* const names[] = { "Black", "Gradient" };
	return names[ std::clamp( index, 0, static_cast< int >( Background::Count ) - 1 ) ];
}

const char* CompositeName( int index )
{
	static const char* const names[] = { "Over", "Reveal", "Swarm Only" };
	return names[ std::clamp( index, 0, static_cast< int >( Composite::Count ) - 1 ) ];
}

int CountOptions()
{
	return 7;
}

const char* CountName( int index )
{
	static const char* const names[] = { "64k", "128k", "256k", "512k", "1M", "2M", "4M" };
	return names[ std::clamp( index, 0, CountOptions() - 1 ) ];
}

void CountGrid( int index, int& width, int& height )
{
	//256 x 256 doubling, width first: 64k, 128k ... 4M points.
	const int i = std::clamp( index, 0, CountOptions() - 1 );
	width       = 256 << ( ( i + 1 ) / 2 );
	height      = 256 << ( i / 2 );
}

int OptionIndex( float value, int count )
{
	return std::clamp( static_cast< int >( std::lround( value ) ), 0, count - 1 );
}

double MorphFromParam( float v ) { return clamp01( v ); }
double SpeedFromParam( float v ) { return squared( v, kMaxSpeed ); }
float ParamFromSpeed( double speed ) { return unsquared( speed, kMaxSpeed ); }
double SeedSizeFromParam( float v ) { return geometric( v, 1.0e-4, 0.3 ); }
float ParamFromSeedSize( double box ) { return ungeometric( box, 1.0e-4, 0.3 ); }
double YawFromParam( float v ) { return linear( v, -180.0, 180.0 ); }
float ParamFromYaw( double degrees ) { return unlinear( degrees, -180.0, 180.0 ); }
double PitchFromParam( float v ) { return linear( v, -85.0, 85.0 ); }
float ParamFromPitch( double degrees ) { return unlinear( degrees, -85.0, 85.0 ); }
double ZoomFromParam( float v ) { return geometric( v, 0.25, 4.0 ); }
float ParamFromZoom( double zoom ) { return ungeometric( zoom, 0.25, 4.0 ); }

double OrbitFromParam( float v )
{
	const double s = 2.0 * clamp01( v ) - 1.0;
	return kMaxOrbit * s * std::fabs( s );
}

float ParamFromOrbit( double degreesPerSecond )
{
	const double s = std::clamp( degreesPerSecond / kMaxOrbit, -1.0, 1.0 );
	const double r = s < 0.0 ? -std::sqrt( -s ) : std::sqrt( s );
	return static_cast< float >( 0.5 * ( r + 1.0 ) );
}

double HueFromParam( float v ) { return linear( v, 0.0, 360.0 ); }
double ExposureFromParam( float v ) { return geometric( v, 0.01, 10.0 ); }
float ParamFromExposure( double exposure ) { return ungeometric( exposure, 0.01, 10.0 ); }
double TrailFromParam( float v ) { return squared( v, kMaxTrail ); }
float ParamFromTrail( double seconds ) { return unsquared( seconds, kMaxTrail ); }
double PointSizeFromParam( float v ) { return linear( v, 1.0, 4.0 ); }
float ParamFromPointSize( double pixels ) { return unlinear( pixels, 1.0, 4.0 ); }
double GlowFromParam( float v ) { return clamp01( v ); }
double GlowRadiusFromParam( float v ) { return geometric( v, 0.002, 0.05 ); }
float ParamFromGlowRadius( double heights ) { return ungeometric( heights, 0.002, 0.05 ); }
double GrainFromParam( float v ) { return clamp01( v ); }
double MixFromParam( float v ) { return clamp01( v ); }
double MotionAmountFromParam( float v ) { return clamp01( v ); }
double MotionGainFromParam( float v ) { return geometric( v, 0.05, 50.0 ); }
float ParamFromMotionGain( double gain ) { return ungeometric( gain, 0.05, 50.0 ); }
double MotionLagFromParam( float v ) { return squared( v, 2.0 ); }
float ParamFromMotionLag( double seconds ) { return unsquared( seconds, 2.0 ); }

std::string DisplayOf( unsigned int id, float v )
{
	char buffer[ 48 ] = {};
	switch( id )
	{
	case PT_SPEED: std::snprintf( buffer, sizeof( buffer ), "%.2fx", SpeedFromParam( v ) ); break;
	case PT_SEED_SIZE: std::snprintf( buffer, sizeof( buffer ), "%.4f box", SeedSizeFromParam( v ) ); break;
	case PT_YAW: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", YawFromParam( v ) ); break;
	case PT_PITCH: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", PitchFromParam( v ) ); break;
	case PT_ZOOM: std::snprintf( buffer, sizeof( buffer ), "%.2fx", ZoomFromParam( v ) ); break;
	case PT_ORBIT: std::snprintf( buffer, sizeof( buffer ), "%+.1f\xC2\xB0/s", OrbitFromParam( v ) ); break;
	case PT_HUE: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", HueFromParam( v ) ); break;
	case PT_EXPOSURE: std::snprintf( buffer, sizeof( buffer ), "%.3f", ExposureFromParam( v ) ); break;
	case PT_TRAIL: std::snprintf( buffer, sizeof( buffer ), "%.2f s", TrailFromParam( v ) ); break;
	case PT_POINT_SIZE: std::snprintf( buffer, sizeof( buffer ), "%.1f px", PointSizeFromParam( v ) ); break;
	case PT_GLOW_RADIUS: std::snprintf( buffer, sizeof( buffer ), "%.3f", GlowRadiusFromParam( v ) ); break;
	case PT_MOTION_GAIN: std::snprintf( buffer, sizeof( buffer ), "%.2f", MotionGainFromParam( v ) ); break;
	case PT_MOTION_LAG: std::snprintf( buffer, sizeof( buffer ), "%.2f s", MotionLagFromParam( v ) ); break;
	default: return {};
	}
	return buffer;
}

} // namespace lorenz
