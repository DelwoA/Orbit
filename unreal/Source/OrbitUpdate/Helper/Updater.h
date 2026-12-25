#pragma once
// The three things the helper can do. The game starts it for one of them and reads the file "status" meanwhile.
#include "Fetch.h"
#include "OrbitCore/Update.h"

#include <string>

namespace orbit::update
{
struct Job
{
	std::string app;                                       // the installed Orbit.app
	std::string folder;                                    // for everything the updater keeps: see Updater.mm
	std::string rule;                                      // for the signature: OurRule, but for the tests
	Source source;
	bool again = false;                                    // the player asked: a version that did not start before may be offered once more
	int game = 0;                                          // the process that asked. When it ends, looking and downloading end too
	int patience = 60;                                     // seconds for the game to end after Quit
};

/** Is there a newer version for this Mac? The status is then Current, Found, Ready (it is here already) or Failed. */
Exit look(const Job& job);
/** Downloads it, checks it and lays it ready. The status is Loading and then Ready or Failed. */
Exit get(const Job& job);
/**
 * Lays the new app beside the old one, says Quit, waits until the game has ended, exchanges the two and starts the new one. When that ends before it
 * has written its version into the file "started", the old one comes back.
 */
Exit install(const Job& job);
}
