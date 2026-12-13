/**
    lztest -- render Lorenz offline, and measure what its systems do.

    It drives the REAL plugin class, through the same ProcessOpenGL a host
    calls, with the shaders the plugin compiles. A test that exercises a
    reimplementation tests the reimplementation.

        lztest --out /tmp/frame.png         the source
        lztest --over --out /tmp/over.png   the Over, on the harness's portrait
        lztest --list [--over]              every parameter, kind and default
        lztest --set "Shape A=Thomas"       by name; an option by its element's name
        lztest --warm T                     T seconds of model time (at Speed 1x) before the frames
        lztest [--over] --pipe              raw RGBA frames in on stdin, out on stdout
        lztest [--over] --film N            N frames, raw RGBA on stdout
        lztest --presets                    every Shape's parameters and normalisation
        lztest --table                      Presets.inc, re-measured (no GL)

    `--script` is the fleet's cue format for --pipe/--film: `frame  Name  value`,
    ramped between cues (options, booleans and events step).

    The claims:

        --offline    no GL: names, mappings, presets, RK4 step stability, the step plan
        --rk4        one point a system, on the GPU, against double RK4 at the same
                     h, inside a derived rounding envelope up to the Lyapunov horizon
        --lyapunov   the largest exponent from GPU point pairs (Benettin) against the
                     double variational reference and, where published, the literature
        --measure    the GPU cloud's statistics are the attractor's invariant measure:
                     Lorenz <z>, <x^2>, the z histogram; Clifford and De Jong densities
        --bounds     every preset's box, the normalisation, the fill at Zoom 1
        --fps        10 s at 60, 118 and 144 fps: the same model time and the same cloud
        --count      brightness the same at 64k, 1M and 4M points; noise as 1/sqrt(N)
        --morph      Morph 0 and 1 are A and B bit for bit; the midpoint interpolates
        --camera     known points land at the analytic pixel; Orbit turns in degrees a second
        --trail      the accumulation decays as exp( -t / Trail ), at any fps
        --sync       Morph Sync and Orbit Sync land on the host's bars
        --state      the GL state the host hands over is the state it gets back
        --mix0       (the Over) Mix 0 is the clip, exactly
        --paint      (the Over) every point drawn in the clip's colour at its pixel
        --reveal     (the Over) Reveal is the clip times the source's tone-mapped density
        --motion     (the Over) motion energy a second, the same at any fps; a still clip
                     steers nothing; Motion Lag is exp( -t / tau )

        --negative   every check above against a wrong model, each must FAIL
        --bench      ms a frame at 720p, 1080p and 4K, at 1M and 4M points

    The checks that read pictures run at two rasters, 640x360 and CI's 320x180.
    LZTEST_RENDERER=software runs on Apple's software renderer.
*/

#include "Controls.h"
#include "Lorenz.h"
#include "Model.h"

#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <zlib.h>

#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace lorenz;

namespace
{
constexpr double kPi  = 3.14159265358979323846;
constexpr double kU   = 1.0 / 16777216.0;///< 2^-24: half a float ULP at 1

using Floats = std::vector< float >;
using Bytes  = std::vector< unsigned char >;

int g_failures = 0;
std::string fmt( const char* format, ... )
{
	char buffer[ 1024 ];
	va_list args;
	va_start( args, format );
	std::vsnprintf( buffer, sizeof( buffer ), format, args );
	va_end( args );
	return buffer;
}

void Check( bool condition, const std::string& message )
{
	std::printf( "  %s  %s\n", condition ? "ok  " : "FAIL", message.c_str() );
	std::fflush( stdout );
	if( !condition )
		++g_failures;
}

const std::pair< int, int > kRasters[] = { { 640, 360 }, { 320, 180 } };
//---------------------------------------------------------------------------
// A PNG writer. zlib ships with the OS.
//---------------------------------------------------------------------------
void putU32( Bytes& out, uint32_t value )
{
	for( int shift = 24; shift >= 0; shift -= 8 )
		out.push_back( static_cast< unsigned char >( value >> shift ) );
}

void putChunk( Bytes& out, const char* type, const Bytes& data )
{
	putU32( out, static_cast< uint32_t >( data.size() ) );
	const size_t start = out.size();
	out.insert( out.end(), type, type + 4 );
	out.insert( out.end(), data.begin(), data.end() );
	uLong crc = crc32( 0L, Z_NULL, 0 );
	crc       = crc32( crc, out.data() + start, static_cast< uInt >( 4 + data.size() ) );
	putU32( out, static_cast< uint32_t >( crc ) );
}

/// `rgba` is floats, row 0 at the BOTTOM (GL's order); the file is written
/// top row first, which is the only place anything here flips.
bool writePng( const std::string& path, int width, int height, const Floats& rgba )
{
	Bytes raw;
	raw.reserve( static_cast< size_t >( height ) * ( 1 + static_cast< size_t >( width ) * 4 ) );
	for( int y = height - 1; y >= 0; --y )
	{
		raw.push_back( 0 );
		for( int x = 0; x < width; ++x )
			for( int c = 0; c < 4; ++c )
			{
				const float v = rgba[ ( static_cast< size_t >( y ) * width + x ) * 4 + c ];
				raw.push_back( static_cast< unsigned char >( std::lround( std::clamp( v, 0.0f, 1.0f ) * 255.0f ) ) );
			}
	}
	uLongf compressedSize = compressBound( static_cast< uLong >( raw.size() ) );
	Bytes compressed( compressedSize );
	if( compress2( compressed.data(), &compressedSize, raw.data(), static_cast< uLong >( raw.size() ), 6 ) != Z_OK )
		return false;
	compressed.resize( compressedSize );

	Bytes png = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
	Bytes ihdr;
	putU32( ihdr, static_cast< uint32_t >( width ) );
	putU32( ihdr, static_cast< uint32_t >( height ) );
	ihdr.insert( ihdr.end(), { 8, 6, 0, 0, 0 } );
	putChunk( png, "IHDR", ihdr );
	putChunk( png, "IDAT", compressed );
	putChunk( png, "IEND", {} );

	FILE* file = fopen( path.c_str(), "wb" );
	if( file == nullptr )
		return false;
	const size_t written = fwrite( png.data(), 1, png.size(), file );
	fclose( file );
	return written == png.size();
}

//---------------------------------------------------------------------------
// Test pictures for the Over. Rows are y = 0 first, as GL stores them.
//---------------------------------------------------------------------------
double smoothstepd( double a, double b, double x )
{
	const double t = std::clamp( ( x - a ) / ( b - a ), 0.0, 1.0 );
	return t * t * ( 3.0 - 2.0 * t );
}

/// A portrait, synthetic: a lit head and shoulders against a graded wall, a
/// darker brow, eyes and mouth, a warm skin and a blue shirt. Smooth, like a
/// camera's picture after a little blur, with structure at three scales.
/// Alpha is 1 except a soft vignette in the corners, so Mix's alpha is seen.
Floats portrait( int width, int height, double shift = 0.0 )
{
	Floats out( static_cast< size_t >( width ) * height * 4 );
	const double aspect = static_cast< double >( width ) / height;
	for( int j = 0; j < height; ++j )
		for( int i = 0; i < width; ++i )
		{
			const double x = ( i + 0.5 ) / height - 0.5 * aspect - shift, y = ( j + 0.5 ) / height - 0.5;
			//The wall: a gradient, lighter top left.
			double r = 0.25 + 0.18 * ( 0.5 + y ) - 0.08 * x;
			double g = r * 0.95, b = r * 1.05;
			//Shoulders: a wide soft ellipse low in the frame.
			const double sx = x / 0.42, sy = ( y + 0.62 ) / 0.3;
			const double shoulders = 1.0 - smoothstepd( 0.85, 1.05, std::sqrt( sx * sx + sy * sy ) );
			//The head: an ellipse, lit from the upper left.
			const double hx = x / 0.17, hy = ( y - 0.05 ) / 0.23;
			const double hr = std::sqrt( hx * hx + hy * hy );
			const double head = 1.0 - smoothstepd( 0.9, 1.04, hr );
			const double neck = ( 1.0 - smoothstepd( 0.06, 0.08, std::fabs( x ) ) ) * ( y < -0.1 && y > -0.38 ? 1.0 : 0.0 );
			double skin = 0.55 + 0.35 * ( 1.0 - hr * hr ) - 0.25 * x - 0.1 * y;
			//Brow shadow, eyes, nose and mouth.
			auto blob = [ & ]( double cx, double cy, double rx, double ry ) {
				const double dx = ( x - cx ) / rx, dy = ( y - cy ) / ry;
				return std::exp( -( dx * dx + dy * dy ) );
			};
			skin -= 0.22 * blob( 0.0, 0.11, 0.13, 0.03 );
			skin -= 0.35 * blob( -0.06, 0.07, 0.03, 0.017 ) + 0.35 * blob( 0.06, 0.07, 0.03, 0.017 );
			skin += 0.12 * blob( 0.0, 0.01, 0.015, 0.05 );
			skin -= 0.3 * blob( 0.0, -0.09, 0.05, 0.014 );
			const double hair = smoothstepd( 0.1, 0.2, y ) * head * ( hr > 0.55 ? 1.0 : 0.0 );
			const double sr = 0.95 * skin, sg = 0.72 * skin, sb = 0.6 * skin;
			const double shirt = 0.35 - 0.3 * ( y + 0.5 );
			const double body  = std::max( shoulders, neck );
			r = r + ( shirt * 0.35 - r ) * shoulders;
			g = g + ( shirt * 0.55 - g ) * shoulders;
			b = b + ( shirt * 0.95 - b ) * shoulders;
			const double face = std::max( head, neck * ( 1.0 - shoulders ) );
			r += ( sr - r ) * face;
			g += ( sg - g ) * face;
			b += ( sb - b ) * face;
			r += ( 0.12 - r ) * hair;
			g += ( 0.08 - g ) * hair;
			b += ( 0.06 - b ) * hair;
			(void)body;
			const double corner = std::sqrt( x * x / ( aspect * aspect * 0.25 ) + y * y / 0.25 );
			const size_t o = ( static_cast< size_t >( j ) * width + i ) * 4;
			out[ o + 0 ]   = static_cast< float >( std::clamp( r, 0.0, 1.0 ) );
			out[ o + 1 ]   = static_cast< float >( std::clamp( g, 0.0, 1.0 ) );
			out[ o + 2 ]   = static_cast< float >( std::clamp( b, 0.0, 1.0 ) );
			out[ o + 3 ]   = static_cast< float >( 1.0 - 0.5 * smoothstepd( 1.1, 1.4, corner ) );
		}
	return out;
}

Floats uniformGrey( int width, int height, float value )
{
	Floats out( static_cast< size_t >( width ) * height * 4, value );
	for( size_t i = 3; i < out.size(); i += 4 )
		out[ i ] = 1.0f;
	return out;
}


/// An 8-bit RGB or RGBA, non-interlaced PNG into floats, bottom row first (as
/// GL stores it). The --clip reader for the gallery's real-footage frame.
bool readPng( const std::string& path, int& width, int& height, Floats& out )
{
	std::ifstream file( path, std::ios::binary );
	Bytes data( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >() );
	if( data.size() < 33 || std::memcmp( data.data(), "\x89PNG\r\n\x1a\n", 8 ) != 0 )
		return false;
	auto u32 = [ & ]( size_t at ) {
		return ( static_cast< uint32_t >( data[ at ] ) << 24 ) | ( static_cast< uint32_t >( data[ at + 1 ] ) << 16 )
		       | ( static_cast< uint32_t >( data[ at + 2 ] ) << 8 ) | data[ at + 3 ];
	};
	Bytes idat;
	int channels = 0;
	for( size_t at = 8; at + 12 <= data.size(); )
	{
		const uint32_t length = u32( at );
		const std::string type( reinterpret_cast< const char* >( &data[ at + 4 ] ), 4 );
		if( at + 12 + length > data.size() )
			return false;
		const unsigned char* body = &data[ at + 8 ];
		if( type == "IHDR" )
		{
			width  = static_cast< int >( u32( at + 8 ) );
			height = static_cast< int >( u32( at + 12 ) );
			if( body[ 8 ] != 8 || body[ 12 ] != 0 || ( body[ 9 ] != 2 && body[ 9 ] != 6 ) )
				return false;
			channels = body[ 9 ] == 6 ? 4 : 3;
		}
		else if( type == "IDAT" )
			idat.insert( idat.end(), body, body + length );
		else if( type == "IEND" )
			break;
		at += 12 + length;
	}
	if( channels == 0 || width <= 0 || height <= 0 )
		return false;
	const size_t stride = static_cast< size_t >( width ) * channels;
	Bytes raw( ( stride + 1 ) * height );
	uLongf rawSize = static_cast< uLongf >( raw.size() );
	if( uncompress( raw.data(), &rawSize, idat.data(), static_cast< uLong >( idat.size() ) ) != Z_OK || rawSize != raw.size() )
		return false;
	Bytes previous( stride, 0 ), row( stride );
	out.assign( static_cast< size_t >( width ) * height * 4, 1.0f );
	for( int y = 0; y < height; ++y )
	{
		const unsigned char filter = raw[ y * ( stride + 1 ) ];
		const unsigned char* line  = &raw[ y * ( stride + 1 ) + 1 ];
		for( size_t i = 0; i < stride; ++i )
		{
			const int a = i >= static_cast< size_t >( channels ) ? row[ i - channels ] : 0;
			const int b = previous[ i ];
			const int c = i >= static_cast< size_t >( channels ) ? previous[ i - channels ] : 0;
			int pred    = 0;
			switch( filter )
			{
			case 1: pred = a; break;
			case 2: pred = b; break;
			case 3: pred = ( a + b ) / 2; break;
			case 4:
			{
				const int p = a + b - c, pa = std::abs( p - a ), pb = std::abs( p - b ), pc = std::abs( p - c );
				pred        = ( pa <= pb && pa <= pc ) ? a : ( pb <= pc ? b : c );
				break;
			}
			default: break;
			}
			row[ i ] = static_cast< unsigned char >( line[ i ] + pred );
		}
		for( int x = 0; x < width; ++x )
			for( int ch = 0; ch < channels; ++ch )
				out[ ( static_cast< size_t >( height - 1 - y ) * width + x ) * 4 + ch ] = row[ static_cast< size_t >( x ) * channels + ch ] / 255.0f;
		previous = row;
	}
	return true;
}
//---------------------------------------------------------------------------
// GL plumbing.
//---------------------------------------------------------------------------
CGLContextObj createContext()
{
	const CGLPixelFormatAttribute accelerated[] = {
		kCGLPFAOpenGLProfile, static_cast< CGLPixelFormatAttribute >( kCGLOGLPVersion_GL4_Core ),
		kCGLPFAAccelerated,
		kCGLPFAColorSize, static_cast< CGLPixelFormatAttribute >( 24 ),
		kCGLPFAAlphaSize, static_cast< CGLPixelFormatAttribute >( 8 ),
		static_cast< CGLPixelFormatAttribute >( 0 )
	};
	const CGLPixelFormatAttribute generic[] = {
		kCGLPFAOpenGLProfile, static_cast< CGLPixelFormatAttribute >( kCGLOGLPVersion_GL4_Core ),
		kCGLPFARendererID, static_cast< CGLPixelFormatAttribute >( kCGLRendererGenericFloatID ),
		kCGLPFAColorSize, static_cast< CGLPixelFormatAttribute >( 24 ),
		kCGLPFAAlphaSize, static_cast< CGLPixelFormatAttribute >( 8 ),
		static_cast< CGLPixelFormatAttribute >( 0 )
	};
	const char* renderer = std::getenv( "LZTEST_RENDERER" );
	const bool software  = renderer != nullptr && std::strcmp( renderer, "software" ) == 0;
	CGLPixelFormatObj format = nullptr;
	GLint formatCount        = 0;
	if( CGLChoosePixelFormat( software ? generic : accelerated, &format, &formatCount ) != kCGLNoError || format == nullptr )
	{
		if( software || CGLChoosePixelFormat( generic, &format, &formatCount ) != kCGLNoError || format == nullptr )
			return nullptr;
	}
	CGLContextObj context = nullptr;
	const CGLError error  = CGLCreateContext( format, nullptr, &context );
	CGLDestroyPixelFormat( format );
	if( error != kCGLNoError )
		return nullptr;
	CGLSetCurrentContext( context );
	return context;
}

GLuint makeTexture( int width, int height, const float* pixels )
{
	GLuint texture = 0;
	glGenTextures( 1, &texture );
	glBindTexture( GL_TEXTURE_2D, texture );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, pixels );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return texture;
}

//---------------------------------------------------------------------------
// Parameters by name.
//---------------------------------------------------------------------------
struct NamedParameter
{
	std::string name;
	unsigned int index;
	unsigned int type;
	float value;
};

const char* kindName( unsigned int type )
{
	switch( type )
	{
	case FF_TYPE_BOOLEAN: return "bool";
	case FF_TYPE_EVENT: return "event";
	case FF_TYPE_RED: return "red";
	case FF_TYPE_GREEN: return "green";
	case FF_TYPE_BLUE: return "blue";
	case FF_TYPE_OPTION: return "option";
	case FF_TYPE_INTEGER: return "integer";
	case FF_TYPE_STANDARD: return "standard";
	case FF_TYPE_TEXT: return "text";
	default: return "other";
	}
}

std::vector< NamedParameter > listParameters( LorenzPlugin& plugin )
{
	std::vector< NamedParameter > list;
	for( unsigned int i = 0; i < plugin.ParamCount(); ++i )
	{
		const char* name = plugin.GetParamName( i );
		list.push_back( { name ? name : "?", i, plugin.GetParamType( i ), plugin.GetFloatParameter( i ) } );
	}
	return list;
}

/// A --set: a number, or an option's element by name. Anything else is
/// refused, never read as 0 (polyhedral's trap).
bool applySetting( LorenzPlugin& plugin, const std::string& assignment, std::string& error )
{
	const size_t equals = assignment.find( '=' );
	if( equals == std::string::npos )
	{
		error = "expected Name=Value";
		return false;
	}
	const std::string name  = assignment.substr( 0, equals );
	const std::string value = assignment.substr( equals + 1 );
	for( const NamedParameter& parameter : listParameters( plugin ) )
		if( parameter.name == name )
		{
			if( parameter.type == FF_TYPE_OPTION )
			{
				const unsigned int count = plugin.GetNumParamElements( parameter.index );
				for( unsigned int e = 0; e < count; ++e )
					if( value == plugin.GetParamElementName( parameter.index, e ) )
					{
						plugin.SetFloatParameter( parameter.index, static_cast< float >( e ) );
						return true;
					}
			}
			char* end       = nullptr;
			const float got = std::strtof( value.c_str(), &end );
			if( value.empty() || end == nullptr || *end != '\0' )
			{
				error = "'" + value + "' is not a number" + ( parameter.type == FF_TYPE_OPTION ? " or an option of " + name : "" );
				return false;
			}
			plugin.SetFloatParameter( parameter.index, got );
			return true;
		}
	error = "no parameter called '" + name + "'";
	return false;
}

//---------------------------------------------------------------------------
// A rig: the real plugin, a float input (the Over's), a float output, at one
// size, on a synthetic clock in seconds at `fps`.
//---------------------------------------------------------------------------
struct Rig
{
	LorenzPlugin plugin;
	int width = 0, height = 0;
	GLuint inputTexture = 0, outputTexture = 0, outputFBO = 0;
	int frame     = 0;
	double fps    = 60.0;
	bool beat     = false;///< feed a 120 BPM transport
	double bpm    = 0.0;  ///< feed a transport at this tempo (0: --beat's 120, if set)
	bool moving   = false;///< the Over's portrait sways from side to side
	/// The Over's clip as a function of the frame's time (seconds), when set.
	std::function< Floats( double ) > clip;

	ProcessOpenGLStruct process    = {};
	FFGLTextureStruct inputStruct  = {};
	FFGLTextureStruct* inputs[ 1 ] = { nullptr };

	explicit Rig( bool over ) :
		plugin( over )
	{
	}
	~Rig()
	{
		plugin.DeInitGL();
		release();
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
	}

	void release()
	{
		if( outputFBO )
			glDeleteFramebuffers( 1, &outputFBO );
		if( outputTexture )
			glDeleteTextures( 1, &outputTexture );
		outputFBO = outputTexture = 0;
	}

	bool allocate( int w, int h )
	{
		release();
		width         = w;
		height        = h;
		outputTexture = makeTexture( width, height, nullptr );
		glGenFramebuffers( 1, &outputFBO );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTexture, 0 );
		return glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
	}

	bool Init( int w, int h, const Floats* picture = nullptr )
	{
		FFGLViewportStruct viewport = {};
		viewport.width              = static_cast< FFUInt32 >( w );
		viewport.height             = static_cast< FFUInt32 >( h );
		if( plugin.InitGL( &viewport ) != FF_SUCCESS )
		{
			std::fprintf( stderr, "InitGL failed -- see the diagnostics log for which shader\n" );
			return false;
		}
		plugin.SetClockScaleForTest( 1.0 );
		if( !allocate( w, h ) )
			return false;
		if( plugin.IsEffect() )
			SetInput( picture ? *picture : portrait( w, h ), w, h );
		process.HostFBO = outputFBO;
		return true;
	}

	void SetInput( const Floats& picture, int w, int h )
	{
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
		inputTexture      = makeTexture( w, h, picture.data() );
		inputStruct.Width = inputStruct.HardwareWidth = static_cast< FFUInt32 >( w );
		inputStruct.Height = inputStruct.HardwareHeight = static_cast< FFUInt32 >( h );
		inputStruct.Handle                              = inputTexture;
		inputs[ 0 ]                                     = &inputStruct;
		process.numInputTextures                        = 1;
		process.inputTextures                           = inputs;
	}

	/// A new picture into the Over's input texture, same size (--pipe).
	void Upload( const Floats& picture )
	{
		glBindTexture( GL_TEXTURE_2D, inputTexture );
		glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, picture.data() );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}

	/// A new raster mid-run, as a host does it. The plugin is NOT re-initialised.
	bool Resize( int w, int h )
	{
		if( !allocate( w, h ) )
			return false;
		process.HostFBO = outputFBO;
		if( plugin.IsEffect() )
			SetInput( portrait( w, h ), w, h );
		return true;
	}

	void Set( unsigned int id, float value )
	{
		plugin.SetById( id, value );
	}

	/// What most checks start from: frozen (Speed 0, Orbit 0), no syncs, no
	/// trail, glow or grain, the Over unsteered and at Mix 1. 64k points.
	void Quiet()
	{
		Set( PT_SPEED, 0.0f );
		Set( PT_ORBIT, ParamFromOrbit( 0.0 ) );
		Set( PT_MORPH, 0.0f );
		Set( PT_MORPH_SYNC, static_cast< float >( Sync::Off ) );
		Set( PT_ORBIT_SYNC, static_cast< float >( Sync::Off ) );
		Set( PT_COUNT, 0.0f );
		Set( PT_TRAIL, 0.0f );
		Set( PT_ZOOM, ParamFromZoom( 1.0 ) );   //the Over's default is 1.5
		Set( PT_GLOW, 0.0f );
		Set( PT_GRAIN, 0.0f );
		Set( PT_HUE, 0.0f );
		Set( PT_MOTION_MORPH, 0.0f );
		Set( PT_MOTION_SPEED, 0.0f );
		Set( PT_MIX, 1.0f );
	}
	void Shapes( const char* a, const char* b )
	{
		Set( PT_SHAPE_A, static_cast< float >( model::PresetIndex( a ) ) );
		Set( PT_SHAPE_B, static_cast< float >( model::PresetIndex( b ) ) );
	}

	bool Render( int frames = 1 )
	{
		for( int i = 0; i < frames; ++i )
		{
			const double seconds = static_cast< double >( frame ) / fps;
			plugin.SetTime( seconds );
			if( beat || bpm > 0.0 )
			{
				//The bar phase from integers, so a bar that lands on a frame
				//lands on it exactly (phase 0, not 0.99999).
				const double tempo = bpm > 0.0 ? bpm : 120.0;
				const double bars  = static_cast< double >( frame ) * tempo / ( fps * 240.0 );
				plugin.SetBeatInfo( static_cast< float >( tempo ), static_cast< float >( bars - std::floor( bars ) ) );
			}
			if( clip && plugin.IsEffect() )
				Upload( clip( seconds ) );
			else if( moving && plugin.IsEffect() )
				SetInput( portrait( width, height, 0.08 * std::sin( 2.0 * kPi * seconds ) ), width, height );
			++frame;
			glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
			glViewport( 0, 0, width, height );
			glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
			glClear( GL_COLOR_BUFFER_BIT );
			if( plugin.ProcessOpenGL( &process ) != FF_SUCCESS )
			{
				std::fprintf( stderr, "ProcessOpenGL failed\n" );
				return false;
			}
		}
		return true;
	}

	Floats Output() const
	{
		Floats pixels( static_cast< size_t >( width ) * height * 4 );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glPixelStorei( GL_PACK_ALIGNMENT, 1 );
		glReadPixels( 0, 0, width, height, GL_RGBA, GL_FLOAT, pixels.data() );
		return pixels;
	}

	Floats State( int slot = 0 )
	{
		return plugin.ReadStateForTest( slot );
	}
	bool Advance( int slot, int steps )
	{
		const bool ok = plugin.AdvanceForTest( slot, steps );
		glFinish();
		return ok;
	}
	/// Model time on every running slot (the frame's own steps aside).
	bool Warm( double modelSeconds )
	{
		const FrameState& f = plugin.LastFrame();
		for( int slot = 0; slot < 2; ++slot )
			if( f.slot[ slot ].system >= 0 )
			{
				const int steps = static_cast< int >( std::llround( modelSeconds / model::Info( f.slot[ slot ].system ).h ) );
				for( int done = 0; done < steps; done += 2048 )
					if( !Advance( slot, std::min( 2048, steps - done ) ) )
						return false;
			}
		return true;
	}
};

/**
    Deliberate errors for --negative. `flags` make the PLUGIN wrong
    (Lorenz.h, TestFlag); the rest make a check measure or expect the wrong
    thing.
*/
struct Perturb
{
	int flags           = 0;
	bool wrongRenorm    = false;///< --lyapunov puts the partner back on its first offset, not along the stretch
	double mixSlack     = 0.0;  ///< --mix0 expects the clip plus this
	int extraBars       = 0;    ///< --sync expects the ends this many bars late
	double cameraShift  = 0.0;  ///< --camera expects every point this many pixels right
	bool morphAgainstA  = false;///< --morph compares Morph 1 with Shape A
};

//---------------------------------------------------------------------------
// Small helpers.
//---------------------------------------------------------------------------
Floats channelOf( const Floats& rgba, int c )
{
	Floats out( rgba.size() / 4 );
	for( size_t i = 0; i < out.size(); ++i )
		out[ i ] = rgba[ i * 4 + static_cast< size_t >( c ) ];
	return out;
}

double meanOf( const Floats& v )
{
	double s = 0.0;
	for( float x : v )
		s += x;
	return v.empty() ? 0.0 : s / static_cast< double >( v.size() );
}

bool allFinite( std::initializer_list< double > values )
{
	for( double v : values )
		if( !std::isfinite( v ) )
			return false;
	return true;
}

/// Render one frame with a test view and give back its first channel.
Floats viewOf( Rig& rig, int view )
{
	rig.plugin.SetTestViewForTest( view );
	rig.Render( 1 );
	rig.plugin.SetTestViewForTest( 0 );
	return channelOf( rig.Output(), 0 );
}

const char* const kCanonical[] = { "Lorenz", "Aizawa", "Thomas", "Halvorsen", "Rossler", "Dadras", "Chen", "Clifford", "De Jong" };

/// A double trajectory's points, one every `every` model time, after `burn`.
std::vector< std::array< double, 3 > > trajectory( const model::Preset& p, double burn, double every, int count )
{
	const model::SystemInfo& info = model::Info( p.system );
	double x[ 3 ] = { p.start[ 0 ], p.start[ 1 ], p.start[ 2 ] };
	const long long burnSteps = std::llround( burn / info.h ), gap = std::max( 1LL, std::llround( every / info.h ) );
	for( long long i = 0; i < burnSteps; ++i )
		model::Step( p.system, p.p, info.h, x );
	std::vector< std::array< double, 3 > > out;
	for( int k = 0; k < count; ++k )
	{
		for( long long i = 0; i < gap; ++i )
			model::Step( p.system, p.p, info.h, x );
		out.push_back( { x[ 0 ], x[ 1 ], x[ 2 ] } );
	}
	return out;
}

//===========================================================================
// --offline: everything that needs no GL.
//===========================================================================
int runOffline( const Perturb& )
{
	std::printf( "\n=== offline: names, mappings, presets, step stability, the step plan\n" );
	for( bool over : { false, true } )
	{
		LorenzPlugin plugin( over );
		std::set< std::string > names;
		bool shortNames = true;
		for( unsigned int i = 0; i < plugin.ParamCount(); ++i )
		{
			const std::string name = plugin.GetParamName( i ) ? plugin.GetParamName( i ) : "";
			names.insert( name );
			shortNames = shortNames && !name.empty() && name.size() <= 16;
		}
		Check( shortNames && names.size() == plugin.ParamCount(),
		       fmt( "%s: %u parameters, names unique and at most 16 characters", over ? "SW Lorenz Over" : "SW Lorenz", plugin.ParamCount() ) );
	}
	Check( std::strlen( "SW Lorenz" ) <= 16 && std::strlen( "SW Lorenz Over" ) <= 16, "display names 9 and 14 characters (16 allowed)" );

	//Mappings: each Param... inverts its ...FromParam.
	double worst = 0.0;
	for( int i = 0; i <= 20; ++i )
	{
		const float v = static_cast< float >( i ) / 20.0f;
		const double errors[] = { ParamFromSpeed( SpeedFromParam( v ) ) - v, ParamFromSeedSize( SeedSizeFromParam( v ) ) - v,
			                      ParamFromYaw( YawFromParam( v ) ) - v, ParamFromPitch( PitchFromParam( v ) ) - v,
			                      ParamFromZoom( ZoomFromParam( v ) ) - v, ParamFromOrbit( OrbitFromParam( v ) ) - v,
			                      ParamFromExposure( ExposureFromParam( v ) ) - v, ParamFromTrail( TrailFromParam( v ) ) - v,
			                      ParamFromPointSize( PointSizeFromParam( v ) ) - v, ParamFromGlowRadius( GlowRadiusFromParam( v ) ) - v,
			                      ParamFromMotionGain( MotionGainFromParam( v ) ) - v, ParamFromMotionLag( MotionLagFromParam( v ) ) - v };
		for( double e : errors )
			worst = std::max( worst, std::fabs( e ) );
	}
	Check( worst < 1.0e-5, fmt( "every mapping inverts (worst %.1e over 21 points; float rounding)", worst ) );
	Check( SpeedFromParam( 0.5f ) == 1.0 && OrbitFromParam( 0.5f ) == 0.0 && TrailFromParam( 0.0f ) == 0.0,
	       "Speed 1x at 0.5, Orbit 0 at 0.5, Trail 0 at 0" );

	bool counts = true;
	for( int i = 0; i < CountOptions(); ++i )
	{
		int w = 0, h = 0;
		CountGrid( i, w, h );
		counts = counts && static_cast< long long >( w ) * h == 65536LL << i && ( w & ( w - 1 ) ) == 0 && ( h & ( h - 1 ) ) == 0;
	}
	Check( counts, "Count: 64k to 4M points, power-of-two grids" );

	//The presets: names unique, the normalisation finite, the start finite.
	std::set< std::string > presetNames;
	bool sane = true;
	for( int i = 0; i < model::PresetCount(); ++i )
	{
		const model::Preset& p = model::PresetAt( i );
		presetNames.insert( p.name );
		sane = sane && allFinite( { p.centre[ 0 ], p.centre[ 1 ], p.centre[ 2 ], p.scale, p.start[ 0 ], p.start[ 1 ], p.start[ 2 ], p.meanSpeed } )
		       && p.scale > 0.0 && p.meanSpeed > 0.0;
	}
	Check( sane && static_cast< int >( presetNames.size() ) == model::PresetCount(),
	       fmt( "%d presets over %d systems, names unique, every normalisation finite", model::PresetCount(), static_cast< int >( model::System::Count ) ) );

	//RK4's stability: along 200 model seconds of each preset's attractor the
	//largest |eigenvalue| times h, bounded by the Jacobian's Frobenius norm,
	//stays under 1 (RK4's real-axis limit is 2.785; its imaginary 2.83).
	double worstHJ    = 0.0;
	std::string where;
	for( int i = 0; i < model::PresetCount(); ++i )
	{
		const model::Preset& p        = model::PresetAt( i );
		const model::SystemInfo& info = model::Info( p.system );
		if( info.map )
			continue;
		double x[ 3 ] = { p.start[ 0 ], p.start[ 1 ], p.start[ 2 ] };
		const long long steps = std::llround( 200.0 / info.h );
		for( long long s = 0; s < steps; s += 10 )
		{
			double frob = 0.0;
			for( int col = 0; col < 3; ++col )
			{
				model::Dual d[ 3 ] = { { x[ 0 ], col == 0 ? 1.0 : 0.0 }, { x[ 1 ], col == 1 ? 1.0 : 0.0 }, { x[ 2 ], col == 2 ? 1.0 : 0.0 } };
				model::Dual f[ 3 ];
				model::Evaluate( p.system, p.p, d, f );
				for( const model::Dual& v : f )
					frob += v.d * v.d;
			}
			const double hj = info.h * std::sqrt( frob );
			if( hj > worstHJ )
			{
				worstHJ = hj;
				where   = p.name;
			}
			for( int k = 0; k < 10; ++k )
				model::Step( p.system, p.p, info.h, x );
		}
	}
	Check( worstHJ < 2.0, fmt( "RK4 stable on every flow: h |J|_F at most %.3f (%s), under 2 (RK4 is stable to |h lambda| 2.785 on the real axis, 2.83 on the imaginary; |J|_F bounds |lambda|)", worstHJ, where.c_str() ) );

	//The step plan.
	double owed = 0.0;
	long long total = 0;
	for( int f = 0; f < 118; ++f )
		total += model::PlanSteps( owed, 1.0 / 118.0, 120.0, kMaxStepsPerFrame ).steps;
	double owedCap        = 0.0;
	const model::StepPlan capped = model::PlanSteps( owedCap, 1.0, 1000.0, kMaxStepsPerFrame );
	Check( std::llabs( total - 120 ) <= 1 && capped.steps == kMaxStepsPerFrame && capped.dropped == 1000 - kMaxStepsPerFrame,
	       fmt( "the plan: 120 steps/s at 118 fps is %lld in 1 s (+-1); a 1 s stall takes %d and drops %d", total, capped.steps, capped.dropped ) );
	return 0;
}

//===========================================================================
// --table: Presets.inc, measured again (no GL).
//===========================================================================
int runTable()
{
	std::printf( "//name, system, parameters; centre (tilted), scale, start, mean speed\n"
	             "//GENERATED by `lztest --table`: do not edit the last four columns by hand.\n"
	             "const Preset kPresets[] = {\n" );
	for( int i = 0; i < model::PresetCount(); ++i )
	{
		const model::Preset& p = model::PresetAt( i );
		model::Measured m;
		if( !model::MeasurePreset( p.system, p.p, p.start, model::TableBurn( p.system ), model::TableSpan( p.system ), m ) )
		{
			std::fprintf( stderr, "%s left every box\n", p.name );
			return 1;
		}
		std::printf( "%s\n", model::PresetLine( p, m ).c_str() );
	}
	std::printf( "};\n" );
	return 0;
}

int runPresets()
{
	std::printf( "%-16s %-10s %-44s %-30s %s\n", "shape", "system", "parameters", "centre (tilted)", "scale" );
	for( int i = 0; i < model::PresetCount(); ++i )
	{
		const model::Preset& p        = model::PresetAt( i );
		const model::SystemInfo& info = model::Info( p.system );
		std::string params;
		for( int k = 0; k < info.paramCount; ++k )
			params += fmt( "%s%s=%g", k ? " " : "", info.paramNames[ k ], p.p[ k ] );
		std::printf( "%-16s %-10s %-44s %-30s %.5f\n", p.name, info.name, params.c_str(),
		             fmt( "%.3f %.3f %.3f", p.centre[ 0 ], p.centre[ 1 ], p.centre[ 2 ] ).c_str(), p.scale );
	}
	return 0;
}

//===========================================================================
// --rk4: one point a system, the GPU against double RK4 at the same h.
//
// The bound is DERIVED, not fitted: float rounding is modelled as a random
// error of up to 2^-23 (|x_i| + X) added to each component every step (half
// an ULP of the update's sum plus the rounding of terms of the attractor's
// own size X, its half-width), and an ensemble of 16 double trajectories
// carrying that error shows how far chaos carries it. The GPU must stay
// within 4x the ensemble's widest member (plus 4 ULPs of X, for the first
// steps) at every sample, up to the horizon where rounding of 2^-24 X grows
// to 1% of the attractor at the double reference's Lyapunov exponent:
// T = ln( 0.02 / 2^-24 ) / lambda.
//===========================================================================
int runRk4( const Perturb& perturb )
{
	std::printf( "\n=== rk4: one point a system on the GPU against double RK4, up to the Lyapunov horizon\n" );
	bool allOk = true;
	for( const char* name : kCanonical )
	{
		const int index               = model::PresetIndex( name );
		const model::Preset& p        = model::PresetAt( index );
		const model::SystemInfo& info = model::Info( p.system );
		Rig rig( false );
		if( !rig.Init( 64, 36 ) )
			return 1;
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( name, name );
		rig.plugin.SetGridForTest( 4, 4 );
		rig.Render( 1 );
		const float start[ 3 ] = { static_cast< float >( p.start[ 0 ] ), static_cast< float >( p.start[ 1 ] ), static_cast< float >( p.start[ 2 ] ) };
		Floats load( 16 * 4 );
		for( int i = 0; i < 16; ++i )
			for( int c = 0; c < 3; ++c )
				load[ static_cast< size_t >( i ) * 4 + c ] = start[ c ];
		rig.plugin.LoadStateForTest( 0, load );

		const double X      = 1.0 / p.scale;
		const double lambda = model::ReferenceLyapunov( p.system, p.p, p.start, 50.0, info.map ? 20000.0 : 2000.0 );
		const double T      = std::log( 0.02 / kU ) / lambda;
		const long long total = std::llround( std::ceil( T / info.h ) );
		const int samples   = 100;
		double ref[ 3 ]     = { start[ 0 ], start[ 1 ], start[ 2 ] };
		std::vector< std::array< double, 3 > > members( 16, { ref[ 0 ], ref[ 1 ], ref[ 2 ] } );
		std::mt19937_64 rng( 0x10e2 );
		std::uniform_real_distribution< double > xi( -1.0, 1.0 );
		long long done   = 0;
		bool ok          = true;
		double worstRatio = 0.0, diverged = -1.0;
		for( int k = 1; k <= samples; ++k )
		{
			const long long upTo = total * k / samples;
			const int chunk      = static_cast< int >( upTo - done );
			if( chunk <= 0 )
				continue;
			for( int done2 = 0; done2 < chunk; done2 += 2048 )
				rig.Advance( 0, std::min( 2048, chunk - done2 ) );
			for( int s = 0; s < chunk; ++s )
			{
				model::Step( p.system, p.p, info.h, ref );
				for( auto& m : members )
				{
					model::Step( p.system, p.p, info.h, m.data() );
					for( int c = 0; c < 3; ++c )
						m[ c ] += 2.0 * kU * ( std::fabs( m[ c ] ) + X ) * xi( rng ) * ( info.map && c == 2 ? 0.0 : 1.0 );
				}
			}
			done = upTo;
			const Floats gpu = rig.State( 0 );
			double err = 0.0, spread = 0.0;
			for( int c = 0; c < 3; ++c )
				err += ( gpu[ c ] - ref[ c ] ) * ( gpu[ c ] - ref[ c ] );
			err = std::sqrt( err );
			for( const auto& m : members )
			{
				double d = 0.0;
				for( int c = 0; c < 3; ++c )
					d += ( m[ c ] - ref[ c ] ) * ( m[ c ] - ref[ c ] );
				spread = std::max( spread, std::sqrt( d ) );
			}
			const double bound = 4.0 * spread + 8.0 * kU * X;
			if( !allFinite( { err, bound } ) || err > bound )
				ok = false;
			worstRatio = std::max( worstRatio, std::isfinite( err / bound ) ? err / bound : 1.0e9 );
			if( diverged < 0.0 && err > 0.02 * X )
				diverged = done * info.h;
		}
		allOk = allOk && ok;
		const std::string line = fmt( "%-9s h %-5g lambda %.4f: horizon %.1f (%lld steps), worst |GPU - RK4| / bound %.3f; 1%% of the attractor passed at %s",
		                              name, info.h, lambda, T, total, worstRatio, diverged < 0.0 ? "(not within the horizon)" : fmt( "%.1f", diverged ).c_str() );
		//Apple's software renderer computes sin and cos as approximations far
		//coarser than the 2^-23 a step the bound models (the GPU's are within
		//it). Thomas, Clifford and De Jong are all sines: there the check is
		//reported, not required. The polynomial systems are held as on the GPU.
		const bool transcendental = p.system == model::System::Thomas || p.system == model::System::Clifford || p.system == model::System::DeJong;
		const char* renderer      = std::getenv( "LZTEST_RENDERER" );
		if( transcendental && renderer != nullptr && std::strcmp( renderer, "software" ) == 0 )
			std::printf( "  info  %s (software renderer: its sin/cos are outside the bound's rounding model; not required)\n", line.c_str() );
		else
			Check( ok, line );
	}
	(void)allOk;
	return 0;
}

//===========================================================================
// --lyapunov: Benettin's method on GPU point pairs.
//
// 2048 pairs a system. Each starts on a point of a double trajectory (10
// model seconds apart, 100 iterations for a map, so the starts are
// independent), with a partner d0 = 1e-4 X away in a hashed direction (X:
// the attractor's radius). Every tau the separation is read back, log( d /
// d0 ) added to the pair's sum, and the partner put back d0 away ALONG the
// separation. lambda is the pairs' mean rate; its standard error their
// spread in 16 blocks of neighbours.
//
// The same pairs, the same d0, tau and span, run again on the CPU (the
// first 256) with every RK4 stage rounded to float, the GPU's arithmetic:
// the GPU's first 256 must agree within 4 combined standard errors. The same
// run in double is printed beside it, and the variational double reference
// (ReferenceLyapunov, 4000 model s) beside that. Where a value is published
// (Lorenz, Rossler, Chen) all 2048 are held to it too, the last quoted digit
// counted as its error.
//
// The trap: float rounding -- 2^-24 of each coordinate a step, against a
// separation of 1e-4 X -- adds to the measured rate. On a fast system it is
// lost in the noise; on a slow one it is not: Thomas near b = 0.208 (lambda
// ~0.007 in double) measures 0.016 in float, Aizawa and Rossler Wolf ~5%
// high. That is the method's floor in float, not a wrong integration (--rk4
// holds the trajectory to double RK4, --measure the cloud to the measure).
//===========================================================================
struct LyapunovCase
{
	const char* name;
	double tau; ///< model time between renormalisations (a map: iterations)
	double span;///< each pair's run
};

const LyapunovCase kLyapunovCases[] = {
	{ "Lorenz", 0.1, 200.0 },  { "Lorenz Wolf", 0.1, 200.0 }, { "Aizawa", 0.5, 1000.0 },
	{ "Thomas", 2.0, 4000.0 },  { "Halvorsen", 0.1, 400.0 },   { "Rossler", 1.0, 3000.0 },
	{ "Rossler Wolf", 1.0, 3000.0 }, { "Dadras", 0.2, 600.0 }, { "Chen", 0.05, 100.0 },
	{ "Clifford", 1.0, 2000.0 }, { "De Jong", 1.0, 2000.0 },
};

struct RateStats
{
	double mean = 0.0, se = 0.0;
	int collapsed = 0;///< renormalisations where the pair had met (a map can fold two floats together)
	bool finite = true;
};

/// The mean of per-pair rates, its standard error from 16 blocks of
/// neighbouring pairs: neighbours start 10 model seconds apart on one
/// trajectory, and a slowly mixing system (Rossler, Aizawa) keeps them
/// correlated longer than that, which a per-pair error would ignore.
RateStats rateStats( const std::vector< double >& rates, size_t count )
{
	RateStats r;
	constexpr size_t kBlocks = 16;
	const size_t per         = count / kBlocks;
	double blocks[ kBlocks ] = {};
	for( size_t b = 0; b < kBlocks; ++b )
	{
		for( size_t i = 0; i < per; ++i )
			blocks[ b ] += rates[ b * per + i ] / static_cast< double >( per );
		r.mean += blocks[ b ] / kBlocks;
	}
	double var = 0.0;
	for( double v : blocks )
		var += ( v - r.mean ) * ( v - r.mean );
	r.se = std::sqrt( var / ( kBlocks - 1.0 ) / kBlocks );
	return r;
}

/// The CPU's run of the same pairs, in T storage (double, or float at every
/// RK4 stage: the GPU's rounding).
template< typename T >
RateStats cpuBenettin( const model::Preset& p, const std::vector< std::array< double, 3 > >& refs,
                       const std::vector< std::array< double, 3 > >& offsets, int count, int every, int rounds, double d0 )
{
	const model::SystemInfo& info = model::Info( p.system );
	std::vector< double > rates;
	for( int i = 0; i < count; ++i )
	{
		T a[ 3 ], b[ 3 ];
		for( int k = 0; k < 3; ++k )
		{
			a[ k ] = static_cast< T >( refs[ i ][ k ] );
			b[ k ] = static_cast< T >( static_cast< double >( a[ k ] ) + offsets[ i ][ k ] );
		}
		double sum = 0.0;
		for( int r = 0; r < rounds; ++r )
		{
			for( int s = 0; s < every; ++s )
			{
				model::Step( p.system, p.p, info.h, a );
				model::Step( p.system, p.p, info.h, b );
			}
			double d[ 3 ], len = 0.0;
			for( int k = 0; k < 3; ++k )
			{
				d[ k ] = static_cast< double >( b[ k ] ) - a[ k ];
				len += d[ k ] * d[ k ];
			}
			len = std::sqrt( len );
			if( !( len > 0.0 ) )
				continue;
			sum += std::log( len / d0 );
			for( int k = 0; k < 3; ++k )
				b[ k ] = static_cast< T >( a[ k ] + d[ k ] * d0 / len );
		}
		rates.push_back( sum / ( rounds * every * info.h ) );
	}
	return rateStats( rates, rates.size() );
}

int runLyapunov( const Perturb& perturb )
{
	std::printf( "\n=== lyapunov: the largest exponent from 2048 GPU point pairs (Benettin), against the same pairs on the CPU in float (and double)\n" );
	constexpr int kPairs = 2048, kCpuPairs = 256;
	for( const LyapunovCase& c : kLyapunovCases )
	{
		const model::Preset& p        = model::PresetAt( model::PresetIndex( c.name ) );
		const model::SystemInfo& info = model::Info( p.system );
		Rig rig( false );
		if( !rig.Init( 64, 36 ) )
			return 1;
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( c.name, c.name );
		rig.plugin.SetGridForTest( 64, 64 );
		rig.Render( 1 );

		const double X  = 1.0 / p.scale;
		const double d0 = 1.0e-4 * X;
		const auto refs = trajectory( p, 50.0, info.map ? 100.0 : 10.0, kPairs );
		std::vector< std::array< double, 3 > > offset( kPairs );
		Floats load( static_cast< size_t >( 2 * kPairs ) * 4 );
		std::mt19937_64 rng( 0x1a9 );
		std::normal_distribution< double > gauss;
		for( int i = 0; i < kPairs; ++i )
		{
			double v[ 3 ] = { gauss( rng ), gauss( rng ), info.map ? 0.0 : gauss( rng ) };
			const double n = std::sqrt( v[ 0 ] * v[ 0 ] + v[ 1 ] * v[ 1 ] + v[ 2 ] * v[ 2 ] );
			for( int k = 0; k < 3; ++k )
			{
				offset[ i ][ k ]                                   = d0 * v[ k ] / n;
				const float a                                      = static_cast< float >( refs[ i ][ k ] );
				load[ static_cast< size_t >( 2 * i ) * 4 + k ]     = a;
				load[ static_cast< size_t >( 2 * i + 1 ) * 4 + k ] = static_cast< float >( a + offset[ i ][ k ] );
			}
		}
		rig.plugin.LoadStateForTest( 0, load );
		const int every  = std::max( 1, static_cast< int >( std::llround( c.tau / info.h ) ) );
		const int rounds = static_cast< int >( std::llround( c.span / ( every * info.h ) ) );
		std::vector< double > sum( kPairs, 0.0 );
		RateStats gpu;
		for( int r = 0; r < rounds; ++r )
		{
			rig.Advance( 0, every );
			Floats s = rig.State( 0 );
			for( int i = 0; i < kPairs; ++i )
			{
				float* a = &s[ static_cast< size_t >( 2 * i ) * 4 ];
				float* b = &s[ static_cast< size_t >( 2 * i + 1 ) * 4 ];
				double d[ 3 ], len = 0.0;
				for( int k = 0; k < 3; ++k )
				{
					d[ k ] = static_cast< double >( b[ k ] ) - a[ k ];
					len += d[ k ] * d[ k ];
				}
				len = std::sqrt( len );
				if( !std::isfinite( len ) )
					gpu.finite = false;
				if( !( len > 0.0 ) )
				{
					++gpu.collapsed;
					continue;
				}
				sum[ i ] += std::log( len / d0 );
				for( int k = 0; k < 3; ++k )
					b[ k ] = static_cast< float >( a[ k ] + ( perturb.wrongRenorm ? offset[ i ][ k ] : d[ k ] * d0 / len ) );
			}
			rig.plugin.LoadStateForTest( 0, s );
		}
		std::vector< double > rates;
		for( double v : sum )
			rates.push_back( v / ( rounds * every * info.h ) );
		//All 2048 against the literature; the first 256, the CPU's pairs,
		//against the CPU.
		const RateStats g = rateStats( rates, rates.size() );
		gpu.mean          = g.mean;
		gpu.se            = g.se;
		const RateStats same = rateStats( rates, kCpuPairs );
		const RateStats cpuDouble = cpuBenettin< double >( p, refs, offset, kCpuPairs, every, rounds, d0 );
		const RateStats cpuFloat  = cpuBenettin< float >( p, refs, offset, kCpuPairs, every, rounds, d0 );
		const RateStats& ref      = cpuFloat;
		const double tol          = 4.0 * std::sqrt( same.se * same.se + ref.se * ref.se );
		const double variational  = model::ReferenceLyapunov( p.system, p.p, p.start, 50.0, info.map ? 4.0e5 : 4000.0 );
		const bool collapsedFew   = gpu.collapsed <= kPairs * rounds / 1000;
		const bool okRef = gpu.finite && collapsedFew && allFinite( { gpu.mean, gpu.se, same.mean, ref.mean, tol } ) && std::fabs( same.mean - ref.mean ) <= tol;
		std::string line = fmt( "%-12s GPU %.4f +- %.4f (2048 pairs); the first 256: GPU %.4f +- %.4f, CPU %s %.4f +- %.4f: |diff| %.4f, bound %.4f", c.name,
		                        gpu.mean, gpu.se, same.mean, same.se, "float", ref.mean, ref.se,
		                        std::fabs( same.mean - ref.mean ), tol );
		line += fmt( " (in double %.4f +- %.4f)", cpuDouble.mean, cpuDouble.se );
		line += fmt( "; variational %.4f", variational );
		if( gpu.collapsed > 0 )
			line += fmt( "; %d of %d renormalisations met (bound 0.1%%)", gpu.collapsed, kPairs * rounds );
		const model::Published pub = model::PublishedLyapunov( model::PresetIndex( c.name ) );
		bool okPub = true;
		if( pub.source[ 0 ] != '\0' )
		{
			const double tolPub = 4.0 * std::sqrt( gpu.se * gpu.se + pub.digit * pub.digit );
			okPub               = std::fabs( gpu.mean - pub.lambda ) <= tolPub;
			line += fmt( "; published %.*f (%s): |diff| %.4f, bound %.4f", pub.decimals, pub.lambda, pub.source, std::fabs( gpu.mean - pub.lambda ), tolPub );
		}
		Check( okRef && okPub, line );
	}
	return 0;
}

//===========================================================================
// --measure: the cloud is the invariant measure.
//
// The GPU's points, after a burn-in from the seed ball, are N samples of the
// attractor's natural measure; a long double trajectory's time average is
// the same measure. Means are compared within 4 combined standard errors
// (the cloud's: its spread over sqrt N; the trajectory's: batch means of 20).
// Histograms are compared bin by bin against both variances: for Lorenz a
// chi-square on z; for the maps the L1 distance of the 2-D density, against
// the L1 that the two sampling noises alone would give (its mean plus six of
// its standard deviations).
//===========================================================================
struct BatchStats
{
	std::vector< double > mean, se;
};

/// Batch means of `values( x )` along a double trajectory: 20 batches.
BatchStats batchMeans( const model::Preset& p, double burn, long long steps, int count,
                       const std::function< void( const double*, std::vector< double >& ) >& values )
{
	const model::SystemInfo& info = model::Info( p.system );
	double x[ 3 ] = { p.start[ 0 ], p.start[ 1 ], p.start[ 2 ] };
	for( long long i = 0; i < std::llround( burn / info.h ); ++i )
		model::Step( p.system, p.p, info.h, x );
	constexpr int kBatches = 20;
	std::vector< std::vector< double > > sums( kBatches, std::vector< double >( count, 0.0 ) );
	std::vector< double > v( count );
	const long long per = steps / kBatches;
	for( int b = 0; b < kBatches; ++b )
		for( long long i = 0; i < per; ++i )
		{
			model::Step( p.system, p.p, info.h, x );
			std::fill( v.begin(), v.end(), 0.0 );
			values( x, v );
			for( int k = 0; k < count; ++k )
				sums[ b ][ k ] += v[ k ];
		}
	BatchStats out;
	out.mean.assign( count, 0.0 );
	out.se.assign( count, 0.0 );
	for( int k = 0; k < count; ++k )
	{
		double m = 0.0, var = 0.0;
		for( int b = 0; b < kBatches; ++b )
			m += sums[ b ][ k ] / per / kBatches;
		for( int b = 0; b < kBatches; ++b )
		{
			const double d = sums[ b ][ k ] / per - m;
			var += d * d;
		}
		out.mean[ k ] = m;
		out.se[ k ]   = std::sqrt( var / ( kBatches - 1 ) / kBatches );
	}
	return out;
}

/// The GPU cloud of a preset after `burn` model time from the seed ball.
Floats cloudOf( const char* name, int gw, int gh, double burn, const Perturb& perturb )
{
	Rig rig( false );
	if( !rig.Init( 64, 36 ) )
		return {};
	rig.plugin.SetTestFlagsForTest( perturb.flags );
	rig.Quiet();
	rig.Shapes( name, name );
	rig.plugin.SetGridForTest( gw, gh );
	rig.Render( 1 );
	rig.Warm( burn );
	return rig.State( 0 );
}

int runMeasure( const Perturb& perturb )
{
	std::printf( "\n=== measure: the GPU cloud against a long double time average\n" );
	{
		const model::Preset& p = model::PresetAt( model::PresetIndex( "Lorenz" ) );
		const Floats cloud     = cloudOf( "Lorenz", 256, 256, 100.0, perturb );
		const size_t n         = cloud.size() / 4;
		constexpr int kBins    = 25;
		const double zLo = 0.0, zHi = 50.0;
		auto bin = [ & ]( double z ) { return std::clamp( static_cast< int >( std::floor( ( z - zLo ) / ( zHi - zLo ) * kBins ) ), 0, kBins - 1 ); };
		double sz = 0.0, sz2 = 0.0, sx2 = 0.0, sx4 = 0.0;
		std::vector< double > hist( kBins, 0.0 );
		bool finite = n > 0;
		for( size_t i = 0; i < n; ++i )
		{
			const double x = cloud[ i * 4 ], z = cloud[ i * 4 + 2 ];
			finite = finite && std::isfinite( x ) && std::isfinite( z );
			sz += z;
			sz2 += z * z;
			sx2 += x * x;
			sx4 += x * x * x * x;
			hist[ bin( z ) ] += 1.0;
		}
		const double N = static_cast< double >( n );
		const double mz = sz / N, mx2 = sx2 / N;
		const double seZ = std::sqrt( ( sz2 / N - mz * mz ) / N ), seX2 = std::sqrt( ( sx4 / N - mx2 * mx2 ) / N );
		//The reference: 20 000 model seconds, 20 batches.
		const BatchStats ref = batchMeans( p, 100.0, std::llround( 20000.0 / model::Info( p.system ).h ), 2 + kBins,
		                                   [ & ]( const double* x, std::vector< double >& v ) {
			                                   v[ 0 ]               = x[ 2 ];
			                                   v[ 1 ]               = x[ 0 ] * x[ 0 ];
			                                   v[ 2 + bin( x[ 2 ] ) ] = 1.0;
		                                   } );
		const double tolZ  = 4.0 * std::sqrt( seZ * seZ + ref.se[ 0 ] * ref.se[ 0 ] );
		const double tolX2 = 4.0 * std::sqrt( seX2 * seX2 + ref.se[ 1 ] * ref.se[ 1 ] );
		Check( finite && std::fabs( mz - ref.mean[ 0 ] ) <= tolZ,
		       fmt( "Lorenz <z>: GPU cloud (65 536 points, 100 s in) %.3f, double average %.3f: |diff| %.3f, bound %.3f (literature ~23.5)", mz,
		            ref.mean[ 0 ], std::fabs( mz - ref.mean[ 0 ] ), tolZ ) );
		Check( finite && std::fabs( mx2 - ref.mean[ 1 ] ) <= tolX2,
		       fmt( "Lorenz <x^2>: GPU %.3f, double %.3f: |diff| %.3f, bound %.3f; beta <z> = %.3f (the identity <x^2> = beta <z>)", mx2,
		            ref.mean[ 1 ], std::fabs( mx2 - ref.mean[ 1 ] ), tolX2, p.p[ 2 ] * ref.mean[ 0 ] ) );
		double chi2 = 0.0;
		int df      = -1;
		for( int b = 0; b < kBins; ++b )
		{
			const double pRef = ref.mean[ 2 + b ];
			if( pRef * N < 5.0 )
				continue;
			const double var = pRef * ( 1.0 - pRef ) / N + ref.se[ 2 + b ] * ref.se[ 2 + b ];
			chi2 += ( hist[ b ] / N - pRef ) * ( hist[ b ] / N - pRef ) / var;
			++df;
		}
		const double chiBound = df + 6.0 * std::sqrt( 2.0 * df );
		Check( finite && df > 10 && chi2 <= chiBound,
		       fmt( "Lorenz z histogram, %d bins over [0, 50]: chi-square %.1f on %d degrees of freedom, bound %.1f (df + 6 sd)", kBins, chi2, df,
		            chiBound ) );
	}
	for( const char* name : { "Clifford", "De Jong" } )
	{
		const model::Preset& p = model::PresetAt( model::PresetIndex( name ) );
		const Floats cloud     = cloudOf( name, 1024, 1024, 200.0, perturb );
		const size_t n         = cloud.size() / 4;
		constexpr int kSide    = 64;
		//The box in system coordinates (maps have no tilt): centre +- 1/scale.
		const double lo[ 2 ] = { p.centre[ 0 ] - 1.0 / p.scale, p.centre[ 1 ] - 1.0 / p.scale };
		const double span    = 2.0 / p.scale;
		auto cell = [ & ]( double x, double y ) {
			const int i = std::clamp( static_cast< int >( std::floor( ( x - lo[ 0 ] ) / span * kSide ) ), 0, kSide - 1 );
			const int j = std::clamp( static_cast< int >( std::floor( ( y - lo[ 1 ] ) / span * kSide ) ), 0, kSide - 1 );
			return j * kSide + i;
		};
		std::vector< double > hist( kSide * kSide, 0.0 );
		bool finite = n > 0;
		for( size_t i = 0; i < n; ++i )
		{
			finite = finite && std::isfinite( cloud[ i * 4 ] ) && std::isfinite( cloud[ i * 4 + 1 ] );
			hist[ cell( cloud[ i * 4 ], cloud[ i * 4 + 1 ] ) ] += 1.0;
		}
		const BatchStats ref = batchMeans( p, 1000.0, 20000000LL, kSide * kSide,
		                                   [ & ]( const double* x, std::vector< double >& v ) { v[ cell( x[ 0 ], x[ 1 ] ) ] = 1.0; } );
		const double N = static_cast< double >( n );
		double l1 = 0.0, expect = 0.0, var = 0.0;
		for( int k = 0; k < kSide * kSide; ++k )
		{
			const double pRef  = ref.mean[ k ];
			const double sigma2 = pRef * ( 1.0 - pRef ) / N + ref.se[ k ] * ref.se[ k ];
			l1 += std::fabs( hist[ k ] / N - pRef );
			expect += std::sqrt( 2.0 / kPi * sigma2 );
			var += ( 1.0 - 2.0 / kPi ) * sigma2;
		}
		const double bound = expect + 6.0 * std::sqrt( var );
		Check( finite && l1 <= bound,
		       fmt( "%-8s 2-D density, %dx%d cells, 1M GPU points against 2e7 double iterations: L1 %.4f, sampling noise alone %.4f, bound %.4f",
		            name, kSide, kSide, l1, expect, bound ) );
	}
	return 0;
}

//===========================================================================
// --bounds: the table's normalisation, measured again; the cloud in its box;
// the fill at Zoom 1.
//===========================================================================
int runBounds( const Perturb& perturb )
{
	std::printf( "\n=== bounds: every preset's box, the normalisation, the fill at Zoom 1\n" );
	//The table against a fresh double measurement from its own start: the
	//sphere of 20 000 model seconds (4e6 iterations) is set by rare
	//excursions, so two runs agree to a few hundredths, not to rounding.
	double worstCentre = 0.0, worstScale = 0.0;
	bool measured      = true;
	for( int i = 0; i < model::PresetCount(); ++i )
	{
		const model::Preset& p = model::PresetAt( i );
		model::Measured m;
		if( !model::MeasurePreset( p.system, p.p, p.start, model::TableBurn( p.system ), model::TableSpan( p.system ), m ) )
		{
			measured = false;
			continue;
		}
		for( int k = 0; k < 3; ++k )
			worstCentre = std::max( worstCentre, std::fabs( m.centre[ k ] - p.centre[ k ] ) * p.scale );
		worstScale = std::max( worstScale, std::fabs( m.scale / p.scale - 1.0 ) );
	}
	Check( measured && worstCentre <= 0.03 && worstScale <= 0.03,
	       fmt( "the table, measured again from each start: centres within %.4f of the sphere, scales within %.2f%% (bound 0.03, 3%%)", worstCentre,
	            100.0 * worstScale ) );

	for( const auto& size : kRasters )
		for( int i = 0; i < model::PresetCount(); ++i )
		{
			const model::Preset& p = model::PresetAt( i );
			Rig rig( false );
			if( !rig.Init( size.first, size.second ) )
				return 1;
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Shapes( p.name, p.name );
			rig.Set( PT_YAW, ParamFromYaw( 0.0 ) );
			rig.Set( PT_PITCH, ParamFromPitch( 0.0 ) );
			rig.Set( PT_ZOOM, ParamFromZoom( 1.0 ) );
			rig.Render( 1 );
			rig.Warm( model::Info( p.system ).map ? 200.0 : 100.0 * model::Info( p.system ).timeScale );
			//The cloud, normalised as the plugin draws it.
			//The reach is the radius holding all but 1e-4 of the cloud (6 of
			//64k points): 64k points over 100 turns sample excursions rarer
			//than the table's one trajectory saw. Dadras sends one point in
			//65 536 to 1.1-1.24 of its sphere and back (moving: 1.238 at 150
			//model s, 1.106 at 600). One point is invisible; a sphere that
			//let 1e-4 of the cloud out would not be.
			const Floats s = rig.State( 0 );
			std::vector< double > radii;
			radii.reserve( s.size() / 4 );
			for( size_t k = 0; k < s.size(); k += 4 )
			{
				const double x[ 3 ] = { s[ k ], s[ k + 1 ], s[ k + 2 ] };
				double n[ 3 ];
				model::Normalise( p, x, n );
				const double r = std::sqrt( n[ 0 ] * n[ 0 ] + n[ 1 ] * n[ 1 ] + n[ 2 ] * n[ 2 ] );
				radii.push_back( std::isfinite( r ) ? r : 1.0e9 );
			}
			std::sort( radii.begin(), radii.end() );
			const size_t keep  = radii.size() - 1 - radii.size() / 10000;
			const double reach = radii.empty() ? 0.0 : radii[ keep ];
			const double far   = radii.empty() ? 0.0 : radii.back();
			//The fill: the lit pixels' extent, in frame heights.
			const Floats d = viewOf( rig, 1 );
			int x0 = size.first, x1 = -1, y0 = size.second, y1 = -1;
			for( int y = 0; y < size.second; ++y )
				for( int x = 0; x < size.first; ++x )
					if( d[ static_cast< size_t >( y ) * size.first + x ] > 0.0f )
					{
						x0 = std::min( x0, x );
						x1 = std::max( x1, x );
						y0 = std::min( y0, y );
						y1 = std::max( y1, y );
					}
			const double fill  = std::max( x1 - x0 + 1, y1 - y0 + 1 ) / static_cast< double >( size.second );
			const bool inside  = x0 > 0 && y0 > 0 && x1 < size.first - 1 && y1 < size.second - 1;
			//64k points over 100 turns sample the rare extremes more than the
			//table's one trajectory: they may pass its sphere by 5%, which
			//the camera's 0.95 fill keeps in the frame. The lit extent is the
			//shape's own (a Rossler disc seen edge-on is short); its rare z
			//spikes set its sphere, which 64k points reach 0.83 of.
			const bool ok = std::isfinite( reach ) && reach >= 0.8 && reach <= 1.05 && inside && fill >= 0.3 && fill <= 1.0;
			if( !ok || i == 0 || std::getenv( "LZTEST_VERBOSE" ) )
				Check( ok, fmt( "%dx%d %-15s all but 1e-4 of the cloud within %.3f of its sphere (bound 0.8-1.05; the farthest point %.3f); lit %.2f frame heights (0.3-1), inside the frame: %s",
				                size.first, size.second, p.name, reach, far, fill, inside ? "yes" : "no" ) );
			if( i == model::PresetCount() - 1 )
				Check( true, fmt( "%dx%d: all %d presets in their boxes and filling the frame", size.first, size.second, model::PresetCount() ) );
		}
	return 0;
}

//===========================================================================
// --fps: 10 s of a host at 60, 118 and 144 fps.
//===========================================================================
int runFps( const Perturb& perturb )
{
	std::printf( "\n=== fps: 10 s of a host at 60, 118 and 144 fps, Lorenz at Speed 1x (6 model s), Orbit 6 deg/s\n" );
	for( const auto& size : kRasters )
	{
		std::vector< double > modelTime, orbit, meanZ;
		std::vector< long long > steps;
		std::vector< Floats > states;
		for( double fps : { 60.0, 118.0, 144.0 } )
		{
			Rig rig( false );
			if( !rig.Init( size.first, size.second ) )
				return 1;
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Shapes( "Lorenz", "Lorenz" );
			rig.Set( PT_SPEED, ParamFromSpeed( 1.0 ) );
			rig.Set( PT_ORBIT, ParamFromOrbit( 6.0 ) );
			rig.Set( PT_SEED_SIZE, ParamFromSeedSize( 0.05 ) );
			rig.fps = fps;
			rig.Render( static_cast< int >( std::lround( 10.0 * fps ) ) + 1 );
			const FrameState& f = rig.plugin.LastFrame();
			modelTime.push_back( f.slot[ 0 ].modelTime );
			steps.push_back( f.slot[ 0 ].steps );
			orbit.push_back( f.orbitTotal );
			states.push_back( rig.State( 0 ) );
			double z = 0.0;
			for( size_t k = 2; k < states.back().size(); k += 4 )
				z += states.back()[ k ];
			meanZ.push_back( z / ( states.back().size() / 4 ) );
		}
		const double h     = model::Info( model::System::Lorenz ).h;
		const double rate  = OrbitFromParam( ParamFromOrbit( 6.0 ) );
		bool sameTime      = true, sameOrbit = true;
		for( size_t i = 0; i < 3; ++i )
		{
			sameTime  = sameTime && std::fabs( modelTime[ i ] - 6.0 ) <= h * 1.0001;
			sameOrbit = sameOrbit && std::fabs( orbit[ i ] - 10.0 * rate ) <= 1.0e-9 * 10.0 * std::fabs( rate );
		}
		Check( sameTime && sameOrbit,
		       fmt( "%dx%d: model time %.4f / %.4f / %.4f (want 6 +- one step, %g); orbit %.6f / %.6f / %.6f deg (want %.6f)", size.first,
		            size.second, modelTime[ 0 ], modelTime[ 1 ], modelTime[ 2 ], h, orbit[ 0 ], orbit[ 1 ], orbit[ 2 ], 10.0 * rate ) );
		//The same number of the same steps from the same seed is the same
		//cloud, bit for bit, however the frames cut the steps up. A step more
		//or less is compared as statistics.
		int identical = 0, compared = 0;
		for( size_t i = 1; i < 3; ++i )
			if( steps[ i ] == steps[ 0 ] )
			{
				++compared;
				identical += states[ i ] == states[ 0 ] ? 1 : 0;
			}
		double spread = 0.0;
		for( double z : meanZ )
			spread = std::max( spread, std::fabs( z - meanZ[ 0 ] ) );
		Check( identical == compared && spread <= 0.05 * std::fabs( meanZ[ 0 ] ),
		       fmt( "%dx%d: steps %lld / %lld / %lld; %d of %d runs with equal steps bit-identical; the cloud's <z> %.3f / %.3f / %.3f", size.first,
		            size.second, steps[ 0 ], steps[ 1 ], steps[ 2 ], identical, compared, meanZ[ 0 ], meanZ[ 1 ], meanZ[ 2 ] ) );
	}
	return 0;
}

//===========================================================================
// --count: brightness independent of Count; noise as 1/sqrt(N).
//===========================================================================
int runCount( const Perturb& perturb )
{
	std::printf( "\n=== count: the same brightness at 64k, 1M and 4M points; the noise falls as 1/sqrt(N)\n" );
	//The splat's sampled mass varies with where in a pixel it lands; its
	//relative spread over sub-pixel offsets bounds how far a mean of N
	//points can stray from 1 (4 standard errors at N = 64k).
	const double radius = 0.5 + 0.5 * PointSizeFromParam( ParamFromPointSize( 1.5 ) );
	double m1 = 0.0, m2 = 0.0;
	for( int a = 0; a < 32; ++a )
		for( int b = 0; b < 32; ++b )
		{
			const double ox = ( a + 0.5 ) / 32.0, oy = ( b + 0.5 ) / 32.0;
			double mass = 0.0;
			for( int y = -4; y <= 4; ++y )
				for( int x = -4; x <= 4; ++x )
				{
					const double dx = x + 0.5 - ox, dy = y + 0.5 - oy, r2 = ( dx * dx + dy * dy ) / ( radius * radius );
					if( r2 < 1.0 )
						mass += ( 1.0 - r2 ) * ( 1.0 - r2 );
				}
			mass /= kPi * radius * radius / 3.0;
			m1 += mass / 1024.0;
			m2 += mass * mass / 1024.0;
		}
	const double spread = std::sqrt( std::max( 0.0, m2 - m1 * m1 ) );
	for( const auto& size : kRasters )
	{
		struct Run
		{
			int option;
			double brightness, noise;
		};
		std::vector< Run > runs = { { 0, 0, 0 }, { 4, 0, 0 }, { 6, 0, 0 } };
		for( Run& r : runs )
		{
			Rig rig( false );
			if( !rig.Init( size.first, size.second ) )
				return 1;
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Shapes( "Lorenz", "Lorenz" );
			rig.Set( PT_COUNT, static_cast< float >( r.option ) );
			rig.Set( PT_POINT_SIZE, ParamFromPointSize( 1.5 ) );
			rig.Set( PT_SEED_SIZE, ParamFromSeedSize( 0.05 ) );
			rig.Render( 1 );
			rig.Warm( 60.0 );
			const Floats a = viewOf( rig, 1 );
			rig.Warm( 30.0 );
			const Floats b = viewOf( rig, 1 );
			r.brightness   = 0.5 * ( meanOf( a ) + meanOf( b ) );
			double diff2 = 0.0;
			for( size_t k = 0; k < a.size(); ++k )
				diff2 += ( static_cast< double >( a[ k ] ) - b[ k ] ) * ( static_cast< double >( a[ k ] ) - b[ k ] );
			r.noise = std::sqrt( diff2 / a.size() / 2.0 );
		}
		const double tol = 4.0 * spread / std::sqrt( 65536.0 );
		bool same        = true;
		for( const Run& r : runs )
			same = same && std::isfinite( r.brightness ) && std::fabs( r.brightness - 1.0 ) <= tol + 4.0 * kU;
		//The gain is W H / ( N pi R^2 / 3 ): each point adds W H / N in all,
		//so with every point in the frame (the unit sphere is) the mean
		//density is 1 at every Count, up to where in its pixel each lands.
		Check( same, fmt( "%dx%d: mean density %.5f / %.5f / %.5f at 64k / 1M / 4M, want 1 (bound %.5f: the splat mass's spread %.3f over sqrt 64k)",
		                  size.first, size.second, runs[ 0 ].brightness, runs[ 1 ].brightness, runs[ 2 ].brightness, tol, spread ) );
		const double r16 = runs[ 0 ].noise / runs[ 1 ].noise, r4 = runs[ 1 ].noise / runs[ 2 ].noise;
		Check( std::isfinite( r16 ) && std::isfinite( r4 ) && std::fabs( r16 / 4.0 - 1.0 ) <= 0.1 && std::fabs( r4 / 2.0 - 1.0 ) <= 0.1,
		       fmt( "%dx%d: pixel noise %.4f / %.4f / %.4f: 64k/1M %.3f (want 4), 1M/4M %.3f (want 2), within 10%%", size.first, size.second,
		            runs[ 0 ].noise, runs[ 1 ].noise, runs[ 2 ].noise, r16, r4 ) );
	}
	return 0;
}

//===========================================================================
// --morph: the ends are A and B bit for bit; the middle interpolates.
//===========================================================================
int runMorph( const Perturb& perturb )
{
	std::printf( "\n=== morph: Morph 0 is Shape A and Morph 1 is Shape B, bit for bit; the middle is between\n" );
	auto run = [ & ]( const char* a, const char* b, float morph, int width, int height, const Floats* load, FrameState* last ) {
		Rig rig( false );
		rig.Init( width, height );
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( a, b );
		rig.Set( PT_MORPH, morph );
		rig.Set( PT_SPEED, ParamFromSpeed( 1.0 ) );
		rig.Set( PT_ORBIT, ParamFromOrbit( 10.0 ) );
		rig.Render( 1 );
		if( load )
			rig.plugin.LoadStateForTest( 0, *load );
		rig.Render( 60 );
		if( last )
			*last = rig.plugin.LastFrame();
		return std::make_pair( rig.Output(), rig.State( 0 ) );
	};
	for( const auto& size : kRasters )
	{
		const int w = size.first, h = size.second;
		//One system: the cloud is the same points, run with blended
		//parameters. Both runs start from the same loaded cloud.
		Floats cloud;
		{
			Rig rig( false );
			rig.Init( 64, 36 );
			rig.Quiet();
			rig.Shapes( "Lorenz", "Lorenz" );
			rig.Render( 1 );
			rig.Warm( 20.0 );
			cloud = rig.State( 0 );
		}
		const auto end1  = run( "Lorenz", "Lorenz Wolf", 1.0f, w, h, &cloud, nullptr );
		const auto onlyB = run( perturb.morphAgainstA ? "Lorenz" : "Lorenz Wolf", perturb.morphAgainstA ? "Lorenz" : "Lorenz Wolf", 0.0f, w, h, &cloud, nullptr );
		const auto end0  = run( "Lorenz", "Lorenz Wolf", 0.0f, w, h, &cloud, nullptr );
		const auto onlyA = run( "Lorenz", "Lorenz", 0.0f, w, h, &cloud, nullptr );
		FrameState mid;
		const auto half  = run( "Lorenz", "Lorenz Wolf", 0.5f, w, h, &cloud, &mid );
		const model::Preset& A = model::PresetAt( model::PresetIndex( "Lorenz" ) );
		const model::Preset& B = model::PresetAt( model::PresetIndex( "Lorenz Wolf" ) );
		bool midParams         = true;
		for( int k = 0; k < 3; ++k )
			midParams = midParams && mid.slot[ 0 ].params[ k ] == 0.5 * A.p[ k ] + 0.5 * B.p[ k ];
		Check( end1 == onlyB && end0 == onlyA,
		       fmt( "%dx%d one system (Lorenz to Lorenz Wolf), 60 frames moving: Morph 1 is Lorenz Wolf alone and Morph 0 Lorenz alone, picture and "
		            "state bit for bit",
		            w, h ) );
		Check( midParams && half.first != end0.first && half.first != end1.first,
		       fmt( "%dx%d Morph 0.5 runs sigma %.3f rho %.3f beta %.4f, the midpoint, and draws neither end", w, h, mid.slot[ 0 ].params[ 0 ],
		            mid.slot[ 0 ].params[ 1 ], mid.slot[ 0 ].params[ 2 ] ) );

		//Two systems: two clouds, drawn blended in their own boxes.
		FrameState f1, f0, fm;
		const auto x1 = run( "Lorenz", "Aizawa", 1.0f, w, h, nullptr, &f1 );
		const auto xb = run( perturb.morphAgainstA ? "Lorenz" : "Aizawa", perturb.morphAgainstA ? "Lorenz" : "Aizawa", 0.0f, w, h, nullptr, nullptr );
		const auto x0 = run( "Lorenz", "Aizawa", 0.0f, w, h, nullptr, &f0 );
		const auto xa = run( "Lorenz", "Lorenz", 0.0f, w, h, nullptr, nullptr );
		const auto xm = run( "Lorenz", "Aizawa", 0.5f, w, h, nullptr, &fm );
		Check( x1.first == xb.first && x0.first == xa.first && f1.drawMode == 1 && f0.drawMode == 0 && fm.drawMode == 2 && f1.cross,
		       fmt( "%dx%d two systems (Lorenz to Aizawa): Morph 1 is Aizawa alone, Morph 0 Lorenz alone, bit for bit; draw modes %d / %d / %d", w,
		            h, f0.drawMode, fm.drawMode, f1.drawMode ) );
		Check( xm.first != x0.first && xm.first != x1.first, fmt( "%dx%d Morph 0.5 across systems draws the blend, neither end", w, h ) );
	}
	return 0;
}

//===========================================================================
// --camera: known points land on the analytic pixel.
//===========================================================================
int runCamera( const Perturb& perturb )
{
	std::printf( "\n=== camera: points at known places land on the pixel the projection puts them on\n" );
	struct Pose
	{
		const char* shape;
		double yaw, pitch, zoom;
	};
	const Pose poses[] = { { "Lorenz", 0.0, 0.0, 1.0 }, { "Lorenz", 35.0, -20.0, 1.7 }, { "Aizawa", -120.0, 60.0, 0.6 }, { "Clifford", 40.0, 30.0, 1.3 } };
	for( const auto& size : kRasters )
		for( const Pose& pose : poses )
		{
			const int W = size.first, H = size.second;
			Rig rig( false );
			rig.Init( W, H );
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Shapes( pose.shape, pose.shape );
			rig.Set( PT_YAW, ParamFromYaw( pose.yaw ) );
			rig.Set( PT_PITCH, ParamFromPitch( pose.pitch ) );
			rig.Set( PT_ZOOM, ParamFromZoom( pose.zoom ) );
			rig.plugin.SetGridForTest( 8, 8 );
			rig.plugin.SetIdentityFrameForTest( true );
			rig.plugin.SetExactPointsForTest( true );
			rig.Render( 1 );
			const bool map = model::Info( model::PresetAt( model::PresetIndex( pose.shape ) ).system ).map;
			Floats points( 64 * 4, 0.0f );
			std::mt19937 rng( 7 );
			std::uniform_real_distribution< float > u( -0.9f, 0.9f );
			for( int i = 0; i < 64; ++i )
			{
				points[ i * 4 ]     = u( rng );
				points[ i * 4 + 1 ] = u( rng );
				points[ i * 4 + 2 ] = map ? 0.0f : u( rng );
			}
			rig.plugin.LoadStateForTest( 0, points );
			const Floats density = viewOf( rig, 1 );
			const FrameState& f  = rig.plugin.LastFrame();
			//The projection, in double, from the controls alone.
			const double facing = map ? 0.0 : 1.0;
			const double yawTotal = YawFromParam( ParamFromYaw( pose.yaw ) ) * kPi / 180.0;
			const double yaw = facing * yawTotal, pitch = facing * PitchFromParam( ParamFromPitch( pose.pitch ) ) * kPi / 180.0;
			const double roll = ( 1.0 - facing ) * yawTotal;
			//The focal length: Zoom x 0.95 x sqrt( D^2 - 1 ) fits the unit
			//sphere, times the system's framing (Lorenz 1.4).
			const double frame = model::FrameOf( model::PresetAt( model::PresetIndex( pose.shape ) ).system );
			const double D = 3.6, F = ZoomFromParam( ParamFromZoom( pose.zoom ) ) * 0.95 * std::sqrt( D * D - 1.0 ) * frame;
			int hit = 0, tested = 0, onEdge = 0;
			for( int i = 0; i < 64; ++i )
			{
				const double p[ 3 ] = { points[ i * 4 ], points[ i * 4 + 1 ], points[ i * 4 + 2 ] };
				//Ry( yaw ), then Rx( pitch ), then Rz( roll ).
				const double a[ 3 ] = { std::cos( yaw ) * p[ 0 ] + std::sin( yaw ) * p[ 2 ], p[ 1 ], -std::sin( yaw ) * p[ 0 ] + std::cos( yaw ) * p[ 2 ] };
				const double b[ 3 ] = { a[ 0 ], std::cos( pitch ) * a[ 1 ] - std::sin( pitch ) * a[ 2 ], std::sin( pitch ) * a[ 1 ] + std::cos( pitch ) * a[ 2 ] };
				const double e[ 3 ] = { std::cos( roll ) * b[ 0 ] - std::sin( roll ) * b[ 1 ], std::sin( roll ) * b[ 0 ] + std::cos( roll ) * b[ 1 ], b[ 2 ] - D };
				const double ndcX = F * e[ 0 ] / -e[ 2 ] * H / W, ndcY = F * e[ 1 ] / -e[ 2 ];
				const double px = ( 0.5 * ndcX + 0.5 ) * W + perturb.cameraShift, py = ( 0.5 * ndcY + 0.5 ) * H;
				if( px < 0.0 || py < 0.0 || px >= W || py >= H )
					continue;
				//Within 1e-3 px of a pixel's edge float may fall either side.
				if( std::fabs( px - std::round( px ) ) < 1.0e-3 || std::fabs( py - std::round( py ) ) < 1.0e-3 )
				{
					++onEdge;
					continue;
				}
				++tested;
				hit += density[ static_cast< size_t >( std::floor( py ) ) * W + static_cast< size_t >( std::floor( px ) ) ] > 0.0f ? 1 : 0;
			}
			const double lit = std::accumulate( density.begin(), density.end(), 0.0 );
			Check( tested >= 20 && hit == tested,
			       fmt( "%dx%d %-8s yaw %6.1f pitch %5.1f zoom %.2f (facing %.0f): %d of %d points on their analytic pixel (%d within 1e-3 px of an edge, "
			            "not judged); total density %.0f",
			            W, H, pose.shape, pose.yaw, pose.pitch, pose.zoom, f.facing, hit, tested, onEdge, lit ) );
		}
	//The orbit: degrees a second, added to Yaw.
	for( double fps : { 60.0, 144.0 } )
	{
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( "Lorenz", "Lorenz" );
		rig.Set( PT_ORBIT, ParamFromOrbit( 30.0 ) );
		rig.Set( PT_YAW, ParamFromYaw( 10.0 ) );
		rig.fps = fps;
		rig.Render( static_cast< int >( 4.0 * fps ) + 1 );
		const FrameState& f = rig.plugin.LastFrame();
		const double rate   = OrbitFromParam( ParamFromOrbit( 30.0 ) );
		const double want   = YawFromParam( ParamFromYaw( 10.0 ) ) + std::fmod( 4.0 * rate, 360.0 );
		Check( std::fabs( f.yaw - want ) <= 1.0e-9 * 360.0, fmt( "orbit at %.0f fps: after 4 s the yaw is %.9f deg (want %.9f: Yaw + 4 s x %.3f deg/s)", fps,
		                                                         f.yaw, want, rate ) );
	}
	return 0;
}

//===========================================================================
// --trail: the accumulation decays as exp( -t / Trail ), at any fps, and a
// still cloud is as bright at any Trail.
//===========================================================================
int runTrail( const Perturb& perturb )
{
	std::printf( "\n=== trail: a moved cloud's old image fades as exp( -t / Trail ) at any fps; a still one is as bright at any Trail\n" );
	const double tau = TrailFromParam( ParamFromTrail( 0.5 ) );
	for( const auto& size : kRasters )
		for( double fps : { 60.0, 144.0 } )
		{
			const int W = size.first, H = size.second;
			auto make = [ & ]( Rig& rig, double trail ) {
				rig.Init( W, H );
				rig.plugin.SetTestFlagsForTest( perturb.flags );
				rig.Quiet();
				rig.Shapes( "Lorenz", "Lorenz" );
				rig.Set( PT_TRAIL, ParamFromTrail( trail ) );
				rig.Set( PT_YAW, ParamFromYaw( 0.0 ) );
				rig.fps = fps;
				rig.Render( 1 );
				rig.Warm( 30.0 );
			};
			//The still cloud, at Trail 0 and at Trail tau after 10 tau.
			Rig still( false ), trailed( false );
			make( still, 0.0 );
			make( trailed, tau );
			const Floats d0 = viewOf( still, 1 );
			trailed.Render( static_cast< int >( 10.0 * tau * fps ) );
			const Floats dT = viewOf( trailed, 1 );
			const double m0 = meanOf( d0 ), mT = meanOf( dT );
			Check( std::isfinite( mT ) && std::fabs( mT / m0 - 1.0 ) <= 2.0e-5,
			       fmt( "%dx%d %3.0f fps: a still cloud's mean density at Trail %.2f s is %.7f of Trail 0's (bound 2e-5: 2^-24 a frame over 1 - f; ~%d frames)", W, H,
			            fps, tau, mT / m0, static_cast< int >( 10.0 * tau * fps ) ) );
			//Then turned a quarter round: what was lit only before fades.
			trailed.Set( PT_YAW, ParamFromYaw( 90.0 ) );
			Rig after( false );
			make( after, 0.0 );
			after.Set( PT_YAW, ParamFromYaw( 90.0 ) );
			const Floats newOnly = viewOf( after, 1 );
			std::vector< size_t > old;
			double before = 0.0;
			for( size_t i = 0; i < dT.size(); ++i )
				if( dT[ i ] > 0.0f && newOnly[ i ] == 0.0f )
				{
					old.push_back( i );
					before += dT[ i ];
				}
			double worst = 0.0;
			std::string line;
			int frames = 0;
			for( double t : { 0.25, 0.5, 1.0 } )
			{
				const int upTo = static_cast< int >( std::lround( t * fps ) );
				Floats now;
				while( frames < upTo )
				{
					now = viewOf( trailed, 1 );
					++frames;
				}
				double sum = 0.0;
				for( size_t i : old )
					sum += now[ i ];
				const double tt   = frames / fps;
				const double want = std::exp( -tt / tau );
				worst             = std::max( worst, std::fabs( sum / before / want - 1.0 ) );
				line += fmt( " %.6f (want %.6f)", sum / before, want );
			}
			Check( old.size() > 100 && worst <= 1.0e-4,
			       fmt( "%dx%d %3.0f fps: %zu pixels lit only before the turn keep%s at 0.25 / 0.5 / 1 s; worst relative error %.1e (bound 1e-4: 144 roundings of 2^-24 a second)", W, H, fps,
			            old.size(), line.c_str(), worst ) );
		}
	return 0;
}

//===========================================================================
// --sync: Morph Sync and Orbit Sync land on the host's bars.
//===========================================================================
int runSync( const Perturb& perturb )
{
	std::printf( "\n=== sync: Morph Sync and Orbit Sync land on the host's bars (120 BPM, a bar every 2 s, 60 fps)\n" );
	for( double fps : { 60.0, 144.0 } )
	{
		Rig rig( false );
		rig.Init( 160, 90 );
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( "Lorenz", "Aizawa" );
		rig.Set( PT_MORPH, 0.3f );//ignored while synced
		rig.Set( PT_MORPH_SYNC, static_cast< float >( Sync::Bars1 ) );
		rig.Set( PT_ORBIT, ParamFromOrbit( 6.0 ) );
		rig.Set( PT_ORBIT_SYNC, static_cast< float >( Sync::Bars4 ) );
		rig.bpm = 120.0;
		rig.fps = fps;
		const int bar = static_cast< int >( std::lround( 2.0 * fps ) );
		std::vector< double > morphs, orbits;
		int frame = 0;
		for( int b = 0; b <= 4 + perturb.extraBars; ++b )
		{
			while( frame <= b * bar )
			{
				rig.Render( 1 );
				++frame;
			}
			morphs.push_back( rig.plugin.LastFrame().morph );
			orbits.push_back( rig.plugin.LastFrame().orbitTotal );
		}
		rig.Render( bar / 2 );
		const double half = rig.plugin.LastFrame().morph;
		const size_t shift = static_cast< size_t >( perturb.extraBars );
		bool ok = true;
		for( int b = 0; b <= 4; ++b )
			ok = ok && morphs[ b + shift ] == ( b % 2 == 0 ? 0.0 : 1.0 ) && std::fabs( orbits[ b + shift ] - 90.0 * b ) <= 1.0e-9;
		Check( ok && std::fabs( half - 0.5 ) <= 1.0e-6,
		       fmt( "%.0f fps: Morph at bars 0-4 %g %g %g %g %g (0 1 0 1 0, exactly), %.6f half a bar on; Orbit Sync 4 bars: %.3f %.3f %.3f %.3f %.3f deg", fps,
		            morphs[ 0 ], morphs[ 1 ], morphs[ 2 ], morphs[ 3 ], morphs[ 4 ], half, orbits[ 0 ], orbits[ 1 ], orbits[ 2 ], orbits[ 3 ], orbits[ 4 ] ) );
	}
	return 0;
}

//===========================================================================
// --state: the host's GL state comes back as it went in.
//===========================================================================
int runState( const Perturb& )
{
	std::printf( "\n=== state: the host's GL state comes back as it went in\n" );
	for( bool over : { false, true } )
	{
		Rig rig( over );
		rig.Init( 320, 180 );
		rig.Set( PT_TRAIL, ParamFromTrail( 1.0 ) );
		rig.Set( PT_GLOW, 0.5f );
		rig.Set( PT_COUNT, 0.0f );
		GLuint vao = 0, dummy = 0;
		glGenVertexArrays( 1, &vao );
		glBindVertexArray( vao );
		glGenTextures( 1, &dummy );
		bool same = true;
		for( int i = 0; i < 3; ++i )
		{
			glActiveTexture( GL_TEXTURE0 + 3 );
			glBindTexture( GL_TEXTURE_2D, dummy );
			glActiveTexture( GL_TEXTURE0 );
			glBindTexture( GL_TEXTURE_2D, 0 );
			glClearColor( 0.1f, 0.2f, 0.3f, 0.4f );
			glBlendColor( 0.5f, 0.25f, 0.125f, 1.0f );
			glEnable( GL_BLEND );
			glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			rig.plugin.SetTime( rig.frame / 60.0 );
			++rig.frame;
			glBindFramebuffer( GL_FRAMEBUFFER, rig.outputFBO );
			glViewport( 0, 0, 320, 180 );
			rig.plugin.ProcessOpenGL( &rig.process );
			GLint viewport[ 4 ], program, active, fbo, va, unit0, unit1, unit2, unit3, src, dst;
			GLfloat clear[ 4 ], blendColour[ 4 ];
			glGetIntegerv( GL_VIEWPORT, viewport );
			glGetIntegerv( GL_CURRENT_PROGRAM, &program );
			glGetIntegerv( GL_ACTIVE_TEXTURE, &active );
			glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
			glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &va );
			glGetFloatv( GL_COLOR_CLEAR_VALUE, clear );
			glGetFloatv( GL_BLEND_COLOR, blendColour );
			glGetIntegerv( GL_BLEND_SRC_RGB, &src );
			glGetIntegerv( GL_BLEND_DST_RGB, &dst );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit0 );
			glActiveTexture( GL_TEXTURE1 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit1 );
			glActiveTexture( GL_TEXTURE2 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit2 );
			glActiveTexture( GL_TEXTURE3 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit3 );
			glActiveTexture( GL_TEXTURE0 );
			same = same && viewport[ 2 ] == 320 && viewport[ 3 ] == 180 && program == 0 && active == GL_TEXTURE0
			       && fbo == static_cast< GLint >( rig.outputFBO ) && va == static_cast< GLint >( vao ) && clear[ 2 ] == 0.3f
			       && blendColour[ 1 ] == 0.25f && glIsEnabled( GL_BLEND ) && !glIsEnabled( GL_PROGRAM_POINT_SIZE ) && src == GL_SRC_ALPHA
			       && dst == GL_ONE_MINUS_SRC_ALPHA && unit0 == 0 && unit1 == 0 && unit2 == 0 && unit3 == static_cast< GLint >( dummy )
			       && glGetError() == GL_NO_ERROR;
		}
		Check( same, fmt( "%s, 3 frames with Trail and Glow: viewport, program, framebuffer, vertex array, clear and blend colours, blend, point "
		                  "size, units 0-2 empty, unit 3 untouched, no GL error",
		                  over ? "Over" : "source" ) );
		glBindVertexArray( 0 );
		glDeleteVertexArrays( 1, &vao );
		glDeleteTextures( 1, &dummy );
	}
	return 0;
}

//===========================================================================
// The Over.
//===========================================================================
int runMix0( const Perturb& perturb )
{
	std::printf( "\n=== mix0: the Over at Mix 0 is the clip, bit for bit (alpha too), in every Composite, the swarm running\n" );
	for( const auto& size : kRasters )
		for( int composite = 0; composite < static_cast< int >( Composite::Count ); ++composite )
		{
			const Floats picture = portrait( size.first, size.second );
			Rig rig( true );
			rig.Init( size.first, size.second, &picture );
			rig.Set( PT_COUNT, 0.0f );
			rig.Set( PT_MIX, 0.0f );
			rig.Set( PT_TRAIL, ParamFromTrail( 0.5 ) );
			rig.Set( PT_COMPOSITE, static_cast< float >( composite ) );
			rig.Render( 5 );
			const Floats out = rig.Output();
			double worst     = 0.0;
			for( size_t i = 0; i < out.size(); ++i )
				worst = std::max( worst, std::fabs( out[ i ] - ( picture[ i ] + perturb.mixSlack ) ) );
			Check( worst == 0.0, fmt( "%dx%d %-10s: worst %.2e from the clip, every channel (bound 0)", size.first, size.second,
			                          CompositeName( composite ), worst ) );
		}
	return 0;
}

/// Four flat quadrants whose colours are sums of few binary digits: a sum of
/// n of them, and that sum over n, are exact in float.
Floats quadrants( int width, int height )
{
	const float colours[ 4 ][ 3 ] = { { 1.0f, 0.25f, 0.0f }, { 0.0f, 0.5f, 1.0f }, { 0.75f, 0.75f, 0.25f }, { 0.25f, 0.0f, 0.5f } };
	Floats out( static_cast< size_t >( width ) * height * 4 );
	for( int y = 0; y < height; ++y )
		for( int x = 0; x < width; ++x )
		{
			const int q    = ( x >= width / 2 ? 1 : 0 ) + ( y >= height / 2 ? 2 : 0 );
			const size_t o = ( static_cast< size_t >( y ) * width + x ) * 4;
			for( int c = 0; c < 3; ++c )
				out[ o + c ] = colours[ q ][ c ];
			out[ o + 3 ] = 1.0f;
		}
	return out;
}

int runPaint( const Perturb& perturb )
{
	std::printf( "\n=== paint: every point is drawn in the clip's colour at the pixel it lands on (Colour By Clip, Point Size 1, no Glow)\n" );
	for( const auto& size : kRasters )
	{
		const int W = size.first, H = size.second;
		const Floats card = quadrants( W, H );
		Rig rig( true );
		rig.Init( W, H, &card );
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Shapes( "Lorenz", "Lorenz" );
		rig.Set( PT_COLOUR_BY, static_cast< float >( ColourBy::Clip ) );
		rig.Set( PT_POINT_SIZE, ParamFromPointSize( 1.0 ) );
		rig.Set( PT_COUNT, 2.0f );
		rig.plugin.SetExactPointsForTest( true );
		rig.Render( 1 );
		rig.Warm( 30.0 );
		rig.plugin.SetTestViewForTest( 3 );
		rig.Render( 1 );
		const Floats out = rig.Output();
		//The view is the accumulation's rgb / a, a sum of n equal colours over
		//n: exact in IEEE arithmetic, but a GPU's divide is a reciprocal and
		//a multiply, good to a few ULPs. A mismatch is a pixel off by more
		//than 4 ULPs (2^-21 relative); the nearest wrong colour, a
		//neighbouring quadrant's, is 0.25 away.
		int lit = 0, mismatches = 0;
		double worst = 0.0;
		int perQuadrant[ 4 ] = {};
		for( int y = 0; y < H; ++y )
			for( int x = 0; x < W; ++x )
			{
				const size_t o = ( static_cast< size_t >( y ) * W + x ) * 4;
				if( out[ o + 3 ] == 0.0f )
					continue;
				++lit;
				++perQuadrant[ ( x >= W / 2 ? 1 : 0 ) + ( y >= H / 2 ? 2 : 0 ) ];
				bool off = false;
				for( int c = 0; c < 3; ++c )
				{
					const double d = std::fabs( static_cast< double >( out[ o + c ] ) - card[ o + c ] );
					worst          = std::max( worst, std::isfinite( d ) ? d : 1.0e9 );
					off            = off || !( d <= 4.0 * 2.0 * kU * std::max( 1.0, static_cast< double >( card[ o + c ] ) ) );
				}
				mismatches += off ? 1 : 0;
			}
		Check( mismatches == 0 && lit > 1000 && *std::min_element( perQuadrant, perQuadrant + 4 ) > 50,
		       fmt( "%dx%d: %d lit pixels (%d / %d / %d / %d by quadrant), %d not the clip's colour (bound 0; worst channel off by %.1e, a divide's "
		            "rounding)",
		            W, H, lit, perQuadrant[ 0 ], perQuadrant[ 1 ], perQuadrant[ 2 ], perQuadrant[ 3 ], mismatches, worst ) );
	}
	return 0;
}

int runReveal( const Perturb& perturb )
{
	std::printf( "\n=== reveal: Reveal is the clip times the tone-mapped density -- a white clip is the source's cover, a black one black\n" );
	for( const auto& size : kRasters )
	{
		const int W = size.first, H = size.second;
		Rig source( false );
		source.Init( W, H );
		source.Quiet();
		source.Shapes( "Aizawa", "Aizawa" );
		source.Set( PT_EXPOSURE, ParamFromExposure( 0.5 ) );
		source.Render( 1 );
		source.Warm( 30.0 );
		const Floats cover = viewOf( source, 2 );
		double worstWhite = 0.0, worstBlack = 0.0, mean = 0.0;
		for( float grey : { 1.0f, 0.0f } )
		{
			const Floats clip = uniformGrey( W, H, grey );
			Rig over( true );
			over.Init( W, H, &clip );
			over.plugin.SetTestFlagsForTest( perturb.flags );
			over.Quiet();
			over.Shapes( "Aizawa", "Aizawa" );
			over.Set( PT_EXPOSURE, ParamFromExposure( 0.5 ) );
			over.Set( PT_COMPOSITE, static_cast< float >( Composite::Reveal ) );
			over.Render( 1 );
			over.Warm( 30.0 );
			over.Render( 1 );
			const Floats out = over.Output();
			for( size_t i = 0; i < cover.size(); ++i )
				for( int c = 0; c < 3; ++c )
				{
					const double v = out[ i * 4 + static_cast< size_t >( c ) ];
					if( grey > 0.0f )
						worstWhite = std::max( worstWhite, std::fabs( v - cover[ i ] ) );
					else
						worstBlack = std::max( worstBlack, std::fabs( v ) );
				}
			mean = meanOf( cover );
		}
		Check( worstWhite == 0.0 && worstBlack == 0.0 && mean > 0.001,
		       fmt( "%dx%d: white clip worst %.2e from the source's cover (mean %.4f), black clip worst %.2e from black (bounds 0)", W, H, worstWhite, mean,
		            worstBlack ) );
	}
	return 0;
}

/// A white card on black, h pixels tall (cell-aligned), w wide, its left
/// edge at x0 + v t with antialiased (area-coverage) vertical edges.
Floats card( int W, int H, int y0, int h, double left, double w )
{
	Floats out( static_cast< size_t >( W ) * H * 4, 0.0f );
	for( int y = 0; y < H; ++y )
		for( int x = 0; x < W; ++x )
		{
			const size_t o = ( static_cast< size_t >( y ) * W + x ) * 4;
			out[ o + 3 ]   = 1.0f;
			if( y < y0 || y >= y0 + h )
				continue;
			const double cover = std::max( 0.0, std::min( x + 1.0, left + w ) - std::max( static_cast< double >( x ), left ) );
			out[ o ] = out[ o + 1 ] = out[ o + 2 ] = static_cast< float >( cover );
		}
	return out;
}

int runMotion( const Perturb& perturb )
{
	std::printf( "\n=== motion: energy a second, the same at any fps; a still clip steers nothing; Motion Lag is exp( -t / tau )\n" );
	for( const auto& size : kRasters )
	{
		const int W = size.first, H = size.second;
		const int k = std::max( 1, W / 128 );
		const int h = 12 * k, y0 = ( H / ( 2 * k ) ) * k - 6 * k;
		const double v = W / 4.0, w = W / 8.0;//px a second; wide enough that its two edges never share a cell
		const double luma = static_cast< double >( 0.2126f * 1.0f + 0.7152f * 1.0f + 0.0722f * 1.0f );
		//The cells' mean |change| a second: each edge sweeps h v luma a second
		//of pixel sum; over the (W/k)(H/k) cells of k^2 pixels that is
		//2 h v luma / (W H) -- the pixel mean, since whole rows of cells tile.
		const double analytic = 2.0 * h * v * luma / ( static_cast< double >( ( W / k ) * k ) * ( ( H / k ) * k ) );
		std::vector< double > got;
		std::string line;
		for( double fps : { 60.0, 118.0, 144.0 } )
		{
			Rig rig( true );
			rig.Init( W, H );
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Set( PT_MOTION_LAG, ParamFromMotionLag( 0.0 ) );
			rig.fps   = fps;
			rig.clip  = [ & ]( double t ) { return card( W, H, y0, h, W * 0.2 + v * t, w ); };
			rig.Render( static_cast< int >( fps ) );
			got.push_back( rig.plugin.LastFrame().motionRaw );
			line += fmt( " %.6f", got.back() );
		}
		double worst = 0.0;
		for( double g : got )
			worst = std::max( worst, std::isfinite( g ) ? std::fabs( g / analytic - 1.0 ) : 1.0e9 );
		//Float: each changed cell's mean carries ~k^2 2^-24 of rounding; the
		//per-frame signal is the swept area's luma over the cells.
		const double bound = 1.0e-4;
		Check( worst <= bound, fmt( "%dx%d (cells of %d px): a card %d px tall at %.0f px/s gives%s /s at 60 / 118 / 144 fps; analytic 2 h v / (W H) = %.6f; "
		                            "worst relative %.1e (bound %.0e)",
		                            W, H, k, h, v, line.c_str(), analytic, worst, bound ) );

		//Still: exactly nothing, and the controls stay where they are set.
		{
			Rig rig( true );
			rig.Init( W, H );
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Shapes( "Lorenz", "Aizawa" );
			rig.Set( PT_SPEED, ParamFromSpeed( 1.0 ) );
			rig.Set( PT_MORPH, 0.25f );
			rig.Set( PT_MOTION_MORPH, 1.0f );
			rig.Set( PT_MOTION_SPEED, 1.0f );
			rig.Set( PT_MOTION_GAIN, ParamFromMotionGain( 50.0 ) );
			rig.clip = [ & ]( double ) { return card( W, H, y0, h, W * 0.3, w ); };
			rig.Render( 90 );
			const FrameState& f = rig.plugin.LastFrame();
			Check( f.motionRaw == 0.0 && f.motion == 0.0 && f.steer == 0.0 && f.morph == MorphFromParam( 0.25f ) && f.speed == SpeedFromParam( ParamFromSpeed( 1.0 ) ),
			       fmt( "%dx%d still card, Gain 50, both steers full: energy %g, steer %g, Morph %.6f (set %.6f), Speed %.6f (set %.6f)", W, H, f.motionRaw,
			            f.steer, f.morph, MorphFromParam( 0.25f ), f.speed, SpeedFromParam( ParamFromSpeed( 1.0 ) ) ) );
		}

		//Motion Lag: the card still for 1 s, then moving; the smoothed energy
		//rises as E (1 - exp( -t / tau )).
		for( double fps : { 60.0, 144.0 } )
		{
			const double tau = MotionLagFromParam( ParamFromMotionLag( 0.5 ) );
			Rig rig( true );
			rig.Init( W, H );
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.Set( PT_MOTION_LAG, ParamFromMotionLag( 0.5 ) );
			rig.fps  = fps;
			rig.clip = [ & ]( double t ) { return card( W, H, y0, h, W * 0.2 + v * std::max( 0.0, t - 1.0 ), w ); };
			const int start = static_cast< int >( std::lround( fps ) );
			rig.Render( start + 1 );
			double worstLag = 0.0;
			std::string lagLine;
			int frames = 0;
			for( double t : { 0.25, 0.5, 1.0 } )
			{
				while( frames < static_cast< int >( std::lround( t * fps ) ) )
				{
					rig.Render( 1 );
					++frames;
				}
				const FrameState& f = rig.plugin.LastFrame();
				const double expect = 1.0 - std::exp( -frames / fps / tau );
				const double ratio  = f.motion / f.motionRaw;
				worstLag            = std::max( worstLag, std::isfinite( ratio ) ? std::fabs( ratio - expect ) : 1.0e9 );
				lagLine += fmt( " %.6f (want %.6f)", ratio, expect );
			}
			Check( worstLag <= 1.0e-4, fmt( "%dx%d %.0f fps, Motion Lag %.2f s: smoothed / raw at 0.25 / 0.5 / 1 s:%s; worst %.1e (bound 1e-4)", W, H, fps, tau,
			                                lagLine.c_str(), worstLag ) );
		}
	}
	return 0;
}

//===========================================================================
// --negative: each check against a wrong model; every one must FAIL.
//===========================================================================
int runNegative()
{
	struct Case
	{
		const char* name;
		std::function< int( const Perturb& ) > run;
		Perturb perturb;
		const char* what;
	};
	std::vector< Case > cases;
	auto add = [ & ]( const char* name, std::function< int( const Perturb& ) > run, auto edit, const char* what ) {
		Perturb p;
		edit( p );
		cases.push_back( { name, run, p, what } );
	};
	add( "rk4", runRk4, []( Perturb& p ) { p.flags = kTestEuler; }, "the plugin: forward Euler for RK4" );
	add( "measure", runMeasure, []( Perturb& p ) { p.flags = kTestEuler; }, "the plugin: forward Euler for RK4" );
	add( "rk4", runRk4, []( Perturb& p ) { p.flags = kTestSwapSigmaRho; }, "the plugin: Lorenz's sigma and rho swapped" );
	add( "measure", runMeasure, []( Perturb& p ) { p.flags = kTestSwapSigmaRho; }, "the plugin: Lorenz's sigma and rho swapped" );
	add( "lyapunov", runLyapunov, []( Perturb& p ) { p.wrongRenorm = true; }, "renormalise along the first offset, not the stretch" );
	add( "fps", runFps, []( Perturb& p ) { p.flags = kTestPerFrameClock; }, "the plugin: every frame 1/60 s" );
	add( "trail", runTrail, []( Perturb& p ) { p.flags = kTestPerFrameClock; }, "the plugin: every frame 1/60 s" );
	add( "camera", runCamera, []( Perturb& p ) { p.flags = kTestPerFrameClock; }, "the plugin: every frame 1/60 s (the orbit)" );
	add( "count", runCount, []( Perturb& p ) { p.flags = kTestRawGain; }, "the plugin: the splat gain not divided by Count" );
	add( "bounds", runBounds, []( Perturb& p ) { p.flags = kTestNoNormalise; }, "the plugin: drawn in system units" );
	add( "camera", runCamera, []( Perturb& p ) { p.cameraShift = 1.0; }, "expect every point one pixel right" );
	add( "morph", runMorph, []( Perturb& p ) { p.morphAgainstA = true; }, "expect Morph 1 to be Shape A" );
	add( "sync", runSync, []( Perturb& p ) { p.extraBars = 1; }, "expect the Morph's ends a bar late" );
	add( "mix0", runMix0, []( Perturb& p ) { p.mixSlack = 1.0 / 4096.0; }, "expect the clip 1/4096 brighter" );
	add( "paint", runPaint, []( Perturb& p ) { p.flags = kTestClipFiltered; }, "the plugin: the clip read filtered, half a pixel off" );
	add( "reveal", runReveal, []( Perturb& p ) { p.flags = kTestRawReveal; }, "the plugin: Reveal by the raw density, no tone map" );
	add( "motion", runMotion, []( Perturb& p ) { p.flags = kTestMotionPerFrame; }, "the plugin: motion a frame (x60), not a second" );
	add( "motion", runMotion, []( Perturb& p ) { p.flags = kTestPerFrameClock; }, "the plugin: every frame 1/60 s (the lag)" );

	std::printf( "\n=== negative: %zu wrong models, each must FAIL its check\n", cases.size() );
	int caught = 0;
	for( const Case& c : cases )
	{
		const int before = g_failures;
		std::FILE* saved = stdout;
		stdout           = std::fopen( "/dev/null", "w" );
		c.run( c.perturb );
		std::fclose( stdout );
		stdout            = saved;
		const bool failed = g_failures > before;
		g_failures        = before;
		std::printf( "  %s  --%-10s %s\n", failed ? "ok  " : "MISS", c.name, c.what );
		std::fflush( stdout );
		if( failed )
			++caught;
	}
	std::printf( "\n  %d of %zu wrong models caught\n", caught, cases.size() );
	if( caught != static_cast< int >( cases.size() ) )
		++g_failures;
	return 0;
}

//===========================================================================
// --bench: ms a frame.
//===========================================================================
int runBench()
{
	std::printf( "\n=== bench: ms a frame, glFinish both sides, 60 frames at 60 fps (Speed 1x, Glow on): just after Reset / spread (30 model s on)\n" );
	std::printf( "  %-30s %14s %14s %14s\n", "", "720p", "1080p", "4K" );
	struct Row
	{
		const char* name;
		bool over;
		std::vector< std::pair< unsigned int, float > > set;
	};
	const Row rows[] = {
		{ "source, Lorenz, 1M", false, { { PT_COUNT, 4.0f } } },
		{ "source, Lorenz, 4M", false, { { PT_COUNT, 6.0f } } },
		{ "source, Chen, 4M (h 0.002)", false, { { PT_COUNT, 6.0f }, { PT_SHAPE_A, static_cast< float >( model::PresetIndex( "Chen" ) ) } } },
		{ "source, Lorenz to Aizawa, 4M", false, { { PT_COUNT, 6.0f }, { PT_MORPH, 0.5f } } },
		{ "Over, defaults, 1M", true, { { PT_COUNT, 4.0f } } },
		{ "Over, 4M", true, { { PT_COUNT, 6.0f } } },
	};
	for( const Row& row : rows )
	{
		std::printf( "  %-30s", row.name );
		for( const auto& size : { std::pair< int, int > { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } } )
		{
			Rig rig( row.over );
			rig.Init( size.first, size.second );
			for( const auto& s : row.set )
				rig.Set( s.first, s.second );
			auto time60 = [ & ]() {
				glFinish();
				const auto start = std::chrono::steady_clock::now();
				rig.Render( 60 );
				glFinish();
				return std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - start ).count() / 60.0;
			};
			//Just after a Reset the cloud is the seed ball: every point lands
			//on a few hundred pixels and the additive blends queue on them.
			//Then spread, 30 model seconds on: the steady cost.
			rig.Render( 20 );
			const double seeded = time60();
			rig.Warm( 30.0 );
			rig.Render( 5 );
			const double spread = time60();
			std::printf( " %6.2f /%6.2f", seeded, spread );
			std::fflush( stdout );
		}
		std::printf( "\n" );
	}
	return 0;
}
//===========================================================================
// --pipe and --film: the fleet's frame-in/frame-out contract, frames straight
// through. Raw RGBA, top row first, on the synthetic 60 fps clock, with a
// transport at --bpm (120 unless told otherwise; 0 sends none). --pipe reads
// a frame from stdin for every frame it writes (the Over's clip; the source
// reads it and only keeps the pace); --film N renders N frames (the Over on
// the harness's portrait, swaying).
//===========================================================================
using Track = std::vector< std::pair< int, float > >;

struct Cue
{
	Track track;
	bool ramp = true;
};

bool stepsBetweenCues( unsigned int type )
{
	return type == FF_TYPE_OPTION || type == FF_TYPE_BOOLEAN || type == FF_TYPE_EVENT || type == FF_TYPE_INTEGER;
}

float valueAt( const Track& track, int frame, bool ramp )
{
	if( frame <= track.front().first )
		return track.front().second;
	if( frame >= track.back().first )
		return track.back().second;
	for( size_t i = 0; i + 1 < track.size(); ++i )
	{
		const auto& a = track[ i ];
		const auto& b = track[ i + 1 ];
		if( frame >= a.first && frame < b.first )
		{
			if( !ramp )
				return a.second;
			const float t = static_cast< float >( frame - a.first ) / static_cast< float >( b.first - a.first );
			return a.second + ( b.second - a.second ) * t;
		}
	}
	return track.back().second;
}

/// A cue line is `frame  Name  value`: the name is the longest run of words
/// that is a parameter, the rest its value -- a number, or an option's
/// element by name. Anything else is refused, never read as 0.
bool bindScript( LorenzPlugin& plugin, std::istream& in, const std::string& path, std::map< unsigned int, Cue >& out, std::string& error )
{
	const std::vector< NamedParameter > known = listParameters( plugin );
	std::string line;
	int lineNumber = 0;
	while( std::getline( in, line ) )
	{
		++lineNumber;
		const size_t hash = line.find( '#' );
		if( hash != std::string::npos )
			line.erase( hash );
		std::istringstream words( line );
		int frame = 0;
		if( !( words >> frame ) )
			continue;
		std::vector< std::string > parts;
		std::string word;
		while( words >> word )
			parts.push_back( word );
		const NamedParameter* found = nullptr;
		size_t used                 = 0;
		for( size_t n = parts.size() > 0 ? parts.size() - 1 : 0; n >= 1 && found == nullptr; --n )
		{
			std::string name = parts[ 0 ];
			for( size_t i = 1; i < n; ++i )
				name += " " + parts[ i ];
			for( const NamedParameter& p : known )
				if( p.name == name )
				{
					found = &p;
					used  = n;
				}
		}
		if( found == nullptr )
		{
			error = path + ":" + std::to_string( lineNumber ) + ": names no parameter (try --list)";
			return false;
		}
		std::string value = parts[ used ];
		for( size_t i = used + 1; i < parts.size(); ++i )
			value += " " + parts[ i ];
		float v      = 0.0f;
		bool matched = false;
		if( found->type == FF_TYPE_OPTION )
			for( unsigned int e = 0; e < plugin.GetNumParamElements( found->index ); ++e )
				if( value == plugin.GetParamElementName( found->index, e ) )
				{
					v       = static_cast< float >( e );
					matched = true;
				}
		if( !matched )
		{
			char* end = nullptr;
			v         = std::strtof( value.c_str(), &end );
			if( value.empty() || end == value.c_str() || *end != '\0' )
			{
				error = path + ":" + std::to_string( lineNumber ) + ": '" + value + "' is not a number" +
				        ( found->type == FF_TYPE_OPTION ? " or an option of " + found->name : "" );
				return false;
			}
		}
		Cue& cue = out[ found->index ];
		cue.ramp = !stepsBetweenCues( found->type );
		cue.track.emplace_back( frame, v );
	}
	for( auto& entry : out )
		std::stable_sort( entry.second.track.begin(), entry.second.track.end(),
		                  []( const std::pair< int, float >& a, const std::pair< int, float >& b ) { return a.first < b.first; } );
	return true;
}

int runPipe( bool over, int width, int height, double bpm, const std::string& scriptPath, int count, bool readStdin,
             const std::vector< std::string >& settings )
{
	Rig rig( over );
	if( !rig.Init( width, height ) )
		return 1;
	rig.bpm    = bpm;
	rig.moving = over && !readStdin;
	for( const std::string& setting : settings )
	{
		std::string error;
		if( !applySetting( rig.plugin, setting, error ) )
		{
			std::fprintf( stderr, "--set %s: %s\n", setting.c_str(), error.c_str() );
			return 2;
		}
	}
	std::map< unsigned int, Cue > automation;
	if( !scriptPath.empty() )
	{
		std::ifstream file( scriptPath );
		std::string error;
		if( !file )
			error = "cannot open " + scriptPath;
		else
			bindScript( rig.plugin, file, scriptPath, automation, error );
		if( !error.empty() )
		{
			std::fprintf( stderr, "%s\n", error.c_str() );
			return 2;
		}
	}

	Bytes in( static_cast< size_t >( width ) * height * 4 );
	Floats picture( in.size() );
	for( int index = 0; readStdin || index < count; ++index )
	{
		if( readStdin )
		{
			size_t filled = 0;
			while( filled < in.size() )
			{
				const ssize_t got = read( STDIN_FILENO, in.data() + filled, in.size() - filled );
				if( got <= 0 )
					break;
				filled += static_cast< size_t >( got );
			}
			//A partial frame is the end of the stream, never a frame.
			if( filled < in.size() )
			{
				if( filled > 0 )
					std::fprintf( stderr, "partial frame at the end (%zu of %zu bytes): dropped\n", filled, in.size() );
				break;
			}
			if( over )
			{
				for( int y = 0; y < height; ++y )
					for( int x = 0; x < width * 4; ++x )
						picture[ static_cast< size_t >( height - 1 - y ) * width * 4 + x ] = in[ static_cast< size_t >( y ) * width * 4 + x ] / 255.0f;
				rig.Upload( picture );
			}
		}
		//A track does nothing before its first key: a press cued at frame 30
		//must not be held from frame 0.
		for( const auto& cue : automation )
			if( index >= cue.second.track.front().first || cue.second.ramp )
				rig.plugin.SetFloatParameter( cue.first, valueAt( cue.second.track, index, cue.second.ramp ) );
		if( !rig.Render( 1 ) )
			return 1;

		const Floats out = rig.Output();
		Bytes bytes( in.size() );
		for( int y = 0; y < height; ++y )
			for( int x = 0; x < width * 4; ++x )
				bytes[ static_cast< size_t >( y ) * width * 4 + x ] = static_cast< unsigned char >(
					std::lround( std::clamp( out[ static_cast< size_t >( height - 1 - y ) * width * 4 + x ], 0.0f, 1.0f ) * 255.0f ) );
		size_t written = 0;
		while( written < bytes.size() )
		{
			const ssize_t put = write( STDOUT_FILENO, bytes.data() + written, bytes.size() - written );
			//The reader has gone. SIGPIPE is ignored in main(), so this is
			//EPIPE and not a silent 141: say so and stop.
			if( put <= 0 )
			{
				std::fprintf( stderr, "stdout closed at frame %d\n", index );
				return 1;
			}
			written += static_cast< size_t >( put );
		}
	}
	return 0;
}


} // namespace
int main( int argc, char** argv )
{
	std::string outPath = "/tmp/lorenz.png";
	std::vector< std::string > settings;
	int width = 1280, height = 720, frames = 3;
	double warm = 0.0;
	bool over = false, beat = false, moving = false;
	double bpm = 120.0;
	int filmFrames = 0;
	std::string mode, scriptPath, clipPath, dumpPath;

	for( int i = 1; i < argc; ++i )
	{
		const std::string argument = argv[ i ];
		const bool hasNext         = i + 1 < argc;
		if( argument == "--help" || argument == "-h" )
		{
			std::printf( "lztest -- render Lorenz offline and measure what its systems do\n\n"
			             "  --out PATH        render and write a PNG here (default /tmp/lorenz.png)\n"
			             "  --over            the Over (SW Lorenz Over), on the harness's portrait\n"
			             "  --clip PATH.png   the Over's clip from an 8-bit RGBA or RGB PNG, at its own size\n"
			             "  --size WxH        render size (default 1280x720)\n"
			             "  --frames N        frames after the warm-up (default 3), at 60 fps\n"
			             "  --warm T          T seconds of model time at Speed 1x after the first frame\n"
			             "  --beat            drive a 120 BPM transport\n"
			             "  --moving          the Over's portrait sways side to side, once a second\n"
			             "  --set \"Name=V\"    a parameter by name; an option by number or element name\n"
			             "  --dump PATH       write slot 0's state (float xyzw a point) instead of a PNG\n"
			             "  --list            every parameter, kind and default, then exit\n"
			             "  --presets         every Shape's parameters and normalisation, then exit\n"
			             "  --table           Presets.inc, measured again (no GL)\n"
			             "  --pipe            raw RGBA frames in on stdin, out on stdout (the Over's clip)\n"
			             "  --film N          N frames, raw RGBA on stdout (the Over on its swaying portrait)\n"
			             "  --script PATH     cues for --pipe/--film: 'frame Name value', ramped (options step)\n"
			             "  --bpm N           --pipe/--film's transport (default 120; 0 sends none)\n\n"
			             "  --offline --rk4 --lyapunov --measure --bounds --fps --count --morph --camera --trail\n"
			             "  --sync --state --mix0 --paint --reveal --motion --negative --bench\n" );
			return 0;
		}
		else if( argument == "--out" && hasNext )
			outPath = argv[ ++i ];
		else if( argument == "--set" && hasNext )
			settings.push_back( argv[ ++i ] );
		else if( argument == "--frames" && hasNext )
			frames = std::max( 1, std::atoi( argv[ ++i ] ) );
		else if( argument == "--warm" && hasNext )
			warm = std::max( 0.0, std::strtod( argv[ ++i ], nullptr ) );
		else if( argument == "--dump" && hasNext )
			dumpPath = argv[ ++i ];
		else if( argument == "--clip" && hasNext )
			clipPath = argv[ ++i ];
		else if( argument == "--over" )
			over = true;
		else if( argument == "--beat" )
			beat = true;
		else if( argument == "--moving" )
			moving = true;
		else if( argument == "--list" )
			mode = "list";
		else if( argument == "--pipe" )
			mode = "pipe";
		else if( argument == "--film" && hasNext )
		{
			mode       = "film";
			filmFrames = std::max( 1, std::atoi( argv[ ++i ] ) );
		}
		else if( argument == "--script" && hasNext )
			scriptPath = argv[ ++i ];
		else if( argument == "--bpm" && hasNext )
			bpm = std::strtod( argv[ ++i ], nullptr );
		else if( argument == "--size" && hasNext )
		{
			const std::string value = argv[ ++i ];
			const size_t cross      = value.find( 'x' );
			if( cross == std::string::npos || std::sscanf( value.c_str(), "%dx%d", &width, &height ) != 2 || width <= 0 || height <= 0 )
			{
				std::fprintf( stderr, "--size wants WxH, not '%s'\n", value.c_str() );
				return 2;
			}
		}
		else if( argument.rfind( "--", 0 ) == 0
		         && std::set< std::string > { "offline", "rk4", "lyapunov", "measure", "bounds", "fps", "count", "morph", "camera", "trail",
		                                      "sync", "state", "mix0", "paint", "reveal", "motion", "negative", "bench", "presets", "table" }
		                .count( argument.substr( 2 ) ) )
			mode = argument.substr( 2 );
		else
		{
			std::fprintf( stderr, "unknown argument '%s' (try --help)\n", argument.c_str() );
			return 2;
		}
	}

	if( mode == "list" )
	{
		LorenzPlugin plugin( over );
		std::printf( "%-3s %-16s %-9s %s\n", "id", "name", "kind", "default" );
		for( const NamedParameter& p : listParameters( plugin ) )
		{
			std::string extra;
			if( p.type == FF_TYPE_OPTION )
			{
				extra = "  (";
				for( unsigned int e = 0; e < plugin.GetNumParamElements( p.index ); ++e )
					extra += std::string( e ? ", " : "" ) + plugin.GetParamElementName( p.index, e );
				extra += ")";
			}
			const char* display = plugin.GetParameterDisplay( p.index );
			std::printf( "%-3u %-16s %-9s %.4f  %s%s\n", p.index, p.name.c_str(), kindName( p.type ), p.value,
			             display && p.type != FF_TYPE_TEXT ? display : "", extra.c_str() );
		}
		return 0;
	}
	if( mode == "table" )
		return runTable();
	if( mode == "presets" )
		return runPresets();
	if( mode == "offline" )
	{
		runOffline( Perturb {} );
		std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		return g_failures == 0 ? 0 : 1;
	}

	//A reader that hangs up must end --pipe/--film with exit 1 and a message,
	//not SIGPIPE's silent 141: ignored here, the write fails with EPIPE.
	std::signal( SIGPIPE, SIG_IGN );

	CGLContextObj context = createContext();
	if( context == nullptr )
	{
		std::fprintf( stderr, "could not create an OpenGL 4.1 core context\n" );
		return 1;
	}

	int result = 0;
	const Perturb none;
	if( mode == "pipe" || mode == "film" )
		result = runPipe( over, width, height, bpm, scriptPath, mode == "film" ? filmFrames : 0, mode == "pipe", settings );
	else if( mode.empty() )
	{
		Floats clip;
		if( !clipPath.empty() && !readPng( clipPath, width, height, clip ) )
		{
			std::fprintf( stderr, "--clip: cannot read %s as an 8-bit RGB or RGBA PNG\n", clipPath.c_str() );
			return 2;
		}
		Rig rig( over );
		if( !rig.Init( width, height, clip.empty() ? nullptr : &clip ) )
			result = 1;
		else
		{
			rig.beat   = beat;
			rig.moving = moving;
			for( const std::string& setting : settings )
			{
				std::string error;
				if( !applySetting( rig.plugin, setting, error ) )
				{
					std::fprintf( stderr, "--set %s: %s\n", setting.c_str(), error.c_str() );
					return 2;
				}
			}
			if( !rig.Render( 1 ) || ( warm > 0.0 && !rig.Warm( warm ) ) || ( frames > 1 && !rig.Render( frames - 1 ) ) )
				result = 1;
			else if( !dumpPath.empty() )
			{
				const Floats state = rig.State( 0 );
				FILE* file         = std::fopen( dumpPath.c_str(), "wb" );
				const bool ok      = file && std::fwrite( state.data(), sizeof( float ), state.size(), file ) == state.size();
				if( file )
					std::fclose( file );
				result = ok ? 0 : 1;
			}
			else if( writePng( outPath, width, height, rig.Output() ) )
				std::printf( "wrote %s -- %s, %dx%d, %d frames\n", outPath.c_str(), over ? "Over" : "source", width, height, frames );
			else
				result = 1;
		}
	}
	else
	{
		static const std::map< std::string, int ( * )( const Perturb& ) > checks = {
			{ "rk4", runRk4 }, { "lyapunov", runLyapunov }, { "measure", runMeasure }, { "bounds", runBounds },
			{ "fps", runFps }, { "count", runCount }, { "morph", runMorph }, { "camera", runCamera }, { "trail", runTrail },
			{ "sync", runSync }, { "state", runState }, { "mix0", runMix0 }, { "paint", runPaint }, { "reveal", runReveal },
			{ "motion", runMotion },
		};
		if( checks.count( mode ) )
			checks.at( mode )( none );
		else if( mode == "negative" )
			runNegative();
		else if( mode == "bench" )
			runBench();
		if( mode != "bench" )
			std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		result = g_failures == 0 ? 0 : 1;
	}

	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( context );
	return result;
}
