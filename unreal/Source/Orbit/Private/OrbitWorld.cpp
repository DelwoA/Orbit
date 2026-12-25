#include "OrbitWorld.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LandscapeComponent.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CoreDelegates.h"
#include "OrbitLog.h"
#include "OrbitParts.h"
#include "OrbitSigns.h"
#include "OrbitSky.h"
#include "Tasks/Task.h"

#include <sys/sysctl.h>

static TAutoConsoleVariable<int32> CVarNearRings(TEXT("orbit.NearRings"), 1, TEXT("Squares of 256 m round the camera with full detail"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarFarRings(TEXT("orbit.FarRings"), 6, TEXT("Squares of 256 m round the camera with walls, roofs and trees"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarMiddleMetres(TEXT("orbit.MiddleMetres"), 250, TEXT("How far middle sized parts are drawn"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarTreeMetres(TEXT("orbit.TreeMetres"), 90, TEXT("How far trees are drawn with each leaf; from there on Nanite would thin them out"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarNearMetres(TEXT("orbit.NearMetres"), 70, TEXT("How far small parts are drawn"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarBudget(TEXT("orbit.StreamMs"), 1.5f, TEXT("Milliseconds of each frame for showing new squares"), ECVF_Scalability);

namespace
{
constexpr int32 LandQuads = 126;                                // landscape quads on each side of a square, see pipeline/unreal/land.py
constexpr int32 MostTasks = 4;                                  // squares made at the same time
}

AOrbitWorld::AOrbitWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

AOrbitWorld* AOrbitWorld::Get(const UWorld* World)
{
	if (!World) { return nullptr; }
	TActorIterator<AOrbitWorld> It(World);
	return It ? *It : nullptr;
}

void AOrbitWorld::BeginPlay()
{
	Super::BeginPlay();
	WorldInfo.Load();
	OrbitMap::Read(TEXT("far.bin"), Far);
	WaterMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Land/M_Water.M_Water"));
	PaintMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Land/M_RoadPaint.M_RoadPaint"));
	// All models now, so that none is read from the disk while the player moves.
	for (int32 Page = 0; Page < FOrbitSigns::Get().Pages(); ++Page) { MeshOf(orbit::PartSet::Signs, uint16(Page)); }
	for (const orbit::PartSet Set : {orbit::PartSet::Kit, orbit::PartSet::Street, orbit::PartSet::Trees, orbit::PartSet::Inside})
	{
		for (int32 Id = 0; Id < OrbitParts::Names(Set).Num(); ++Id)
		{
			MeshOf(Set, uint16(Id));
			PanesOf(Set, uint16(Id));
		}
	}
	for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
	{
		for (ULandscapeComponent* C : It->LandscapeComponents)
		{
			if (C) { Land.Add(WorldInfo.Bounds.Min + FIntPoint(C->SectionBaseX / LandQuads, C->SectionBaseY / LandQuads), C); }
		}
	}
	UE_LOG(LogOrbit, Log, TEXT("%d squares of land, %d places"), Land.Num(), WorldInfo.Places.Num());
}

void AOrbitWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	for (TPair<FIntPoint, FSlot>& S : Slots) { S.Value.Task.Wait(); }
	Slots.Empty();
	Super::EndPlay(Reason);
}

FVector AOrbitWorld::Eye() const
{
	const APlayerController* P = GetWorld()->GetFirstPlayerController();
	return P && P->PlayerCameraManager ? P->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
}

int32 AOrbitWorld::Rings(FIntPoint Square, const FVector& From) const
{
	const FIntPoint D = Square - OrbitMap::SquareOf(From);
	return FMath::Max(FMath::Abs(D.X), FMath::Abs(D.Y));
}

void AOrbitWorld::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Choose(Eye());
	Advance(CVarBudget.GetValueOnGameThread() * 0.001);
	Economise(DeltaSeconds);
	if (const AOrbitSky* Sky = AOrbitSky::Get(GetWorld()))
	{
		// The camera hangs behind the player, so it can still be in the street when the player is in a shop.
		const APlayerController* P = GetWorld()->GetFirstPlayerController();
		const FVector Player = P && P->GetPawn() ? P->GetPawn()->GetActorLocation() : Eye();
		// Half the shops of the town open at the same minute. One square in a frame, or that frame takes a fifth of a second; the others follow at once.
		bool bGatesMade = false;
		for (const TPair<FIntPoint, FSlot>& S : Slots)
		{
			AOrbitSquare* Square = S.Value.Shown.Get();
			if (!Square) { continue; }
			Square->SetClock(Sky->Hour);
			bGatesMade |= Square->SetGates(Sky->Day, Sky->Hour, Player, bGatesMade);
		}
	}
}

void AOrbitWorld::Economise(float DeltaSeconds)
{
	SinceMemory += DeltaSeconds;
	if (SinceMemory < 1) { return; }
	// Unreal knows only what macOS has told it since the start, so a Mac that was short before would count as calm. 1 is calm, 2 a warning, 4 critical.
	int Level = 1;
	size_t Size = sizeof(Level);
	sysctlbyname("kern.memorystatus_vm_pressure_level", &Level, &Size, nullptr, 0);
	const orbit::MemoryState State = Level >= 4 ? orbit::MemoryState::Critical : Level >= 2 ? orbit::MemoryState::Short : orbit::MemoryState::Calm;
	const bool bChanged = Thrift.step(SinceMemory, State);
	SinceMemory = 0;
	IConsoleVariable* Pool = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize"));
	const IConsoleVariable* Preset = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.TextureQuality"));
	if (!Pool || !Preset || (!bChanged && Thrift.share() == 1)) { return; }
	if (Pool->GetInt() != PoolGiven || Preset->GetInt() != PoolLevel) { PoolWanted = Pool->GetInt(); }       // the player chose another preset
	PoolLevel = Preset->GetInt();
	PoolGiven = FMath::RoundToInt32(PoolWanted * Thrift.share());
	// With the rank it has already, so that the next change of the preset still counts.
	if (Pool->GetInt() != PoolGiven) { Pool->Set(PoolGiven, EConsoleVariableFlags(Pool->GetFlags() & ECVF_SetByMask)); }
	if (!bChanged) { return; }
	UE_LOG(LogOrbit, Display, TEXT("The Mac is %s: %d of %d MB for textures"), State == orbit::MemoryState::Calm ? TEXT("calm") : State == orbit::MemoryState::Short ? TEXT("short of memory") : TEXT("out of memory"), PoolGiven, PoolWanted);
	if (State == orbit::MemoryState::Critical) { FCoreDelegates::GetMemoryTrimDelegate().Broadcast(); }
}

FIntPoint AOrbitWorld::WantedRings() const
{
	const int32 NearRings = CVarNearRings.GetValueOnGameThread();
	return {NearRings, FMath::Max(NearRings, CVarFarRings.GetValueOnGameThread())};
}

FVector3f AOrbitWorld::Distances() const
{
	return {DrawDistance(orbit::Range::Near), DrawDistance(orbit::Range::Middle), TreeDistance()};
}

void AOrbitWorld::Choose(const FVector& From)
{
	const FIntPoint Middle = OrbitMap::SquareOf(From), WantRings = WantedRings();
	const FVector3f Drawn = Distances();
	const int32 NearRings = WantRings.X, FarRings = WantRings.Y;
	// Squares go one ring later than they come, so that walking along a border does not load and drop them again and again.
	TArray<FIntPoint> Gone;
	int32 Making = 0;
	for (TPair<FIntPoint, FSlot>& S : Slots)
	{
		if (Rings(S.Key, From) > FarRings + 1 && S.Value.Stage != EStage::Making) { Gone.Add(S.Key); }
		Making += S.Value.Stage == EStage::Making;
	}
	for (const FIntPoint& At : Gone)
	{
		Drop(At, Slots[At]);
		Slots.Remove(At);
	}
	if (Middle == LastSquare && WantRings == LastRings && Drawn == LastDistances && Making == 0 && Gone.IsEmpty()) { return; }

	TArray<FIntPoint> Wanted;
	for (int32 Y = -FarRings; Y <= FarRings; ++Y)
	{
		for (int32 X = -FarRings; X <= FarRings; ++X)
		{
			const FIntPoint At = Middle + FIntPoint(X, Y);
			if (!OrbitMap::Inside(WorldInfo.Bounds, At)) { continue; }
			const int32 Away = FMath::Max(FMath::Abs(X), FMath::Abs(Y));
			const FSlot* Has = Slots.Find(At);
			const bool bWantNear = Away <= NearRings;
			const bool bKeepNear = Has && Has->bNear && Away <= NearRings + 1;
			if (!Has || (Has->Stage == EStage::Shown && (Has->bNear != (bWantNear || bKeepNear) || Has->Drawn != Drawn))) { Wanted.Add(At); }
		}
	}
	const FVector2D Here(From.X / OrbitMap::SquareCm - 0.5, From.Y / OrbitMap::SquareCm - 0.5);
	Wanted.Sort([&Here](const FIntPoint& A, const FIntPoint& B) { return FVector2D::DistSquared(FVector2D(A), Here) < FVector2D::DistSquared(FVector2D(B), Here); });
	for (const FIntPoint& At : Wanted)
	{
		if (Making >= MostTasks) { return; }                    // the rest follows in a later frame
		FSlot& S = Slots.FindOrAdd(At);
		S.Stage = EStage::Making;
		S.bNear = FMath::Max(FMath::Abs(At.X - Middle.X), FMath::Abs(At.Y - Middle.Y)) <= NearRings;
		S.Drawn = Drawn;
		S.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [At, bNear = S.bNear] { return FOrbitSquareData::Make(At, bNear); }, UE::Tasks::ETaskPriority::BackgroundNormal);
		++Making;
	}
	LastSquare = Middle;
	LastRings = WantRings;
	LastDistances = Drawn;
}

void AOrbitWorld::Advance(double Budget)
{
	const double Until = FPlatformTime::Seconds() + Budget;
	const FVector From = Eye();
	TArray<FIntPoint> Order;
	for (const TPair<FIntPoint, FSlot>& S : Slots) { if (S.Value.Stage != EStage::Shown) { Order.Add(S.Key); } }
	Order.Sort([this, &From](const FIntPoint& A, const FIntPoint& B) { return Rings(A, From) < Rings(B, From); });
	for (const FIntPoint& At : Order)
	{
		FSlot& S = Slots[At];
		if (S.Stage == EStage::Making)
		{
			if (!S.Task.IsCompleted()) { continue; }
			const TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> Data = S.Task.GetResult();
			FActorSpawnParameters How;
			How.ObjectFlags |= RF_Transient;
			AOrbitSquare* Actor = GetWorld()->SpawnActor<AOrbitSquare>(FVector(At.X * OrbitMap::SquareCm, At.Y * OrbitMap::SquareCm, 0), FRotator::ZeroRotator, How);
			Actor->Take(Data, *this);
			S.Coming = Actor;
			S.Stage = EStage::Showing;
		}
		if (S.Coming.IsValid() && S.Coming->Advance(Until))
		{
			DressLand(At, S.Coming.Get());
			if (AOrbitSquare* Old = S.Shown.Get()) { Old->Destroy(); }
			S.Shown = S.Coming;
			S.Coming.Reset();
			S.Stage = EStage::Shown;
		}
		if (FPlatformTime::Seconds() > Until) { return; }
	}
}

void AOrbitWorld::Drop(FIntPoint Square, FSlot& Slot)
{
	DressLand(Square, nullptr);
	if (AOrbitSquare* A = Slot.Coming.Get()) { A->Destroy(); }
	if (AOrbitSquare* A = Slot.Shown.Get()) { A->Destroy(); }
}

void AOrbitWorld::DressLand(FIntPoint Square, const AOrbitSquare* Actor)
{
	const TWeakObjectPtr<ULandscapeComponent>* Found = Land.Find(Square);
	ULandscapeComponent* C = Found ? Found->Get() : nullptr;
	if (!C) { return; }
	const bool bNear = Actor && Actor->ControlTexture;
	for (UMaterialInstanceDynamic* M : C->MaterialInstancesDynamic)
	{
		if (M)
		{
			// Or the land would keep the textures of every square that was ever near.
			if (!bNear) { M->ClearParameterValues(); }
			else
			{
				M->SetTextureParameterValue(TEXT("Control"), Actor->ControlTexture);
				M->SetTextureParameterValue(TEXT("Soil"), Actor->SoilTexture);
			}
			M->SetVectorParameterValue(TEXT("Square"), FLinearColor(Square.X * 256.0f, Square.Y * 256.0f, bNear ? 1.0f : 0.0f, 0));
		}
	}
}

void AOrbitWorld::LoadNow(const FVector& Around)
{
	const double Start = FPlatformTime::Seconds();
	do
	{
		Choose(Around);
		for (TPair<FIntPoint, FSlot>& S : Slots) { if (S.Value.Stage == EStage::Making) { S.Value.Task.Wait(); break; } }
		Advance(10.0);
	} while (!IsSettled() || LastSquare != OrbitMap::SquareOf(Around));
	UE_LOG(LogOrbit, Log, TEXT("Loaded %d squares in %.2f s"), Slots.Num(), FPlatformTime::Seconds() - Start);
}

bool AOrbitWorld::IsSettled() const
{
	const int32 Rings = WantedRings().Y;
	for (int32 Y = -Rings; Y <= Rings; ++Y)
	{
		for (int32 X = -Rings; X <= Rings; ++X)
		{
			const FIntPoint At = LastSquare + FIntPoint(X, Y);
			const FSlot* S = Slots.Find(At);
			if (OrbitMap::Inside(WorldInfo.Bounds, At) && (!S || S->Stage != EStage::Shown)) { return false; }
		}
	}
	return LastSquare.X != MAX_int32;
}

static FString PathOf(orbit::PartSet Set, uint16 Id)
{
	const TConstArrayView<const char*> Names = OrbitParts::Names(Set);
	const FString Name = Set == orbit::PartSet::Signs ? FString::Printf(TEXT("Page%03d"), Id) : Id == OrbitParts::Line ? TEXT("Line") : Names.IsValidIndex(Id) ? FString(ANSI_TO_TCHAR(Names[Id])) : FString();
	return Name.IsEmpty() ? Name : FString::Printf(TEXT("/Game/%s/%s"), OrbitParts::Folder(Set), *Name);
}

UStaticMesh* AOrbitWorld::MeshOf(orbit::PartSet Set, uint16 Id)
{
	const uint32 Key = uint32(Set) << 16 | Id;
	if (const TObjectPtr<UStaticMesh>* Found = PartMeshes.Find(Key)) { return *Found; }
	const FString Path = PathOf(Set, Id);
	UStaticMesh* Mesh = Path.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Path);
	if (!Mesh) { UE_LOG(LogOrbit, Warning, TEXT("There is no model %s %d %s"), OrbitParts::Folder(Set), Id, *Path); }
	PartMeshes.Add(Key, Mesh);
	return Mesh;
}

UStaticMesh* AOrbitWorld::PanesOf(orbit::PartSet Set, uint16 Id)
{
	if (Set == orbit::PartSet::Trees || Set == orbit::PartSet::Signs) { return nullptr; }
	const uint32 Key = uint32(Set) << 16 | Id;
	if (const TObjectPtr<UStaticMesh>* Found = PaneMeshes.Find(Key)) { return *Found; }
	const FString Path = PathOf(Set, Id) + TEXT("_Panes");
	UStaticMesh* Mesh = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *Path) : nullptr;
	PaneMeshes.Add(Key, Mesh);
	return Mesh;
}

float AOrbitWorld::DrawDistance(orbit::Range Range) const
{
	return Range == orbit::Range::Middle ? CVarMiddleMetres.GetValueOnGameThread() * 100
		: Range == orbit::Range::Near ? CVarNearMetres.GetValueOnGameThread() * 100 : 0;
}

float AOrbitWorld::TreeDistance() const { return CVarTreeMetres.GetValueOnGameThread() * 100; }

double AOrbitWorld::GroundHeight(double X, double Y) const
{
	const FIntPoint At = OrbitMap::SquareOf(FVector(X, Y, 0));
	if (const FSlot* S = Slots.Find(At); S && S->Shown.IsValid() && S->Shown->GetData())
	{
		const orbit::HeightField H{S->Shown->GetData()->Arrays.floats("height")};
		return 100.0 * H.at(float(X * 0.01 - At.X * 256.0), float(Y * 0.01 - At.Y * 256.0));
	}
	// far.bin has one height for every 16 m.
	const std::span<const float> H = Far.floats("height");
	const FIntPoint Size = (WorldInfo.Bounds.Max - WorldInfo.Bounds.Min) * 16 + FIntPoint(1, 1);
	if (H.size() != size_t(Size.X) * size_t(Size.Y)) { return 0; }
	const double U = FMath::Clamp((X * 0.01 - WorldInfo.Bounds.Min.X * 256.0) / 16, 0.0, Size.X - 1.001);
	const double V = FMath::Clamp((Y * 0.01 - WorldInfo.Bounds.Min.Y * 256.0) / 16, 0.0, Size.Y - 1.001);
	const int32 I = int32(U), J = int32(V);
	const auto Get = [&](int32 A, int32 B) { return double(H[size_t(B) * size_t(Size.X) + size_t(A)]); };
	return 100.0 * FMath::Lerp(FMath::Lerp(Get(I, J), Get(I + 1, J), U - I), FMath::Lerp(Get(I, J + 1), Get(I + 1, J + 1), U - I), V - J);
}

FOrbitGroundFacts AOrbitWorld::GroundFacts(double X, double Y) const
{
	FOrbitGroundFacts G;
	const FIntPoint At = OrbitMap::SquareOf(FVector(X, Y, 0));
	const FSlot* S = Slots.Find(At);
	const FOrbitSquareData* Data = S && S->Shown.IsValid() ? S->Shown->GetData() : nullptr;
	if (!Data) { return G; }
	const double U = X * 0.01 - At.X * 256.0, V = Y * 0.01 - At.Y * 256.0;
	const std::span<const uint8_t> Control = Data->Arrays.bytes("ctrl"), Soil = Data->Arrays.bytes("soil");
	const std::span<const float> Water = Data->Arrays.floats("water");
	const int32 I = FMath::Clamp(int32(U * 2), 0, 511), J = FMath::Clamp(int32(V * 2), 0, 511);
	const int32 K = FMath::Clamp(int32(U / 4), 0, 63), L = FMath::Clamp(int32(V / 4), 0, 63);
	const AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	G.Wet = Sky ? Sky->Wet() : 0;
	if (Control.size() == 512 * 512 * 3)
	{
		// The same numbers as in Shaders/Ground.ush.
		const uint8_t* C = &Control[size_t(J * 512 + I) * 3];
		using orbit::vehicle::Surface;
		const uint8_t* Q = Soil.size() == 64 * 64 * 3 ? &Soil[size_t(L * 64 + K) * 3] : nullptr;
		G.Surface = C[0] >= 128 ? (C[1] > 150 ? Surface::Gravel : C[1] > 50 ? Surface::Concrete : Surface::Asphalt)
			: C[2] >= 128 ? Surface::Concrete : Q && Q[1] > 128 ? Surface::Mud : Q && Q[2] > 128 ? Surface::Laterite : Surface::Grass;
	}
	if (Water.size() == 65 * 65)
	{
		const float H = FMath::Max(FMath::Max(Water[L * 65 + K], Water[L * 65 + K + 1]), FMath::Max(Water[(L + 1) * 65 + K], Water[(L + 1) * 65 + K + 1]));
		if (H > -900) { G.WaterLevel = H; }
	}
	return G;
}

TSharedPtr<const FOrbitSquareData, ESPMode::ThreadSafe> AOrbitWorld::SquareData(FIntPoint Square) const
{
	const FSlot* S = Slots.Find(Square);
	return S && S->Shown.IsValid() ? S->Shown->ShareData() : nullptr;
}

bool AOrbitWorld::IsRoomOpen(FIntPoint Square, int32 Room) const
{
	const FSlot* Slot = Slots.Find(Square);
	const AOrbitSquare* Shown = Slot ? Slot->Shown.Get() : nullptr;
	return Shown && Shown->IsRoomOpen(Room);
}

void AOrbitWorld::ForEachSquare(TFunctionRef<void(const FOrbitSquareData&)> Do) const
{
	for (const TPair<FIntPoint, FSlot>& S : Slots)
	{
		if (const AOrbitSquare* Square = S.Value.Shown.Get(); Square && Square->GetData()) { Do(*Square->GetData()); }
	}
}
