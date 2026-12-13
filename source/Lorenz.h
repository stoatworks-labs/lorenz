#pragma once

#include "Controls.h"
#include "PassBuffer.h"

#include <FFGLSDK.h>

// After FFGLSDK.h, which is where FFUInt32 comes from.
#include "StoatworksAboutParams.h"

#include <string>
#include <vector>

namespace lorenz
{
/// One state slot: which preset's system it runs, and how far it has run.
struct SlotState
{
	int system         = -1;   ///< model::System, -1 when idle
	long long steps    = 0;    ///< steps since its seed
	long long dropped  = 0;    ///< steps the per-frame cap dropped
	double modelTime   = 0.0;  ///< steps * h
	double params[ 6 ] = {};   ///< what it ran with this frame
};

/// What a frame did, for the harness and the log.
struct FrameState
{
	int width = 0, height = 0;
	int gridWidth = 0, gridHeight = 0;
	bool cross      = false;   ///< A and B are different systems: two slots run
	SlotState slot[ 2 ];
	int seeds        = 0;      ///< whole-cloud seeds so far (first frame, Reset, a system change)
	double morph     = 0.0;    ///< the effective Morph (sync, motion)
	int drawMode     = 0;      ///< 0 slot A alone, 1 slot B alone, 2 the blend
	double yaw       = 0.0;    ///< degrees, Yaw + the orbit
	double orbit     = 0.0;    ///< the orbit's own angle, degrees (wrapped to 360)
	double orbitTotal = 0.0;   ///< the orbit's angle, unwrapped
	double facing    = 1.0;    ///< 1 a flow's free camera, 0 a map's face-on
	double gain      = 0.0;    ///< the splat gain this frame
	double frameWeight = 1.0;  ///< what this frame's splats were weighted by (Trail)
	double decay     = 1.0;    ///< what the accumulation was multiplied by
	double motionRaw = 0.0;    ///< the Over: mean |luma change| a second, this frame
	double motion    = 0.0;    ///< ... after Motion Lag
	double steer     = 0.0;    ///< clamp( motion * gain, 0, 1 )
	double speed     = 0.0;    ///< the effective Speed (x)
	double distance  = 0.0, focal = 0.0;
	double view[ 9 ] = {};     ///< the camera rotation, row-major (world to eye)
};

/// Test flags (harness only). Each makes the plugin wrong on purpose: the
/// --negative models.
enum TestFlag : int
{
	kTestEuler          = 1,  ///< forward Euler in place of RK4
	kTestSwapSigmaRho   = 2,  ///< Lorenz and Chen: the first two parameters swapped
	kTestPerFrameClock  = 4,  ///< every frame taken as 1/60 s: the fps bug
	kTestRawGain        = 8,  ///< the splat gain not divided by the Count
	kTestMotionPerFrame = 16, ///< the Over's motion a frame (times 60), not a second
	kTestClipFiltered   = 32, ///< the Over's Clip colour read filtered, off-centre
	kTestRawReveal      = 64, ///< Reveal by the raw density, not the tone map
	kTestNoNormalise    = 128,///< drawn in system units, no centre or scale
};

/**
    The plugin: the source (`isEffect` false), a cloud of points following a
    strange attractor, drawn where they are; and the Over (`isEffect` true),
    the same cloud over a clip, painted by it and steered by its motion. One
    class, two registrations; see SourcePlugin.cpp and EffectPlugin.cpp.

    Host indices are NOT ParamIds: each plugin declares its own dense list,
    `HostOrder( isEffect )`. The host-facing calls translate; everything
    inside works in ParamIds.

    Time is the host's, frame to frame in double. Every rate is per second of
    it: the model's steps, the orbit, the trail's decay, the motion energy.
*/
class LorenzPlugin : public CFFGLPlugin
{
public:
	explicit LorenzPlugin( bool isEffect );
	~LorenzPlugin() override = default;

	FFResult InitGL( const FFGLViewportStruct* viewport ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* input ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	char* GetTextParameter( unsigned int index ) override;
	/// The base class's stub fails, and a failed default deletes the instance
	/// -- so without this no real host can load the plugin.
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;
	void SetBeatInfo( float bpm, float barPhase ) override;

	bool IsEffect() const
	{
		return isEffect;
	}
	unsigned int ParamCount() const
	{
		return static_cast< unsigned int >( hostOrder.size() );
	}
	int HostIndexOf( unsigned int id ) const
	{
		return id < PT_COUNT_ALL ? idToHost[ id ] : -1;
	}
	void SetById( unsigned int id, float value );
	float GetById( unsigned int id ) const
	{
		return id < PT_COUNT_ALL ? params[ id ] : 0.0f;
	}

	//-------------------------------------------------------------------
	// For the harness. Nothing in the plugin's own operation calls these.
	//-------------------------------------------------------------------
	void SetClockScaleForTest( double scale )
	{
		clockScale = scale;
	}
	void SetTestFlagsForTest( int flags )
	{
		testFlags = flags;
	}
	void SetTestViewForTest( int view )
	{
		testView = view;
	}
	/// The --paint view: every point one pixel, at its pixel's centre.
	void SetExactPointsForTest( bool on )
	{
		exactPoints = on;
	}
	/// A state grid of this size instead of Count's (0, 0: Count's).
	void SetGridForTest( int w, int h )
	{
		testGridW = w;
		testGridH = h;
	}
	/// Draw the state as it is: no centre, scale or tilt (--camera).
	void SetIdentityFrameForTest( bool on )
	{
		identityFrame = on;
	}
	/// The state of a slot, xyzw a point, row 0 first. Valid after a frame.
	std::vector< float > ReadStateForTest( int slot );
	bool LoadStateForTest( int slot, const std::vector< float >& xyzw );
	/// `steps` steps of a slot now, outside any frame (context current).
	bool AdvanceForTest( int slot, int steps );
	/// The Over's luma grid, as last read back.
	const std::vector< float >& MotionLumaForTest() const
	{
		return lumaNow;
	}
	const FrameState& LastFrame() const
	{
		return frameState;
	}

private:
	void UpdateClock();
	bool EnsureState( int gridWidth, int gridHeight );
	bool EnsureRaster( int width, int height );
	void SeedSlot( int slot, int preset );
	void StepSlot( int slot, int steps );
	void SlotParams( int slot, double out[ 6 ] ) const;
	double MeasureMotion( const FFGLTextureStruct* input, double dt );

	const bool isEffect;
	const std::vector< unsigned int >& hostOrder;
	int idToHost[ PT_COUNT_ALL ];
	float params[ PT_COUNT_ALL ] = {};
	std::string displayValue;

	ffglex::FFGLShader seedShader, stepShader, recountShader, pointShader, decayShader, toneShader, blurShader,
		compositeShader, lumaShader;
	ffglex::FFGLScreenQuad quad;
	GLuint emptyVao = 0;
	PassBuffer state[ 2 ][ 2 ], spare;
	int cur[ 2 ] = { 0, 0 };
	PassBuffer acc, layer, glowTmp, glow, lumaGrid;
	int gridW = 0, gridH = 0;
	int rasterW = 0, rasterH = 0;
	bool accFresh = true;

	//What each slot is running, and from which presets.
	int slotPreset[ 2 ]  = { -1, -1 };///< the preset seeded (slot 0: A's; slot 1: B's)
	double owed[ 2 ]     = { 0.0, 0.0 };
	float lastReset      = 0.0f;
	bool resetPending    = false;

	//The blended frame this slot draws with (same-system morph).
	double drawCentre[ 2 ][ 3 ] = {};
	double drawScale[ 2 ]       = { 1.0, 1.0 };
	double drawMeanSpeed[ 2 ]   = { 1.0, 1.0 };

	double orbitAngle = 0.0, orbitTotal = 0.0;

	//The host's tempo: its bars counted from the bar phase wrapping.
	bool beatSeen       = false;
	float hostBpm       = 120.0f;
	double lastBarPhase = -1.0;
	double barsCounted  = 0.0;
	double hostBarPhase = 0.0;
	double ownBeats     = 0.0;

	//The Over's motion.
	std::vector< float > lumaNow, lumaPrev;
	int motionW = 0, motionH = 0;
	bool lumaPrevValid = false;
	double motionSmoothed = 0.0;

	//Time. Resolume sends milliseconds, harnesses seconds: voted on.
	double hostTime = -1.0, lastRawTime = -1.0, lastWallTime = -1.0, wallStart = -1.0;
	double clockScale = 0.0;
	int secondsVotes = 0, millisVotes = 0;
	double now = 0.0, lastNow = -1.0;
	bool settledJump = false;

	FrameState frameState;
	int testFlags      = 0;
	int testView       = 0;
	bool exactPoints   = false;
	bool identityFrame = false;
	int testGridW = 0, testGridH = 0;
};

} // namespace lorenz
