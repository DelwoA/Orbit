#pragma once
// Unreal's build defines ORBITCORE_API as DLLEXPORT or DLLIMPORT, which its platform header explains. The plain test build has neither.
#ifdef ORBITCORE_API
#include "HAL/Platform.h"
#else
#define ORBITCORE_API
#endif
