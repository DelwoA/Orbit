#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/Chunk.h"
#include "OrbitCore/Math.h"

/** The map files, and the only place where the axes and units of the map become those of Unreal. */
namespace OrbitMap
{
	inline constexpr double SquareCm = 25600.0;

	/** Metres, x east, y up, z south to Unreal's centimetres, x east, y south, z up. */
	FORCEINLINE FVector ToUnreal(const orbit::Vec3& P) { return FVector(P.x * 100.0, P.z * 100.0, P.y * 100.0); }
	FORCEINLINE FVector DirToUnreal(const orbit::Vec3& D) { return FVector(D.x, D.z, D.y); }
	FORCEINLINE orbit::Vec3 FromUnreal(const FVector& P) { return {float(P.X * 0.01), float(P.Z * 0.01), float(P.Y * 0.01)}; }

	FORCEINLINE FIntPoint SquareOf(const FVector& P) { return FIntPoint(FMath::FloorToInt32(P.X / SquareCm), FMath::FloorToInt32(P.Y / SquareCm)); }

	/** Squares of the map: from Min to Max, Max not included. */
	struct FBounds { FIntPoint Min{-20, -12}, Max{20, 12}; };
	FORCEINLINE bool Inside(const FBounds& B, FIntPoint S) { return S.X >= B.Min.X && S.X < B.Max.X && S.Y >= B.Min.Y && S.Y < B.Max.Y; }

	/** Metres from the wall that keeps the player in to the edge of the map. The streets, the traffic and the people go on in this strip, so that nobody sees the end. */
	inline constexpr double Strip = 100;
	/** The map in metres, x to the east and y to the south, and the part of it where the player can go. */
	FORCEINLINE FBox2D Metres(const FBounds& B) { return FBox2D(FVector2D(B.Min) * SquareCm * 0.01, FVector2D(B.Max) * SquareCm * 0.01); }
	FORCEINLINE FBox2D Open(const FBounds& B) { return Metres(B).ExpandBy(-Strip); }

	ORBIT_API FString Folder();

	/** Reads one file of the map. Safe on any thread. */
	ORBIT_API bool Read(const FString& Name, orbit::Arrays& Out);
	ORBIT_API FString SquareFile(FIntPoint Square);
}

/** What world.json says: places to go to, businesses and road names. */
struct FOrbitPlace
{
	FString Name, Kind;
	FVector At = FVector::ZeroVector;            // z is only set for the places you can travel to
	float Yaw = 0;                               // degrees
};

struct FOrbitWorldInfo
{
	OrbitMap::FBounds Bounds;
	TArray<FOrbitPlace> Landmarks;
	TArray<FOrbitPlace> Places;
	TArray<FString> Roads;
	FVector ClockTower = FVector::ZeroVector;

	ORBIT_API bool Load();
};
