#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/RoadNet.h"
#include "UiRules.h"

/** Where the player wants to go. */
struct FUiWay
{
	bool bOn = false;                            // there is a mark
	bool bByRoad = false;                        // and the way there is shown
	orbit::Vec2 To;
	FString Name;
	orbit::RoadNet::Route Route;
	orbit::ui::Progress Progress;                // where the player is on it
	float Off = 0;                               // seconds beside it
	orbit::Vec2 From;                            // where the player was when it was looked for

	/** What is left of it, from the player on. */
	TArray<orbit::Vec3> Ahead(orbit::Vec2 Here) const
	{
		TArray<orbit::Vec3> Out;
		if (!bOn || !bByRoad || !Route.found || Progress.at + 1 >= Route.line.size()) { return Out; }
		Out.Add({Here.x, 0, Here.y});
		Out.Append(Route.line.data() + Progress.at + 1, int32(Route.line.size() - Progress.at - 1));
		return Out;
	}
	float Left() const { return FMath::Max(Route.length - Progress.along, 0.0f); }
};
