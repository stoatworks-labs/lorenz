#include "Lorenz.h"

#include "Diag.h"
#include "GLState.h"
#include "Model.h"
#include "Shaders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

using namespace ffglex;

namespace lorenz
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::string glStringOrUnknown( GLenum name )
{
	const GLubyte* value = glGetString( name );
	return value ? reinterpret_cast< const char* >( value ) : "unknown";
}

double wallSeconds()
{
	using namespace std::chrono;
	static const steady_clock::time_point start = steady_clock::now();
	return duration_cast< duration< double > >( steady_clock::now() - start ).count();
}

constexpr int kClockVotes = 4;
/// Host seconds. A bigger forward step, or any backward one, is a jump -- a
/// clip trigger or a scrub -- and no time passes across it.
constexpr double kMaxFrameDelta = 1.0;
/// The camera: a pinhole kDistance units from the centre of the unit
/// sphere every attractor is normalised into. Seen from there the sphere's
/// edge is 1 / sqrt( D^2 - 1 ) off the axis (the tangent); at Zoom 1 the
/// focal length puts that edge kFill of the way to the frame's top, so the
/// whole attractor is in the frame from every side.
constexpr double kDistance = 3.6;
constexpr double kFill     = 0.95;
/// Steps a pass runs in its loop, at most: a long loop in one draw risks a
/// GPU watchdog on a slow card.
constexpr int kStepsPerPass = 32;
/// The Over's motion grid: cells of an integer number of pixels, about 128
/// across.
constexpr int kMotionCells = 128;
/// A Count change nudges each copied point this far, in box units.
constexpr double kRecountNudge = 1.0e-5;

GLint location( FFGLShader& shader, const char* name )
{
	return glGetUniformLocation( shader.GetGLID(), name );
}
void setInt( FFGLShader& shader, const char* name, int value )
{
	glUniform1i( location( shader, name ), value );
}
void setUint( FFGLShader& shader, const char* name, unsigned int value )
{
	glUniform1ui( location( shader, name ), value );
}
void setFloat( FFGLShader& shader, const char* name, double value )
{
	glUniform1f( location( shader, name ), static_cast< float >( value ) );
}
void setVec2( FFGLShader& shader, const char* name, double x, double y )
{
	glUniform2f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ) );
}
void setIvec2( FFGLShader& shader, const char* name, int x, int y )
{
	glUniform2i( location( shader, name ), x, y );
}
void setVec3( FFGLShader& shader, const char* name, double x, double y, double z )
{
	glUniform3f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ), static_cast< float >( z ) );
}
void setVec4( FFGLShader& shader, const char* name, double x, double y, double z, double w )
{
	glUniform4f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ), static_cast< float >( z ),
	             static_cast< float >( w ) );
}
void setColour( FFGLShader& shader, const char* name, const Rgb& c )
{
	setVec3( shader, name, c.r, c.g, c.b );
}
void setParams( FFGLShader& shader, const char* name, const double p[ 6 ] )
{
	float f[ 6 ];
	for( int i = 0; i < 6; ++i )
		f[ i ] = static_cast< float >( p[ i ] );
	glUniform1fv( location( shader, name ), 6, f );
}
void setMat3( FFGLShader& shader, const char* name, const double m[ 9 ] )
{
	float f[ 9 ];
	for( int i = 0; i < 9; ++i )
		f[ i ] = static_cast< float >( m[ i ] );
	glUniformMatrix3fv( location( shader, name ), 1, GL_TRUE, f );
}

void bindUnit( int unit, GLuint texture )
{
	glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
	glBindTexture( GL_TEXTURE_2D, texture );
	glActiveTexture( GL_TEXTURE0 );
}

/// Unbind units 0 .. count-1 and leave unit 0 active: the host gets its
/// context back with none of our textures in it.
void unbindUnits( int count )
{
	for( int unit = count - 1; unit >= 0; --unit )
	{
		glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}
	glActiveTexture( GL_TEXTURE0 );
}

void drawInto( PassBuffer& buffer )
{
	glBindFramebuffer( GL_FRAMEBUFFER, buffer.GetGLID() );
	glViewport( 0, 0, static_cast< GLsizei >( buffer.GetWidth() ), static_cast< GLsizei >( buffer.GetHeight() ) );
}

void multiply( const double a[ 9 ], const double b[ 9 ], double out[ 9 ] )
{
	for( int r = 0; r < 3; ++r )
		for( int c = 0; c < 3; ++c )
			out[ r * 3 + c ] = a[ r * 3 ] * b[ c ] + a[ r * 3 + 1 ] * b[ 3 + c ] + a[ r * 3 + 2 ] * b[ 6 + c ];
}

/// Rodrigues' rotation about the grey axis: a hue turn that keeps grey grey.
void hueMatrix( double degrees, double m[ 9 ] )
{
	const double a = degrees * kPi / 180.0, c = std::cos( a ), s = std::sin( a ), k = 1.0 / std::sqrt( 3.0 );
	const double t = 1.0 - c;
	const double u[ 3 ] = { k, k, k };
	for( int r = 0; r < 3; ++r )
		for( int col = 0; col < 3; ++col )
			m[ r * 3 + col ] = ( r == col ? c : 0.0 ) + t * u[ r ] * u[ col ];
	m[ 1 ] -= s * u[ 2 ];
	m[ 2 ] += s * u[ 1 ];
	m[ 3 ] += s * u[ 2 ];
	m[ 5 ] -= s * u[ 0 ];
	m[ 6 ] -= s * u[ 1 ];
	m[ 7 ] += s * u[ 0 ];
}

double wrap( double value, double period )
{
	const double w = std::fmod( value, period );
	return w < 0.0 ? w + period : w;
}
} // namespace

static_assert( PT_COUNT_ALL - PT_ABOUT_TEXT == stoatworks::about::kParamCount,
               "the About run no longer matches StoatworksAbout.h" );

//---------------------------------------------------------------------------
LorenzPlugin::LorenzPlugin( bool effect ) :
	isEffect( effect ),
	hostOrder( HostOrder( effect ) )
{
	SetMinInputs( isEffect ? 1 : 0 );
	SetMaxInputs( isEffect ? 1 : 0 );
	SetTimeSupported( true );

	std::fill( std::begin( idToHost ), std::end( idToHost ), -1 );
	for( size_t i = 0; i < hostOrder.size(); ++i )
		idToHost[ hostOrder[ i ] ] = static_cast< int >( i );

	//-------------------------------------------------------------------
	// Defaults FIRST, every one, before a single declaration: the SDK's
	// instantiate sweep pushes the DECLARED defaults into every instance.
	//
	// The source: Lorenz from the front, a little to one side (Yaw -20,
	// Pitch 10) so both wings and their holes sit side by side, orbiting
	// slowly toward its widest view first; 256k points of 1 px, no glow, an
	// exposure under saturation: a fine grain, not a fog.
	// The Over: the same, with a half-second Trail, painted by the clip on
	// black (Swarm Only -- painted by the clip and laid Over it, the swarm is
	// the clip's own colour on the clip, and vanishes), the clip's motion
	// pushing it toward Aizawa.
	//-------------------------------------------------------------------
	params[ PT_SHAPE_A ]      = static_cast< float >( model::PresetIndex( "Lorenz" ) );
	params[ PT_SHAPE_B ]      = static_cast< float >( model::PresetIndex( "Aizawa" ) );
	params[ PT_MORPH ]        = 0.0f;
	params[ PT_MORPH_SYNC ]   = static_cast< float >( Sync::Off );
	params[ PT_SPEED ]        = ParamFromSpeed( 1.0 );
	params[ PT_COUNT ]        = 2.0f;//256k: fine grain, not a smooth fog
	params[ PT_RESET ]        = 0.0f;
	params[ PT_SEED_SIZE ]    = ParamFromSeedSize( 0.1 );
	params[ PT_YAW ]          = ParamFromYaw( -20.0 );
	params[ PT_PITCH ]        = ParamFromPitch( 10.0 );
	params[ PT_ZOOM ]         = ParamFromZoom( 1.0 );
	params[ PT_ORBIT ]        = ParamFromOrbit( -6.0 );
	params[ PT_ORBIT_SYNC ]   = static_cast< float >( Sync::Off );
	params[ PT_COLOUR_BY ]    = static_cast< float >( isEffect ? ColourBy::Clip : ColourBy::Speed );
	params[ PT_PALETTE ]      = static_cast< float >( Palette::Ember );
	params[ PT_HUE ]          = 0.0f;
	params[ PT_EXPOSURE ]     = ParamFromExposure( isEffect ? 0.3 : 0.12 );//the clip paints the cover: it wants near full
	params[ PT_TRAIL ]        = isEffect ? ParamFromTrail( 0.5 ) : 0.0f;
	params[ PT_POINT_SIZE ]   = ParamFromPointSize( 1.0 );
	params[ PT_GLOW ]         = 0.0f;
	params[ PT_GLOW_RADIUS ]  = ParamFromGlowRadius( 0.01 );
	params[ PT_BACKGROUND ]   = static_cast< float >( Background::Black );
	params[ PT_GRAIN ]        = 0.2f;
	params[ PT_COMPOSITE ]    = static_cast< float >( Composite::SwarmOnly );
	params[ PT_MIX ]          = 1.0f;
	params[ PT_MOTION_MORPH ] = 0.5f;
	params[ PT_MOTION_SPEED ] = 0.3f;
	params[ PT_MOTION_GAIN ]  = ParamFromMotionGain( 1.0 );
	params[ PT_MOTION_LAG ]   = ParamFromMotionLag( 0.3 );

	auto option = [ this ]( unsigned int host, const char* name, float value, int count, auto nameOf ) {
		SetOptionParamInfo( host, name, static_cast< unsigned int >( count ), value );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( host, static_cast< unsigned int >( i ), nameOf( i ), static_cast< float >( i ) );
	};
	for( unsigned int host = 0; host < hostOrder.size(); ++host )
	{
		const unsigned int id = hostOrder[ host ];
		const char* name      = NameOf( id );
		switch( id )
		{
		case PT_SHAPE_A:
		case PT_SHAPE_B: option( host, name, params[ id ], ShapeCount(), ShapeName ); break;
		case PT_MORPH_SYNC:
		case PT_ORBIT_SYNC: option( host, name, params[ id ], static_cast< int >( Sync::Count ), SyncName ); break;
		case PT_COUNT: option( host, name, params[ id ], CountOptions(), CountName ); break;
		case PT_COLOUR_BY: option( host, name, params[ id ], ColourByCount( isEffect ), ColourByName ); break;
		case PT_PALETTE: option( host, name, params[ id ], static_cast< int >( Palette::Count ), PaletteName ); break;
		case PT_BACKGROUND: option( host, name, params[ id ], static_cast< int >( Background::Count ), BackgroundName ); break;
		case PT_COMPOSITE: option( host, name, params[ id ], static_cast< int >( Composite::Count ), CompositeName ); break;
		case PT_RESET: SetParamInfo( host, name, FF_TYPE_EVENT, false ); break;
		case PT_ABOUT_TEXT: SetParamInfo( host, "About", FF_TYPE_TEXT, stoatworks::about::defaultText() ); break;
		default:
			if( id > PT_ABOUT_TEXT )
				SetParamInfo( host, stoatworks::about::buttons()[ id - PT_ABOUT_TEXT - 1 ].label, FF_TYPE_EVENT, false );
			else
				SetParamInfo( host, name, FF_TYPE_STANDARD, params[ id ] );
			break;
		}
		SetParamGroup( host, GroupOf( id ) );
	}
}

//---------------------------------------------------------------------------
FFResult LorenzPlugin::InitGL( const FFGLViewportStruct* vp )
{
	diag::init();
	diag::info( std::string( "GL vendor=" ) + glStringOrUnknown( GL_VENDOR ) + " renderer="
	            + glStringOrUnknown( GL_RENDERER ) + " version=" + glStringOrUnknown( GL_VERSION ) );

	using namespace shaders;
	const std::string quadVertex  = Assemble( false, { kQuadVertex } );
	const std::string pointVertex = Assemble( isEffect, { kSystems, kPointVertex } );
	struct Stage
	{
		FFGLShader* shader;
		const std::string* vertex;
		std::string fragment;
		const char* name;
		bool needed;
	};
	const Stage stages[] = {
		{ &seedShader, &quadVertex, Assemble( false, { kHash, kSeedFragment } ), "seed", true },
		{ &stepShader, &quadVertex, Assemble( false, { kHash, kSystems, kStepFragment } ), "step", true },
		{ &recountShader, &quadVertex, Assemble( false, { kHash, kRecountFragment } ), "recount", true },
		{ &pointShader, &pointVertex, Assemble( false, { kSplatFragment } ), "point", true },
		{ &decayShader, &quadVertex, Assemble( false, { kDecayFragment } ), "decay", true },
		{ &toneShader, &quadVertex, Assemble( false, { kToneFragment } ), "tone", true },
		{ &blurShader, &quadVertex, Assemble( false, { kBlurFragment } ), "blur", true },
		{ &compositeShader, &quadVertex, Assemble( isEffect, { kHash, kCompositeFragment } ), "composite", true },
		{ &lumaShader, &quadVertex, Assemble( false, { kLumaFragment } ), "luma", isEffect },
	};
	for( const Stage& stage : stages )
	{
		if( !stage.needed || stage.shader->Compile( stage.vertex->c_str(), stage.fragment.c_str() ) )
			continue;
		diag::error( std::string( "the " ) + stage.name + " shader failed to compile - the plugin will do nothing" );
		FFGLLog::LogToHost( "Lorenz: shader failed to compile" );
		DeInitGL();
		return FF_FAIL;
	}
	if( !quad.Initialise() )
	{
		diag::error( "quad geometry failed to initialise" );
		DeInitGL();
		return FF_FAIL;
	}
	glGenVertexArrays( 1, &emptyVao );
	slotPreset[ 0 ] = slotPreset[ 1 ] = -1;
	frameState.slot[ 0 ].system = frameState.slot[ 1 ].system = -1;
	accFresh      = true;
	lumaPrevValid = false;
	diag::info( isEffect ? "initialised (Over)" : "initialised (source)" );
	return CFFGLPlugin::InitGL( vp );
}

//---------------------------------------------------------------------------
void LorenzPlugin::UpdateClock()
{
	const double wallNow = wallSeconds();
	if( wallStart < 0.0 )
		wallStart = wallNow;
	const double raw = hostTime;

	//Resolume sends milliseconds through SetTime and harnesses send seconds:
	//vote on the unit against the wall clock (rosette's code, via fanfold),
	//and run on the wall clock until it is settled.
	if( clockScale == 0.0 && raw >= 0.0 && lastRawTime >= 0.0 && lastWallTime >= 0.0 )
	{
		const double hostDelta = raw - lastRawTime;
		const double wallDelta = wallNow - lastWallTime;
		if( hostDelta > 0.0 && wallDelta >= 0.0005 )
		{
			const double ratio = hostDelta / wallDelta;
			if( ratio > 0.1 && ratio < 10.0 )
				++secondsVotes;
			else if( ratio > 100.0 && ratio < 10000.0 )
				++millisVotes;
			if( secondsVotes >= kClockVotes || millisVotes >= kClockVotes )
			{
				clockScale  = millisVotes > secondsVotes ? 0.001 : 1.0;
				settledJump = true;
				diag::info( clockScale < 1.0 ? "host clock is in milliseconds" : "host clock is in seconds" );
			}
		}
	}
	if( raw >= 0.0 )
		lastRawTime = raw;
	lastWallTime = wallNow;
	now          = ( raw >= 0.0 && clockScale != 0.0 ) ? raw * clockScale : wallNow - wallStart;
}

//---------------------------------------------------------------------------
// The state. A new Count keeps the cloud (recount); the slots are seeded only
// on the first frame, on Reset, and when a slot's system changes.
//---------------------------------------------------------------------------
bool LorenzPlugin::EnsureState( int w, int h )
{
	if( w == gridW && h == gridH && state[ 0 ][ cur[ 0 ] ].IsValid() )
		return true;
	for( int slot = 0; slot < 2; ++slot )
	{
		PassBuffer& old = state[ slot ][ cur[ slot ] ];
		const bool keep = old.IsValid() && slotPreset[ slot ] >= 0 && gridW > 0;
		if( keep )
		{
			if( !spare.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
				return false;
			drawInto( spare );
			ScopedShaderBinding bind( recountShader.GetGLID() );
			bindUnit( 0, old.TextureID() );
			setInt( recountShader, "Old", 0 );
			setIvec2( recountShader, "OldGrid", gridW, gridH );
			setIvec2( recountShader, "Grid", w, h );
			const model::Preset& preset = model::PresetAt( slotPreset[ slot ] );
			setFloat( recountShader, "Nudge", kRecountNudge / preset.scale );
			setInt( recountShader, "IsMap", model::Info( preset.system ).map ? 1 : 0 );
			quad.Draw();
			unbindUnits( 1 );
			std::swap( old, spare );
			spare.Destroy();
		}
		else if( !old.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
			return false;
		if( !state[ slot ][ 1 - cur[ slot ] ].Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
			return false;
	}
	gridW = w;
	gridH = h;
	return true;
}

bool LorenzPlugin::EnsureRaster( int w, int h )
{
	if( w == rasterW && h == rasterH && acc.IsValid() )
		return true;
	const int hw = std::max( 1, w / 2 ), hh = std::max( 1, h / 2 );
	if( !acc.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Nearest )
	    || !layer.Ensure( w, h, GL_RGBA16F, PassBuffer::Sampling::Linear )
	    || !glowTmp.Ensure( hw, hh, GL_RGBA16F, PassBuffer::Sampling::Linear )
	    || !glow.Ensure( hw, hh, GL_RGBA16F, PassBuffer::Sampling::Linear ) )
		return false;
	if( isEffect )
	{
		const int cell = std::max( 1, w / kMotionCells );
		motionW        = std::max( 1, w / cell );
		motionH        = std::max( 1, h / cell );
		if( !lumaGrid.Ensure( motionW, motionH, GL_R32F, PassBuffer::Sampling::Nearest ) )
			return false;
		lumaPrevValid = false;
	}
	rasterW  = w;
	rasterH  = h;
	accFresh = true;
	return true;
}

void LorenzPlugin::SeedSlot( int slot, int presetIndex )
{
	const model::Preset& preset = model::PresetAt( presetIndex );
	drawInto( state[ slot ][ cur[ slot ] ] );
	ScopedShaderBinding bind( seedShader.GetGLID() );
	setIvec2( seedShader, "Grid", gridW, gridH );
	setVec3( seedShader, "Start", preset.start[ 0 ], preset.start[ 1 ], preset.start[ 2 ] );
	setFloat( seedShader, "SeedRadius", SeedSizeFromParam( params[ PT_SEED_SIZE ] ) / preset.scale );
	setInt( seedShader, "IsMap", model::Info( preset.system ).map ? 1 : 0 );
	setInt( seedShader, "Spin", preset.system == model::System::Aizawa ? 1 : 0 );
	quad.Draw();
	slotPreset[ slot ]       = presetIndex;
	SlotState& s             = frameState.slot[ slot ];
	s.system                 = static_cast< int >( preset.system );
	s.steps                  = 0;
	s.dropped                = 0;
	s.modelTime              = 0.0;
	owed[ slot ]             = 0.0;
	++frameState.seeds;
}

/// What a slot runs with: slot 0 the morph of A and B when they share a
/// system (A's alone otherwise), slot 1 B's. (1 - t) a + t b, so the ends are
/// A and B exactly.
void LorenzPlugin::SlotParams( int slot, double out[ 6 ] ) const
{
	const int count             = ShapeCount();
	const model::Preset& a      = model::PresetAt( OptionIndex( params[ PT_SHAPE_A ], count ) );
	const model::Preset& b      = model::PresetAt( OptionIndex( params[ PT_SHAPE_B ], count ) );
	const double t              = frameState.morph;
	for( int i = 0; i < 6; ++i )
	{
		if( slot == 1 )
			out[ i ] = b.p[ i ];
		else if( a.system == b.system )
			out[ i ] = ( 1.0 - t ) * a.p[ i ] + t * b.p[ i ];
		else
			out[ i ] = a.p[ i ];
	}
	const model::System system = slot == 1 ? b.system : a.system;
	if( ( testFlags & kTestSwapSigmaRho ) != 0 && ( system == model::System::Lorenz || system == model::System::Chen ) )
		std::swap( out[ 0 ], out[ 1 ] );
}

void LorenzPlugin::StepSlot( int slot, int steps )
{
	SlotState& s = frameState.slot[ slot ];
	if( steps <= 0 || s.system < 0 )
		return;
	const model::System system  = static_cast< model::System >( s.system );
	const model::SystemInfo& info = model::Info( system );
	const model::Preset& preset = model::PresetAt( slotPreset[ slot ] );
	double p[ 6 ];
	SlotParams( slot, p );
	for( int i = 0; i < 6; ++i )
		s.params[ i ] = p[ i ];
	const double tilt = info.tilt * kPi / 180.0;
	ScopedShaderBinding bind( stepShader.GetGLID() );
	FFGLShader& sh = stepShader;
	setIvec2( sh, "Grid", gridW, gridH );
	setInt( sh, "State", 0 );
	setInt( sh, "System", s.system );
	setParams( sh, "P", p );
	setFloat( sh, "H", info.h );
	setFloat( sh, "HalfH", 0.5 * info.h );
	setFloat( sh, "SixthH", info.h / 6.0 );
	setInt( sh, "Euler", ( testFlags & kTestEuler ) != 0 ? 1 : 0 );
	setVec3( sh, "Start", preset.start[ 0 ], preset.start[ 1 ], preset.start[ 2 ] );
	setFloat( sh, "SeedRadius", SeedSizeFromParam( params[ PT_SEED_SIZE ] ) / preset.scale );
	setVec4( sh, "Norm", preset.centre[ 0 ], preset.centre[ 1 ], preset.centre[ 2 ], preset.scale );
	setVec2( sh, "TiltCS", std::cos( tilt ), std::sin( tilt ) );
	setInt( sh, "Spin", system == model::System::Aizawa ? 1 : 0 );
	int left = steps;
	while( left > 0 )
	{
		const int now = std::min( left, kStepsPerPass );
		setInt( sh, "Steps", now );
		setUint( sh, "StepSalt", static_cast< unsigned int >( s.steps + 1 ) );
		bindUnit( 0, state[ slot ][ cur[ slot ] ].TextureID() );
		drawInto( state[ slot ][ 1 - cur[ slot ] ] );
		quad.Draw();
		cur[ slot ] = 1 - cur[ slot ];
		s.steps += now;
		left -= now;
	}
	unbindUnits( 1 );
	s.modelTime = static_cast< double >( s.steps ) * info.h;
}

//---------------------------------------------------------------------------
// The Over's motion: the clip's luma as box means on a grid of whole-pixel
// cells, read back; the mean absolute change, divided by the frame's time.
// A per-SECOND energy: at 120 fps a frame's difference is half what it is at
// 60 for the same movement, and dividing by dt undoes exactly that.
//---------------------------------------------------------------------------
double LorenzPlugin::MeasureMotion( const FFGLTextureStruct* input, double dt )
{
	drawInto( lumaGrid );
	{
		ScopedShaderBinding bind( lumaShader.GetGLID() );
		bindUnit( 0, input->Handle );
		setInt( lumaShader, "ClipIn", 0 );
		setIvec2( lumaShader, "ClipSize", static_cast< int >( input->Width ), static_cast< int >( input->Height ) );
		setIvec2( lumaShader, "MotionGrid", motionW, motionH );
		quad.Draw();
		unbindUnits( 1 );
	}
	lumaNow.resize( static_cast< size_t >( motionW ) * motionH );
	glPixelStorei( GL_PACK_ALIGNMENT, 1 );
	glReadPixels( 0, 0, motionW, motionH, GL_RED, GL_FLOAT, lumaNow.data() );
	double energy = 0.0;
	if( lumaPrevValid && lumaPrev.size() == lumaNow.size() && dt > 0.0 )
	{
		double sum = 0.0;
		for( size_t i = 0; i < lumaNow.size(); ++i )
			sum += std::fabs( static_cast< double >( lumaNow[ i ] ) - lumaPrev[ i ] );
		const double mean = sum / static_cast< double >( lumaNow.size() );
		energy            = ( testFlags & kTestMotionPerFrame ) != 0 ? mean * 60.0 : mean / dt;
	}
	lumaPrev      = lumaNow;
	lumaPrevValid = true;
	return energy;
}

//---------------------------------------------------------------------------
FFResult LorenzPlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( pgl == nullptr || !compositeShader.IsReady() )
		return FF_FAIL;
	const FFGLTextureStruct* input = nullptr;
	if( isEffect )
	{
		if( pgl->numInputTextures < 1 || pgl->inputTextures[ 0 ] == nullptr )
			return FF_FAIL;
		input = pgl->inputTextures[ 0 ];
	}

	ScopedGLState restore;
	const GLint* hostViewport = restore.saved.viewport;
	const int width           = input ? static_cast< int >( input->Width ) : hostViewport[ 2 ];
	const int height          = input ? static_cast< int >( input->Height ) : hostViewport[ 3 ];
	if( width <= 0 || height <= 0 )
		return FF_FAIL;
	glDisable( GL_BLEND );

	//-------------------------------------------------------------------
	// Time: the host's, as real elapsed seconds, frame to frame, in double.
	//-------------------------------------------------------------------
	UpdateClock();
	if( settledJump )
	{
		lastNow     = -1.0;
		settledJump = false;
	}
	double dt = 0.0;
	if( lastNow >= 0.0 )
	{
		const double step = now - lastNow;
		if( step >= 0.0 && step <= kMaxFrameDelta )
			dt = step;
	}
	lastNow = now;
	if( ( testFlags & kTestPerFrameClock ) != 0 && dt > 0.0 )
		dt = 1.0 / 60.0;//the bug: every frame is a sixtieth

	//-------------------------------------------------------------------
	// Buffers, every one allocated before anything is bound (the SDK's
	// scoped bindings clear what they touch).
	//-------------------------------------------------------------------
	int gw = 0, gh = 0;
	CountGrid( OptionIndex( params[ PT_COUNT ], CountOptions() ), gw, gh );
	if( testGridW > 0 && testGridH > 0 )
	{
		gw = testGridW;
		gh = testGridH;
	}
	if( !EnsureRaster( width, height ) || !EnsureState( gw, gh ) )
		return FF_FAIL;
	frameState.width      = width;
	frameState.height     = height;
	frameState.gridWidth  = gw;
	frameState.gridHeight = gh;

	//-------------------------------------------------------------------
	// The tempo, the motion, and from them the Morph.
	//-------------------------------------------------------------------
	ownBeats += dt * ( beatSeen ? hostBpm : 120.0 ) / 60.0;
	const double bars = beatSeen ? barsCounted + hostBarPhase : ownBeats / 4.0;
	if( isEffect )
	{
		const double raw = MeasureMotion( input, dt );
		const double lag = MotionLagFromParam( params[ PT_MOTION_LAG ] );
		if( dt > 0.0 )
			motionSmoothed = lag > 0.0 ? motionSmoothed + ( raw - motionSmoothed ) * ( 1.0 - std::exp( -dt / lag ) ) : raw;
		frameState.motionRaw = raw;
		frameState.motion    = motionSmoothed;
		frameState.steer     = std::clamp( motionSmoothed * MotionGainFromParam( params[ PT_MOTION_GAIN ] ), 0.0, 1.0 );
	}
	const double steer = isEffect ? frameState.steer : 0.0;
	const int morphBars = SyncBars( OptionIndex( params[ PT_MORPH_SYNC ], static_cast< int >( Sync::Count ) ) );
	double morph        = MorphFromParam( params[ PT_MORPH ] );
	if( morphBars > 0 )
	{
		//Ping-pong: A to B over the period, back over the next. On a bar that
		//ends a period the phase is a whole number and the Morph is 0 or 1
		//exactly.
		const double phase = bars / morphBars;
		const double whole = std::floor( phase );
		const double f     = phase - whole;
		morph              = std::fmod( whole, 2.0 ) == 0.0 ? f : 1.0 - f;
	}
	if( isEffect && steer > 0.0 )
		morph = std::clamp( morph + MotionAmountFromParam( params[ PT_MOTION_MORPH ] ) * steer, 0.0, 1.0 );
	frameState.morph = morph;

	//-------------------------------------------------------------------
	// The slots: A's system in slot 0, B's in slot 1 when it differs. A
	// slot is seeded on the first frame, on Reset, and when its system
	// changes; a preset change within a system keeps the cloud.
	//-------------------------------------------------------------------
	const int count  = ShapeCount();
	const int indexA = OptionIndex( params[ PT_SHAPE_A ], count ), indexB = OptionIndex( params[ PT_SHAPE_B ], count );
	const model::Preset& A = model::PresetAt( indexA );
	const model::Preset& B = model::PresetAt( indexB );
	const bool cross       = A.system != B.system;
	frameState.cross       = cross;
	if( params[ PT_RESET ] > 0.5f && lastReset <= 0.5f )
		resetPending = true;
	lastReset = params[ PT_RESET ];
	if( resetPending || frameState.slot[ 0 ].system != static_cast< int >( A.system ) )
		SeedSlot( 0, indexA );
	else
		slotPreset[ 0 ] = indexA;
	if( cross )
	{
		if( resetPending || frameState.slot[ 1 ].system != static_cast< int >( B.system ) )
			SeedSlot( 1, indexB );
		else
			slotPreset[ 1 ] = indexB;
	}
	else
	{
		frameState.slot[ 1 ].system = -1;
		slotPreset[ 1 ]             = -1;
	}
	resetPending = false;

	//-------------------------------------------------------------------
	// The steps: Speed is model time a second of host time, times the
	// system's own time scale.
	//-------------------------------------------------------------------
	const double speed = SpeedFromParam( params[ PT_SPEED ] ) * ( 1.0 + 3.0 * ( isEffect ? MotionAmountFromParam( params[ PT_MOTION_SPEED ] ) * steer : 0.0 ) );
	frameState.speed   = speed;
	for( int slot = 0; slot < ( cross ? 2 : 1 ); ++slot )
	{
		const model::SystemInfo& info = model::Info( frameState.slot[ slot ].system );
		const model::StepPlan plan    = model::PlanSteps( owed[ slot ], dt, speed * info.timeScale / info.h, kMaxStepsPerFrame );
		frameState.slot[ slot ].dropped += plan.dropped;
		StepSlot( slot, plan.steps );
		double p[ 6 ];
		SlotParams( slot, p );
		for( int i = 0; i < 6; ++i )
			frameState.slot[ slot ].params[ i ] = p[ i ];
	}

	//-------------------------------------------------------------------
	// What is drawn: slot 0 alone (one system, or Morph 0), slot 1 alone
	// (Morph 1 across systems), or the two blended in their own boxes.
	//-------------------------------------------------------------------
	const double t = morph;
	int drawMode   = 0;
	if( cross )
		drawMode = t == 0.0 ? 0 : ( t == 1.0 ? 1 : 2 );
	frameState.drawMode = drawMode;
	struct Drawn
	{
		int slot;
		int system;
		double p[ 6 ];
		double centre[ 3 ];
		double scale;
		double meanSpeed;
		double ageScale;
		double tilt;
		bool map;
	};
	auto drawnOf = [ & ]( int slot, const model::Preset& own, const model::Preset* other, double mixT ) {
		Drawn d;
		d.slot   = slot;
		d.system = static_cast< int >( own.system );
		SlotParams( slot, d.p );
		const model::SystemInfo& info = model::Info( own.system );
		for( int i = 0; i < 3; ++i )
			d.centre[ i ] = other ? ( 1.0 - mixT ) * own.centre[ i ] + mixT * other->centre[ i ] : own.centre[ i ];
		d.scale     = other ? ( 1.0 - mixT ) * own.scale + mixT * other->scale : own.scale;
		d.meanSpeed = other ? ( 1.0 - mixT ) * own.meanSpeed + mixT * other->meanSpeed : own.meanSpeed;
		d.ageScale  = info.timeScale;
		d.tilt      = info.tilt;
		d.map       = info.map;
		if( identityFrame || ( testFlags & kTestNoNormalise ) != 0 )
		{
			d.centre[ 0 ] = d.centre[ 1 ] = d.centre[ 2 ] = 0.0;
			d.scale                                       = 1.0;
			if( identityFrame )
				d.tilt = 0.0;
		}
		return d;
	};
	Drawn first, second;
	if( !cross )
		first = drawnOf( 0, A, &B, t );
	else if( drawMode == 1 )
		first = drawnOf( 1, B, nullptr, 0.0 );
	else
	{
		first  = drawnOf( 0, A, nullptr, 0.0 );
		second = drawnOf( 1, B, nullptr, 0.0 );
	}

	//-------------------------------------------------------------------
	// The camera. Yaw turns about the vertical, then Pitch; a map faces the
	// camera instead (facing 0), the same angles becoming a roll in its
	// plane. Across systems the facing is mixed with the Morph.
	//-------------------------------------------------------------------
	const int orbitBars = SyncBars( OptionIndex( params[ PT_ORBIT_SYNC ], static_cast< int >( Sync::Count ) ) );
	const double orbitRate = OrbitFromParam( params[ PT_ORBIT ] );
	if( orbitBars > 0 )
		orbitTotal = ( orbitRate < 0.0 ? -360.0 : 360.0 ) * bars / orbitBars;
	else
		orbitTotal += dt * orbitRate;
	orbitAngle = wrap( orbitTotal, 360.0 );
	frameState.orbit      = orbitAngle;
	frameState.orbitTotal = orbitTotal;
	const double facingA  = first.map ? 0.0 : 1.0;
	const double facing   = drawMode == 2 ? ( 1.0 - t ) * facingA + t * ( second.map ? 0.0 : 1.0 ) : facingA;
	const double yawTotal = YawFromParam( params[ PT_YAW ] ) + orbitAngle;
	const double yaw = facing * yawTotal * kPi / 180.0, pitch = facing * PitchFromParam( params[ PT_PITCH ] ) * kPi / 180.0;
	const double roll = ( 1.0 - facing ) * yawTotal * kPi / 180.0;
	const double ry[ 9 ] = { std::cos( yaw ), 0.0, std::sin( yaw ), 0.0, 1.0, 0.0, -std::sin( yaw ), 0.0, std::cos( yaw ) };
	const double rx[ 9 ] = { 1.0, 0.0, 0.0, 0.0, std::cos( pitch ), -std::sin( pitch ), 0.0, std::sin( pitch ), std::cos( pitch ) };
	const double rz[ 9 ] = { std::cos( roll ), -std::sin( roll ), 0.0, std::sin( roll ), std::cos( roll ), 0.0, 0.0, 0.0, 1.0 };
	double pitchYaw[ 9 ], view[ 9 ];
	multiply( rx, ry, pitchYaw );
	multiply( rz, pitchYaw, view );
	const double frameA = model::FrameOf( static_cast< model::System >( first.system ) );
	const double frame  = drawMode == 2 ? ( 1.0 - t ) * frameA + t * model::FrameOf( static_cast< model::System >( second.system ) ) : frameA;
	const double focal  = ZoomFromParam( params[ PT_ZOOM ] ) * kFill * std::sqrt( kDistance * kDistance - 1.0 ) * frame;
	frameState.yaw      = yawTotal;
	frameState.facing   = facing;
	frameState.distance = kDistance;
	frameState.focal    = focal;
	std::copy( view, view + 9, frameState.view );

	//-------------------------------------------------------------------
	// The accumulation: cleared (Trail 0, a fresh buffer), or decayed by
	// exp( -dt / Trail ) with this frame's splats weighted by what decayed,
	// so a still cloud is equally bright at any Trail and any fps.
	//-------------------------------------------------------------------
	const double trail = TrailFromParam( params[ PT_TRAIL ] );
	double decay = 0.0, weight = 1.0;
	drawInto( acc );
	const bool fresh = accFresh || trail <= 0.0;
	if( fresh )
	{
		glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
		glClear( GL_COLOR_BUFFER_BIT );
	}
	else
	{
		//The factor as the GPU will hold it (a float), and the weight its
		//exact complement: a still cloud's steady state is then the
		//untrailed density to float rounding, at any fps and any Trail.
		decay  = static_cast< float >( dt > 0.0 ? std::exp( -dt / trail ) : 1.0 );
		weight = 1.0 - decay;
		ScopedShaderBinding bind( decayShader.GetGLID() );
		setFloat( decayShader, "Decay", decay );
		glEnable( GL_BLEND );
		glBlendFunc( GL_ZERO, GL_SRC_COLOR );
		quad.Draw();
		glDisable( GL_BLEND );
	}
	accFresh               = false;
	frameState.decay       = fresh ? 0.0 : decay;
	frameState.frameWeight = weight;

	const double pointSize = PointSizeFromParam( params[ PT_POINT_SIZE ] );
	const double radius    = 0.5 + 0.5 * pointSize;
	const double mass      = kPi * radius * radius / 3.0;
	const double points    = static_cast< double >( gw ) * gh;
	const double gain      = static_cast< double >( width ) * height / ( ( ( testFlags & kTestRawGain ) != 0 ? 65536.0 : points ) * mass ) * weight;
	frameState.gain        = gain;
	if( weight > 0.0 )
	{
		ScopedShaderBinding bind( pointShader.GetGLID() );
		FFGLShader& s = pointShader;
		auto setDrawn = [ & ]( const Drawn& d, const char* stateName, const char* system, const char* p, const char* norm,
		                       const char* tilt, const char* meanSpeed, const char* ageScale, int unit ) {
			bindUnit( unit, state[ d.slot ][ cur[ d.slot ] ].TextureID() );
			setInt( s, stateName, unit );
			setInt( s, system, d.system );
			setParams( s, p, d.p );
			setVec4( s, norm, d.centre[ 0 ], d.centre[ 1 ], d.centre[ 2 ], d.scale );
			setVec2( s, tilt, std::cos( d.tilt * kPi / 180.0 ), std::sin( d.tilt * kPi / 180.0 ) );
			setFloat( s, meanSpeed, d.meanSpeed );
			setFloat( s, ageScale, d.ageScale );
		};
		setDrawn( first, "StateA", "SystemA", "PA", "NormA", "TiltA", "MeanSpeedA", "AgeScaleA", 0 );
		if( drawMode == 2 )
			setDrawn( second, "StateB", "SystemB", "PB", "NormB", "TiltB", "MeanSpeedB", "AgeScaleB", 1 );
		else
		{
			bindUnit( 1, state[ first.slot ][ cur[ first.slot ] ].TextureID() );
			setInt( s, "StateB", 1 );
		}
		setIvec2( s, "Grid", gw, gh );
		setInt( s, "Blend", drawMode == 2 ? 1 : 0 );
		setFloat( s, "MorphT", t );
		setMat3( s, "View", view );
		setFloat( s, "Distance", kDistance );
		setFloat( s, "Focal", focal );
		setVec2( s, "Raster", width, height );
		setInt( s, "ColourMode", OptionIndex( params[ PT_COLOUR_BY ], ColourByCount( isEffect ) ) );
		const PaletteStops stops = Stops( OptionIndex( params[ PT_PALETTE ], static_cast< int >( Palette::Count ) ) );
		setColour( s, "Low", stops.low );
		setColour( s, "Mid", stops.mid );
		setColour( s, "High", stops.high );
		double hue[ 9 ];
		hueMatrix( HueFromParam( params[ PT_HUE ] ), hue );
		setMat3( s, "HueTurn", hue );
		setFloat( s, "SpriteSize", std::ceil( 2.0 * radius ) + 1.0 );
		setFloat( s, "Radius", radius );
		setFloat( s, "Gain", gain );
		setInt( s, "Exact", exactPoints ? 1 : 0 );
		if( isEffect )
		{
			bindUnit( 2, input->Handle );
			setInt( s, "ClipIn", 2 );
			setInt( s, "ClipFiltered", ( testFlags & kTestClipFiltered ) != 0 ? 1 : 0 );
		}
		drawInto( acc );
		glEnable( GL_BLEND );
		glBlendFunc( GL_ONE, GL_ONE );
		glEnable( GL_PROGRAM_POINT_SIZE );
		glBindVertexArray( emptyVao );
		glDrawArrays( GL_POINTS, 0, gw * gh );
		glDisable( GL_BLEND );
		unbindUnits( isEffect ? 3 : 2 );
	}

	//-------------------------------------------------------------------
	// The glow: the tone-mapped layer, blurred at half resolution.
	//-------------------------------------------------------------------
	const double glowAmount = GlowFromParam( params[ PT_GLOW ] );
	if( glowAmount > 0.0 )
	{
		drawInto( layer );
		{
			ScopedShaderBinding bind( toneShader.GetGLID() );
			bindUnit( 0, acc.TextureID() );
			setInt( toneShader, "Acc", 0 );
			setFloat( toneShader, "Exposure", ExposureFromParam( params[ PT_EXPOSURE ] ) );
			quad.Draw();
			unbindUnits( 1 );
		}
		const double sigma = std::max( 0.5, GlowRadiusFromParam( params[ PT_GLOW_RADIUS ] ) * height * 0.5 );//half-res pixels
		const int taps     = static_cast< int >( std::ceil( 2.5 * sigma ) );
		auto blur = [ & ]( PassBuffer& from, PassBuffer& to, double sx, double sy ) {
			drawInto( to );
			ScopedShaderBinding bind( blurShader.GetGLID() );
			bindUnit( 0, from.TextureID() );
			setInt( blurShader, "Source", 0 );
			setVec2( blurShader, "Step", sx, sy );
			setInt( blurShader, "Radius", taps );
			setFloat( blurShader, "Sigma", sigma );
			quad.Draw();
			unbindUnits( 1 );
		};
		blur( layer, glowTmp, 2.0 / width, 0.0 );
		blur( glowTmp, glow, 0.0, 1.0 / glow.GetHeight() );
	}

	//-------------------------------------------------------------------
	// The picture, into the host's framebuffer.
	//-------------------------------------------------------------------
	glBindFramebuffer( GL_FRAMEBUFFER, pgl->HostFBO );
	glViewport( hostViewport[ 0 ], hostViewport[ 1 ], hostViewport[ 2 ], hostViewport[ 3 ] );
	{
		ScopedShaderBinding bind( compositeShader.GetGLID() );
		FFGLShader& s = compositeShader;
		const PaletteStops stops = Stops( OptionIndex( params[ PT_PALETTE ], static_cast< int >( Palette::Count ) ) );
		bindUnit( 0, acc.TextureID() );
		bindUnit( 1, glow.TextureID() );
		setInt( s, "Acc", 0 );
		setInt( s, "Glow", 1 );
		setVec2( s, "ViewOrigin", hostViewport[ 0 ], hostViewport[ 1 ] );
		setVec2( s, "Raster", width, height );
		setFloat( s, "Exposure", ExposureFromParam( params[ PT_EXPOSURE ] ) );
		setFloat( s, "GlowAmount", glowAmount );
		setInt( s, "Gradient", OptionIndex( params[ PT_BACKGROUND ], static_cast< int >( Background::Count ) ) == 1 ? 1 : 0 );
		setColour( s, "GroundBottom", stops.groundBottom );
		setColour( s, "GroundTop", stops.groundTop );
		setFloat( s, "Grain", GrainFromParam( params[ PT_GRAIN ] ) );
		setUint( s, "GrainSeed", static_cast< unsigned int >( static_cast< long long >( std::floor( now * 24.0 ) ) & 0x7fffffff ) );
		setInt( s, "TestView", testView );
		if( isEffect )
		{
			bindUnit( 2, input->Handle );
			setInt( s, "ClipIn", 2 );
			setInt( s, "CompositeMode", OptionIndex( params[ PT_COMPOSITE ], static_cast< int >( Composite::Count ) ) );
			setFloat( s, "MixAmount", MixFromParam( params[ PT_MIX ] ) );
			setInt( s, "RawReveal", ( testFlags & kTestRawReveal ) != 0 ? 1 : 0 );
		}
		quad.Draw();
		unbindUnits( isEffect ? 3 : 2 );
	}
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
std::vector< float > LorenzPlugin::ReadStateForTest( int slot )
{
	if( slot < 0 || slot > 1 || !state[ slot ][ cur[ slot ] ].IsValid() )
		return {};
	std::vector< float > data( static_cast< size_t >( gridW ) * gridH * 4 );
	glBindTexture( GL_TEXTURE_2D, state[ slot ][ cur[ slot ] ].TextureID() );
	glPixelStorei( GL_PACK_ALIGNMENT, 1 );
	glGetTexImage( GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, data.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return data;
}

bool LorenzPlugin::LoadStateForTest( int slot, const std::vector< float >& xyzw )
{
	if( slot < 0 || slot > 1 || !state[ slot ][ cur[ slot ] ].IsValid() || xyzw.size() != static_cast< size_t >( gridW ) * gridH * 4 )
		return false;
	glBindTexture( GL_TEXTURE_2D, state[ slot ][ cur[ slot ] ].TextureID() );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, gridW, gridH, GL_RGBA, GL_FLOAT, xyzw.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return true;
}

bool LorenzPlugin::AdvanceForTest( int slot, int steps )
{
	if( slot < 0 || slot > 1 || !state[ slot ][ cur[ slot ] ].IsValid() || !stepShader.IsReady() || frameState.slot[ slot ].system < 0 )
		return false;
	GLint viewport[ 4 ], fbo = 0;
	glGetIntegerv( GL_VIEWPORT, viewport );
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
	StepSlot( slot, steps );
	glBindFramebuffer( GL_FRAMEBUFFER, static_cast< GLuint >( fbo ) );
	glViewport( viewport[ 0 ], viewport[ 1 ], viewport[ 2 ], viewport[ 3 ] );
	return true;
}

//---------------------------------------------------------------------------
FFResult LorenzPlugin::DeInitGL()
{
	for( FFGLShader* shader : { &seedShader, &stepShader, &recountShader, &pointShader, &decayShader, &toneShader, &blurShader,
	                            &compositeShader, &lumaShader } )
		shader->FreeGLResources();
	quad.Release();
	if( emptyVao != 0 )
		glDeleteVertexArrays( 1, &emptyVao );
	emptyVao = 0;
	for( PassBuffer* buffer : { &state[ 0 ][ 0 ], &state[ 0 ][ 1 ], &state[ 1 ][ 0 ], &state[ 1 ][ 1 ], &spare, &acc, &layer, &glowTmp, &glow,
	                            &lumaGrid } )
		buffer->Destroy();
	gridW = gridH = rasterW = rasterH = 0;
	slotPreset[ 0 ] = slotPreset[ 1 ] = -1;
	frameState.slot[ 0 ].system = frameState.slot[ 1 ].system = -1;
	accFresh      = true;
	lumaPrevValid = false;
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
FFResult LorenzPlugin::SetTime( double time )
{
	hostTime = time;
	return FF_SUCCESS;
}

void LorenzPlugin::SetBeatInfo( float newBpm, float newBarPhase )
{
	CFFGLPlugin::SetBeatInfo( newBpm, newBarPhase );
	if( newBpm > 0.0f )
	{
		beatSeen = true;
		hostBpm  = newBpm;
	}
	const double phase = std::clamp( static_cast< double >( newBarPhase ), 0.0, 1.0 );
	//The phase wraps at every downbeat: a fall of more than half a bar is
	//one, a small step back is the host's jitter.
	if( lastBarPhase >= 0.0 && phase < lastBarPhase - 0.5 )
		barsCounted += 1.0;
	lastBarPhase = phase;
	hostBarPhase = phase;
}

char* LorenzPlugin::GetTextParameter( unsigned int index )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
	{
		static const std::string text = stoatworks::about::textParam( 0 );
		return const_cast< char* >( text.c_str() );
	}
	return CFFGLPlugin::GetTextParameter( index );
}

FFResult LorenzPlugin::SetTextParameter( unsigned int index, const char* value )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
		return FF_SUCCESS;
	return CFFGLPlugin::SetTextParameter( index, value );
}

char* LorenzPlugin::GetParameterDisplay( unsigned int index )
{
	//Never CFFGLPlugin's: it dereferences the host pointer, which an offline
	//harness does not have.
	if( index >= hostOrder.size() )
		return nullptr;
	const unsigned int id = hostOrder[ index ];
	if( id == PT_ABOUT_TEXT )
		return GetTextParameter( index );
	displayValue = DisplayOf( id, params[ id ] );
	if( displayValue.empty() )
	{
		char buffer[ 32 ] = {};
		std::snprintf( buffer, sizeof( buffer ), "%.4g", params[ id ] );
		displayValue = buffer;
	}
	return displayValue.data();
}

FFResult LorenzPlugin::SetFloatParameter( unsigned int index, float value )
{
	if( index >= hostOrder.size() )
		return FF_FAIL;
	const unsigned int id = hostOrder[ index ];
	if( id >= PT_ABOUT_TEXT )
		return stoatworks::about::handleParam( id - PT_ABOUT_TEXT, value ) ? FF_SUCCESS : FF_FAIL;
	params[ id ] = value;
	return FF_SUCCESS;
}

float LorenzPlugin::GetFloatParameter( unsigned int index )
{
	return index < hostOrder.size() ? params[ hostOrder[ index ] ] : 0.0f;
}

void LorenzPlugin::SetById( unsigned int id, float value )
{
	const int host = HostIndexOf( id );
	if( host >= 0 )
		SetFloatParameter( static_cast< unsigned int >( host ), value );
}

} // namespace lorenz
