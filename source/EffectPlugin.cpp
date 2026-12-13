#include "Lorenz.h"

/**
    The Over: the same cloud over a clip, painted by the clip at the pixel
    each point lands on, and steered by the clip's motion. See
    SourcePlugin.cpp for why this registration lives in its own target.

    `SW Lorenz Over` is fourteen characters, inside FFGL's sixteen.
*/
namespace
{
class LorenzOver : public lorenz::LorenzPlugin
{
public:
	LorenzOver() :
		LorenzPlugin( true )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< LorenzOver >,// Create method
	"LZ02",                     // Plugin unique ID of maximum length 4
	"SW Lorenz Over",           // Plugin name
	2,                          // API major version number
	1,                          // API minor version number
	0,                          // Plugin major version number
	1,                          // Plugin minor version number
	FF_EFFECT,                  // Plugin type
	"A strange attractor as a swarm of up to four million points (256k by default) that the clip paints: each point takes the clip's colour "
	"where it lands, so the picture is seen through the moving cloud.\n\n"
	"Composite puts the swarm over the clip, reveals the clip only where the swarm is, or shows the swarm alone. "
	"The clip's motion, measured a second, pushes the Morph toward Shape B and speeds the flow. Mix 0 is the clip.",
	"Lorenz Over FFGL effect"   // About
);

extern "C" const char* LorenzOverBuildStamp()
{
	return "lorenz " LORENZ_VERSION " Over, built " __DATE__ " " __TIME__;
}
