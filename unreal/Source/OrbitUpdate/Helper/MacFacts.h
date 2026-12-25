#pragma once
// What macOS says about an app and about this Mac.
#include "OrbitCore/Update.h"

#include <string>
#include <vector>

namespace orbit::update
{
/**
 * The rule for every app that takes the place of this one: the same name, signed with a Developer ID of the team FMS4W53T57 (Arno & Co. LLC), and
 * checked by Apple. It is fixed here and does not come from the installed copy, so a changed copy cannot weaken it.
 */
extern const char* const OurRule;

/** The app is whole, down to the last file, and meets the rule. */
bool meets(const std::string& app, const std::string& rule);

/** A text of its Info.plist, or empty. Read anew each time: the app at this path changes. */
std::string appInfo(const std::string& app, const char* key);
/** The texts of a list there. */
std::vector<std::string> appInfoList(const std::string& app, const char* key);
inline std::string appVersion(const std::string& app) { return appInfo(app, "CFBundleShortVersionString"); }

std::string thisChip();                                      // Apple M3 Pro
std::string thisSystem();                                    // 15.2

Place placeOf(const std::string& app);

/** Somebody runs the program of this app, in this session or in another. True also when it cannot be found out. */
bool isRunning(const std::string& app);
/** Starts the app as a double click does. The number of its process, or 0. */
int startApp(const std::string& app);
bool isAlive(int process);
}
