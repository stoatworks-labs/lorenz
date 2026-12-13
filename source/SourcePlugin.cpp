#include "Lorenz.h"

/**
    The source: a strange attractor drawn as a cloud of points.

    Listed directly in the LorenzSource target, not in lorenz_core: both
    plugins share the class and not the `CFFGLPluginInfo` below, and putting
    either registration in the shared library would register both plugins
    into both bundles. The core is an OBJECT library because this registers
    itself from a file-scope constructor nothing references (CMakeLists.txt).

    `SW Lorenz` is nine characters; the FFGL name field is char[ 16 ] and not
    null-terminated. `oxbow probe` reads it back the way a host does.
*/
namespace
{
class LorenzSource : public lorenz::LorenzPlugin
{
public:
	LorenzSource() :
		LorenzPlugin( false )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< LorenzSource >,// Create method
	"LZ01",                       // Plugin unique ID of maximum length 4
	"SW Lorenz",                  // Plugin name
	2,                            // API major version number
	1,                            // API minor version number
	0,                            // Plugin major version number
	1,                            // Plugin minor version number
	FF_SOURCE,                    // Plugin type
	"Up to four million points (256k by default), each following the same chaotic system, drawn where they are: the cloud's density is the "
	"attractor's own measure. Lorenz, Aizawa, Thomas, Halvorsen, Rossler, Dadras and Chen flows, Clifford and De "
	"Jong maps.\n\n"
	"Shape A and Shape B pick two of them; Morph blends their parameters (one system) or their drawn positions "
	"(two). Speed is model time a second; the camera orbits in degrees a second. Reset blooms the cloud from a seed.",
	"Lorenz FFGL source"          // About
);

extern "C" const char* LorenzSourceBuildStamp()
{
	return "lorenz " LORENZ_VERSION " source, built " __DATE__ " " __TIME__;
}
