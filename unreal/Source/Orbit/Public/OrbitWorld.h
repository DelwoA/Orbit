#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/Thrift.h"
#include "OrbitCore/VehicleTyre.h"
#include "OrbitMap.h"
#include "OrbitSquare.h"
#include "Tasks/Task.h"

#include "OrbitWorld.generated.h"

class ALandscape;
class ULandscapeComponent;
class UMaterialInterface;

/** What the ground is like at one place, for tyres and feet. */
struct FOrbitGroundFacts
{
	orbit::vehicle::Surface Surface = orbit::vehicle::Surface::Grass;
	float Wet = 0;                               // 0 dry, 1 wet all over
	float WaterLevel = -1000;                    // height of the water above the sea in metres, far below everything where there is none
};

/** The world round the player: decides which squares are loaded, makes them on worker threads and shows them bit by bit. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitWorld : public AActor
{
	GENERATED_BODY()

public:
	AOrbitWorld();
	static AOrbitWorld* Get(const UWorld* World);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Loads everything round a place before it returns. For the start of the game and for travelling. */
	void LoadNow(const FVector& Around);

	/** True when every square round the camera is shown. */
	bool IsSettled() const;

	/** The model for a part, or null when there is none (a warning is written once). */
	UStaticMesh* MeshOf(orbit::PartSet Set, uint16 Id);
	/** The glass of a part, which is a model of its own, or null for the many that have none. */
	UStaticMesh* PanesOf(orbit::PartSet Set, uint16 Id);
	float DrawDistance(orbit::Range Range) const;                // centimetres; 0 is no limit
	float TreeDistance() const;                                  // centimetres; from there on the light version of a tree stands in its place

	/** Unreal height (cm) of the ground at a place, or of the coarse map where no square is loaded. */
	double GroundHeight(double X, double Y) const;

	/** What lies on the land there. Only what is loaded in full detail is known; elsewhere it is dry grass. */
	FOrbitGroundFacts GroundFacts(double X, double Y) const;

	/** What is known about a square that is shown, or null. */
	TSharedPtr<const FOrbitSquareData, ESPMode::ThreadSafe> SquareData(FIntPoint Square) const;

	/** Whether one can walk into a room of a square that is shown, numbered as in its data. */
	bool IsRoomOpen(FIntPoint Square, int32 Room) const;

	/** All squares that are shown now. */
	void ForEachSquare(TFunctionRef<void(const FOrbitSquareData&)> Do) const;

	const FOrbitWorldInfo& Info() const { return WorldInfo; }

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PaintMaterial;

private:
	enum class EStage : uint8 { Making, Showing, Shown };
	struct FSlot
	{
		EStage Stage = EStage::Making;
		bool bNear = false;
		FVector3f Drawn = FVector3f::ZeroVector;                 // Distances() when it was made: its models keep them
		UE::Tasks::TTask<TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe>> Task;
		TWeakObjectPtr<AOrbitSquare> Coming, Shown;
	};

	FVector Eye() const;
	int32 Rings(FIntPoint Square, const FVector& From) const;    // squares between the camera and this one
	void Choose(const FVector& From);
	void Advance(double Budget);
	void Drop(FIntPoint Square, FSlot& Slot);
	void DressLand(FIntPoint Square, const AOrbitSquare* Actor);
	FIntPoint WantedRings() const;                               // near and far, as the options are now
	FVector3f Distances() const;

	FOrbitWorldInfo WorldInfo;
	orbit::Arrays Far;
	TMap<FIntPoint, FSlot> Slots;
	UPROPERTY(Transient) TMap<uint32, TObjectPtr<UStaticMesh>> PartMeshes;
	UPROPERTY(Transient) TMap<uint32, TObjectPtr<UStaticMesh>> PaneMeshes;
	TMap<FIntPoint, TWeakObjectPtr<ULandscapeComponent>> Land;
	// What the last complete pass of Choose was for. It has nothing to do as long as this is the same.
	FIntPoint LastSquare{MAX_int32, 0}, LastRings{0, 0};
	FVector3f LastDistances = FVector3f::ZeroVector;

	/** Keeps the textures small while the Mac is short of memory. */
	void Economise(float DeltaSeconds);
	orbit::Thrift Thrift;
	float SinceMemory = 0;                                       // seconds since the last look at it
	int32 PoolWanted = 0, PoolGiven = 0, PoolLevel = -1;         // MB for textures: by the graphics preset, and now; and that preset
};
