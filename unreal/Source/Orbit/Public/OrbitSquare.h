#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/Building.h"
#include "OrbitCore/Chunk.h"
#include "OrbitCore/Inside.h"
#include "OrbitCore/Parts.h"
#include "OrbitCore/Street.h"
#include "OrbitMeshes.h"

#include "OrbitSquare.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

/** All instances of one model in one square that are drawn up to the same distance. */
struct FOrbitBatch
{
	TArray<FTransform> Places;
	TArray<float> Data;                          // OrbitSquare::DataFloats for each instance: colour, wear, seed, extra
};

struct FOrbitPartKey
{
	orbit::PartSet Set = orbit::PartSet::Kit;
	orbit::Range Range = orbit::Range::Far;
	uint16 Id = 0;
	bool operator==(const FOrbitPartKey&) const = default;
	friend uint32 GetTypeHash(const FOrbitPartKey& K) { return uint32(K.Id) | uint32(K.Set) << 16 | uint32(K.Range) << 24; }
};

/** Everything a square needs, made on a worker thread from its file. */
struct FOrbitSquareData
{
	FIntPoint At{0, 0};
	bool bNear = false;                          // full detail, or only what can be seen from far away
	bool bOk = false;
	orbit::Arrays Arrays;
	TArray64<uint8> Control;                     // 512 x 512 and smaller copies, four bytes each: road edge, surface, yard edge, unused
	TArray64<uint8> Soil;                        // 64 x 64, four bytes each: tree cover, paddy, bare soil, unused
	FOrbitSheet Water, Paint;
	TMap<FOrbitPartKey, FOrbitBatch> Batches;
	std::vector<orbit::Solid> Solids;
	TArray<orbit::Solid> Pieces[16];             // the same boxes, sorted by the piece of 64 m where their middle lies
	std::vector<orbit::StreetLight> Lights;      // lamps that shine at night
	std::vector<orbit::Dial> Dials;              // clock faces that need hands
	orbit::BuildingInfo Buildings;               // shops, rooms, doors and lit windows; `sign` counts the signs of this square
	orbit::InsideInfo Inside;                    // where people stand and sit in the shops
	double Seconds = 0;                          // how long it took to make

	/** Reads and builds. Runs on a worker thread. */
	static TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> Make(FIntPoint At, bool bNear);
};

namespace OrbitSquare
{
	inline constexpr int32 ControlSize = 512, ControlMips = 5, SoilSize = 64;
	inline constexpr int32 DataFloats = 6;
	inline constexpr int32 PiecesAcross = 4;                    // solids are cut into pieces of 64 m
}

/** One square of 256 m, as it stands in the world. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitSquare : public AActor
{
	GENERATED_BODY()

public:
	AOrbitSquare();

	/** Starts to show the data. Call Advance until it returns true: it does a little at a time, so that no frame takes long. */
	void Take(TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> NewData, class AOrbitWorld& World);
	bool Advance(double UntilSeconds);

	const FOrbitSquareData* GetData() const { return Data.Get(); }
	/** For work on other threads, which may still run when the square is gone. */
	TSharedPtr<const FOrbitSquareData, ESPMode::ThreadSafe> ShareData() const { return Data; }

	/** Turns the hands of the clocks that stand here. */
	void SetClock(float Hour);
	/** Opens and shuts the shops. Where the player stands near, nothing changes, so nobody is locked in or sees a shutter jump; only a jump in time changes those too.
	 *  Says whether shops changed because time went by. Such a change can wait for the next frame (`bMayWait`), unlike those of a new square or after a jump. */
	bool SetGates(int32 Day, float Hour, const FVector& Player, bool bMayWait);
	/** Whether a way into this room of Data->Buildings stands open now. */
	bool IsRoomOpen(int32 Room) const;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> ControlTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SoilTexture;

private:
	void ShowSheet(const FOrbitSheet& Sheet, UMaterialInterface* Material, const TCHAR* Name);
	/** Adds what it makes to `Made`, if there is one. */
	void ShowBatch(const FOrbitPartKey& Key, const FOrbitBatch& Batch, TArray<TObjectPtr<UPrimitiveComponent>>* Made = nullptr);
	UInstancedStaticMeshComponent* AddModel(UStaticMesh* Mesh, const FOrbitBatch& Batch, float Limit, TFunctionRef<void(UInstancedStaticMeshComponent&)> Setup);
	/** The boxes to bump into of one piece of 64 m. Pieces are numbered row by row. */
	void ShowSolids(int32 Piece);
	UPrimitiveComponent* AddSolids(TConstArrayView<orbit::Solid> Boxes);

	void ShowDials();
	bool IsGateShut(int32 Gate, int32 Day, float Hour, const orbit::Vec3& Player, bool bJump) const;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Hands;      // hour and minute for each dial
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> GateParts;        // open fronts, shutters, and the boxes of those
	TBitArray<> Shut;                            // for each gate of Data->Buildings
	double GatesAt = -1;                         // when they were last looked at, in hours of the year
	TWeakObjectPtr<class AOrbitWorld> Owner_;
	TSharedPtr<FOrbitSquareData, ESPMode::ThreadSafe> Data;
	TArray<FOrbitPartKey> Waiting;
	int32 Step = 0;
};
