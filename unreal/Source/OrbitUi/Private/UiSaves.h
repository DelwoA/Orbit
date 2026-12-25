#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/VehicleTable.h"

class AOrbitVehicle;

/** One game, as it is written into a slot. Places are metres on the map. */
struct FUiSave
{
	orbit::Vec3 At;
	float Yaw = 0;                               // Unreal's, degrees
	FString Area;                                // the nearest town, to know the game by in the list
	float Hour = 16.2f;
	int32 Day = 359;
	int32 Weather = 0;
	double Played = 0;                           // seconds
	FDateTime Written = FDateTime(0);

	bool bVehicle = false, bRiding = false;      // the last vehicle, and whether the player sat in it
	orbit::vehicle::Kind Kind = orbit::vehicle::Kind::Tuktuk;
	orbit::Vec3 VehicleAt;
	float VehicleYaw = 0;                        // of the nose
	FLinearColor Colour = FLinearColor::Gray;
	bool bLights = false, bDrowned = false;
	orbit::vehicle::Damage Damage;

	bool bGoal = false, bGoalByRoad = false;
	orbit::Vec2 Goal;
	FString GoalName;
	TSet<uint32> Found;                          // see FUiAtlas::KeyOf
};

namespace OrbitSaves
{
	inline constexpr int32 Slots = 3;
	FString Path(int32 Slot);
	bool Write(const FString& Path, const FUiSave& From);
	/** Empty when there is none, when it and the one before it are both damaged, or when a newer version of Orbit wrote it. */
	TOptional<FUiSave> Read(const FString& Path);
	/** Nothing is written there. A game that cannot be read is not nothing: it may be from a newer version of Orbit. */
	bool IsFree(const FString& Path);
	/** The game in this slot, and the one kept from before it. */
	void Delete(int32 Slot);
	/** The slot that was written last, or -1. */
	int32 Newest();
	/** The vehicle of this game, standing on its wheels: the player would otherwise find it on its roof in every game that is loaded. */
	AOrbitVehicle* MakeVehicle(UWorld* World, const FUiSave& From);
}
