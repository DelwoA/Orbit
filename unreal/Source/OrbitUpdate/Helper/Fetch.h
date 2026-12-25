#pragma once
// Downloads. Only over https, without cookies, without a cache and without saying anything about this Mac.
#include "OrbitCore/Update.h"

#include <functional>
#include <string>

namespace orbit::update
{
/** Where releases come from. */
struct Source
{
	std::string list = "https://api.github.com/repos/DelwoA/Orbit/releases?per_page=100";
	std::string files = "https://github.com/DelwoA/Orbit/releases/download/";    // then v0.4.0/Orbit-0.4.0-macOS-arm64.zip
};

/** A small file. False when it did not arrive whole or is larger than `most`. */
bool fetchText(const std::string& address, int64_t most, std::string& out);

enum class Fetched : uint8_t { All, Broken, DiskFull, Stopped };
/**
 * One piece of a large file, from byte `done` of the piece on, written to the same place of the open file `into`. `whole` is the size of the
 * large file: an answer about a file of another size is not used. `more` is called about twice a second and after the last byte with the bytes that
 * have arrived in this call; false stops the download.
 */
Fetched fetchPiece(const std::string& address, int64_t whole, const Piece& piece, int64_t done, int into, const std::function<bool(int64_t)>& more);
}
