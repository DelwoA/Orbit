#pragma once
// Takes the app out of the zip of a release. Written here, and not left to a program of macOS, so that exactly the files are written that the
// list of the zip and the table of the release agree about, and nothing else.
#include "OrbitCore/Update.h"

#include <functional>
#include <string>
#include <vector>

namespace orbit::update
{
struct Unpack
{
	std::string zip;                                       // may have holes where the files of `held` are
	std::string installed;                                 // Orbit.app, from which those are copied
	std::string into;                                      // a new folder, which then has Orbit.app in it
	const Table& table;
	const std::vector<bool>& held;
	std::function<bool(int)> more;                         // called with the percent that is done; false stops it
};

/** None when everything is there and has the SHA-256 of the table. NoRoom, Damaged, BadRelease, or Stopped when `more` said so. */
Why unpack(const Unpack& job);
}
