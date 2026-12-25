#include "OrbitPeople.h"

#include "Animation/AnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitPeopleFloor.h"
#include "OrbitPersonAnim.h"
#include "OrbitPersonClips.h"
#include "OrbitPlayer.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "OrbitSigns.h"
#include "OrbitSquare.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/UObjectIterator.h"

#if PLATFORM_MAC
#include <libproc.h>
#include <time.h>
#include <unistd.h>
#endif

using orbit::Act;
using orbit::CrowdPerson;

static TAutoConsoleVariable<int32> CVarPeople(TEXT("orbit.People"), 80, TEXT("People on foot at the busiest hour at a busy place"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarReach(TEXT("orbit.PeopleMetres"), 100, TEXT("How far from the camera there are people"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarFeet(TEXT("orbit.PeopleFeet"), 0, TEXT("1: looks every second whether somebody is sunk in the floor, and writes it to the log"));
static TAutoConsoleVariable<int32> CVarRiders(TEXT("orbit.Riders"), 60, TEXT("People that are drawn in vehicles"), ECVF_Scalability);

namespace
{
constexpr int32 SquaresInOneFrame = 1;           // the rules look at every wall and shop of a new one
constexpr double ShadowCm = 4500, NearCm = 1800, FloorCm = 6000, RidersCm = 7000;
constexpr int32 MostDown = 8;                    // ragdolls that move at the same time
constexpr int32 AtHand = 2;                      // bodies of each kind that wait for somebody

float YawOf(float Heading) { return FMath::RadiansToDegrees(Heading) - 90; }                    // the bodies face +y

/** People whom the rules do not know: those in shops, and those of a row. */
constexpr uint32 ShopIds = 0x40000000u, RowIds = 0x80000000u;
bool IsOfRules(uint32 Id) { return Id < ShopIds; }

/** Writes down which step took long, with the time the processor really worked on it: the rest was waiting for something, or for other programs. */
struct FSteps
{
	explicit FSteps(const FString& InWhat) : What(InWhat) {}
	~FSteps() { if (!Text.IsEmpty()) { UE_LOG(LogOrbit, Display, TEXT("People: slow steps, %s:%s"), *What, *Text); } }
	void Done(const TCHAR* Name)
	{
		const double Now = FPlatformTime::Seconds(), Work = Cpu();
		if (Now - Last > 0.003) { Text += FString::Printf(TEXT(" %s %.1f ms (%.1f worked),"), Name, (Now - Last) * 1000, (Work - Worked) * 1000); }
		Last = Now;
		Worked = Work;
	}
	static double Cpu()
	{
#if PLATFORM_MAC
		return double(clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID)) * 1e-9;
#else
		return 0;
#endif
	}
	FString What, Text;
	double Last = FPlatformTime::Seconds(), Worked = Cpu();
};

/** What the whole game waited for: pages that had to come back from the disk, and seconds in which its threads were ready but no processor was free. */
struct FWaits
{
	uint64 Pages = 0;
	double Queued = 0;
	static FWaits Now()
	{
		FWaits Out;
#if PLATFORM_MAC
		rusage_info_v4 Info;
		if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&Info)) == 0)
		{
			Out.Pages = Info.ri_pageins;
			Out.Queued = FPlatformTime::ToSeconds64(Info.ri_runnable_time);
		}
#endif
		return Out;
	}
};

/** Seconds the game thread spent here, for the log. */
struct FSpent { double Sum = 0, Worst = 0; int32 Frames = 0; };
}

AOrbitPeople::AOrbitPeople()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

AOrbitPeople* AOrbitPeople::Get(const UWorld* World)
{
	if (!World) { return nullptr; }
	TActorIterator<AOrbitPeople> It(World);
	return It ? *It : nullptr;
}

void AOrbitPeople::BeginPlay()
{
	Super::BeginPlay();
	if (UOrbitFights* All = UOrbitFights::Get(this)) { All->Join(this, this); }
	OrbitPersonLook::Loaded();
}

void AOrbitPeople::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UOrbitFights* All = UOrbitFights::Get(this)) { All->Leave(this); }
	Super::EndPlay(Reason);
}

FVector AOrbitPeople::Eye() const { return Traffic ? OrbitMap::ToUnreal(Traffic->Scene().eye) : FVector::ZeroVector; }

namespace
{
orbit::Vec3 CornerOf(FIntPoint At) { return {float(At.X) * orbit::ChunkSize, 0, float(At.Y) * orbit::ChunkSize}; }
/** +z of something that is turned by this, on the map. */
orbit::Vec2 AheadOf(float Yaw) { return {-FMath::Sin(Yaw), FMath::Cos(Yaw)}; }

const FOrbitSigns::FShop* SignOf(const FOrbitSquareData& S, int32 Sign)
{
	const TConstArrayView<FOrbitSigns::FShop> All = FOrbitSigns::Get().ShopsOf(S.At);
	return All.IsValidIndex(Sign) ? &All[Sign] : nullptr;
}

/** Where people go. The table of buildings knows one place for each building; the storefronts know every single shop, so a row of shops gets the people of a row of shops. */
std::vector<orbit::Place> PlacesOf(const FOrbitSquareData& S)
{
	using K = orbit::Place::Kind;
	std::vector<orbit::Place> Out = orbit::placesOf(S.Arrays);
	if (S.Buildings.shops.empty()) { return Out; }
	std::erase_if(Out, [](const orbit::Place& P) { return P.kind == K::Shop || P.kind == K::Stall || P.kind == K::TeaShop; });
	uint32 N = 0;
	for (const orbit::BuildingInfo::Shop& Shop : S.Buildings.shops)
	{
		orbit::Place P;
		P.at = Shop.foot + CornerOf(S.At);
		P.out = AheadOf(Shop.yaw);
		P.width = Shop.width;
		P.space = Shop.room;
		P.seed = HashCombineFast(GetTypeHash(S.At), ++N * 2654435761u);
		const FOrbitSigns::FShop* Sign = SignOf(S, Shop.sign);
		P.kind = !Sign ? K::Shop : Sign->Room == orbit::ShopKind::EatingHouse || Sign->Room == orbit::ShopKind::Bakery ? K::TeaShop : Sign->Room == orbit::ShopKind::Vegetables ? K::Stall : K::Shop;
		Out.push_back(P);
	}
	return Out;
}
}

void AOrbitPeople::KnowShops(const FOrbitSquareData& S)
{
	const orbit::BuildingInfo& B = S.Buildings;
	int32 Index = 0;
	const auto Add = [&](const orbit::InsideInfo::Spot& Spot, bool bKeeper)
	{
		++Index;
		for (const orbit::BuildingInfo::Shop& Shop : B.shops)
		{
			if (Shop.inside < 0) { continue; }
			const orbit::BuildingInfo::Room& Room = B.rooms[size_t(Shop.inside)];
			const orbit::Vec3 In = Spot.at - Room.at;
			const float C = FMath::Cos(Room.yaw), D = FMath::Sin(Room.yaw);
			if (FMath::Abs(In.x * C + In.z * D) > Room.half.x + 0.1f || FMath::Abs(In.z * C - In.x * D) > Room.half.z + 0.1f || In.y < -0.5f || In.y > Room.half.y * 2) { continue; }
			FShopSpot Q;
			Q.Square = S.At;
			if (const FOrbitSigns::FShop* Sign = SignOf(S, Shop.sign)) { Q.Hours = Sign->Hours; }
			Q.bKeeper = bKeeper;
			Q.bSits = Spot.sits;
			CrowdPerson& P = Q.Who;
			P.look = HashCombineFast(GetTypeHash(S.At), uint32(Index) * 7919u);
			P.id = ShopIds | (P.look & (ShopIds - 1));
			P.at = Spot.at + CornerOf(S.At);
			P.at.y = CornerOf(S.At).y + Room.at.y;                                           // of a chair the place is its seat
			const orbit::Vec2 Looks = AheadOf(Spot.yaw);
			P.heading = FMath::Atan2(Looks.y, Looks.x);
			FRandomStream R(int32(P.look));
			P.kind = R.FRand() < 0.5f ? orbit::PersonKind::Woman : orbit::PersonKind::Man;
			P.size = R.FRandRange(0.95f, 1.04f);
			P.carry = !bKeeper && !Q.bSits && R.FRand() < 0.4f ? orbit::Carry::Bag : orbit::Carry::Nothing;
			P.act = Q.bSits ? Act::Sit : bKeeper ? (R.FRand() < 0.2f ? Act::Phone : Act::Stand) : R.FRand() < 0.5f ? Act::Buy : Act::Stand;
			P.actTime = R.FRandRange(0.0f, 20.0f);
			ShopSpots.Add(MoveTemp(Q));
			return;
		}
	};
	for (const orbit::InsideInfo::Spot& K : S.Inside.keepers) { Add(K, true); }
	for (const orbit::InsideInfo::Spot& K : S.Inside.customers) { Add(K, false); }
}

/** A keeper in each open shop near the camera, and sometimes a customer. Who is there is decided while nobody can see it: when the shop comes near. */
void AOrbitPeople::ShowShops(TSet<uint32>& Here, float DeltaSeconds)
{
	constexpr float Comes = 32, Goes = 38, Notices = 4;
	const orbit::Scene& Scene = Traffic->Scene();
	for (FShopSpot& Q : ShopSpots)
	{
		const float Far = orbit::length((Q.Who.at - Scene.eye).flat());
		if (Far > (Q.bNear ? Goes : Comes)) { Q.bNear = false; continue; }
		if (!Q.bNear)
		{
			Q.bNear = true;
			const uint32 Hour = uint32(Scene.day * 24 + int32(Scene.hour));
			Q.bHere = Q.bKeeper || HashCombineFast(Q.Who.look, Hour * 2654435761u) % 100 < 35;
		}
		if (!Q.bHere || !orbit::isOpen(Q.Hours, Scene.day, Scene.hour)) { continue; }
		Q.Who.actTime += DeltaSeconds;
		Q.Who.watches = Q.bKeeper && Q.Who.act != Act::Phone && Far < Notices;
		Q.Who.eyes = Scene.eye;
		Here.Add(Q.Who.id);
		Show(Q.Who, DeltaSeconds);
	}
}

void AOrbitPeople::Squares()
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	TSet<FIntPoint> There;
	int32 New = 0;
	World->ForEachSquare([this, &There, &New](const FOrbitSquareData& S)
	{
		if (!S.bNear) { return; }
		if (Known.Contains(S.At)) { There.Add(S.At); return; }
		if (New++ >= SquaresInOneFrame) { return; }
		There.Add(S.At);
		Crowd->addSquare(S.At.X, S.At.Y, PlacesOf(S), S.Solids, orbit::fieldsOf(S.At.X, S.At.Y, S.Arrays));
		Cats(S);
		KnowShops(S);
	});
	for (const FIntPoint& At : Known)
	{
		if (There.Contains(At)) { continue; }
		Crowd->removeSquare(At.X, At.Y);
		TObjectPtr<UStaticMeshComponent> Cat;
		ShopSpots.RemoveAllSwap([&At](const FShopSpot& Q) { return Q.Square == At; });
		if (CatsOf.RemoveAndCopyValue(At, Cat) && Cat) { Own.Remove(Cat); Cat->DestroyComponent(); }
	}
	Known = MoveTemp(There);
}

void AOrbitPeople::Tick(float DeltaSeconds)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AOrbitPeople_Tick);
	Super::Tick(DeltaSeconds);
	const FWaits WaitsBegan = FWaits::Now();
	const double Began = FPlatformTime::Seconds(), WorkBegan = FSteps::Cpu();
	if (!Traffic)
	{
		Traffic = AOrbitTraffic::Get(GetWorld());
		if (!Traffic) { return; }
		AddTickPrerequisiteActor(Traffic);
	}
	if (!Traffic->Cars() || !OrbitPersonLook::Loaded()) { return; }
	if (!Crowd)
	{
		Crowd = MakeUnique<orbit::Crowd>(Traffic->Net());
		UOrbitPersonClips::Get(this);                                                            // reads their table, before anybody needs it
	}
	for (int32 N = 0; N < Later.Num(); ++N)
	{
		if (--Later[N].Key > 0) { continue; }
		const TFunction<void()> Do = MoveTemp(Later[N].Value);
		Later.RemoveAt(N--);
		Do();
	}
	Now += DeltaSeconds;
	MadeFor = 0;
	Squares();
	const double Squared = FPlatformTime::Seconds();

	orbit::CrowdSettings How;
	How.most = CVarPeople.GetValueOnGameThread();
	How.radius = CVarReach.GetValueOnGameThread();
	Crowd->set(How);
	const TConstArrayView<orbit::RoadUser> Others = Traffic->Others();
	for (float Left = FMath::Min(DeltaSeconds, 0.4f); Left > 1e-4f; Left -= 0.1f)
	{
		Crowd->step(FMath::Min(Left, 0.1f), Traffic->Scene(), Traffic->Cars()->cars(), std::span<const orbit::RoadUser>(Others.GetData(), size_t(Others.Num())));
	}
	Traffic->SeeWalkers(Crowd->users());
	const double Ruled = FPlatformTime::Seconds();
	Hits(DeltaSeconds);

	TSet<uint32> Here;
	Here.Reserve(int32(Crowd->people().size()));
	for (CrowdPerson& P : Posed)                                                                // before the others, who may take the last body of a kind
	{
		P.actTime += DeltaSeconds;
		P.phase = FMath::Frac(P.phase + P.speed * DeltaSeconds / (0.62f + 0.55f * P.speed));
		Here.Add(P.id);
		if (orbit::isAnimal(P.kind)) { ShowBeast(P, DeltaSeconds); } else { Show(P, DeltaSeconds); }
	}
	for (const CrowdPerson& P : Crowd->people())
	{
		Here.Add(P.id);
		if (orbit::isAnimal(P.kind)) { ShowBeast(P, DeltaSeconds); } else { Show(P, DeltaSeconds); }
	}
	ShowShops(Here, DeltaSeconds);
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (Here.Contains(It.Key())) { continue; }
		PutBody(MoveTemp(It.Value()));
		It.RemoveCurrent();
	}
	DropBeasts(Here);
	const double Shown = FPlatformTime::Seconds();
	Drivers(DeltaSeconds);
	const double Filled = FPlatformTime::Seconds();
	FillPool();

	static FSpent Rules, All;
	const double End = FPlatformTime::Seconds();
	Rules.Sum += Ruled - Began;
	All.Sum += End - Began;
	All.Worst = FMath::Max(All.Worst, End - Began);
	const double WorkEnd = FSteps::Cpu();
	if (End - Began > 0.004)
	{
		const FWaits Waits = FWaits::Now();
		UE_LOG(LogOrbit, Display, TEXT("People: a slow frame, %.1f ms (%.1f worked): squares %.1f, rules %.1f, on foot %.1f, in vehicles %.1f, pool %.1f; the game read %llu pages from the disk and queued %.1f ms for a processor"), (End - Began) * 1000, (WorkEnd - WorkBegan) * 1000,
			(Squared - Began) * 1000, (Ruled - Squared) * 1000, (Shown - Ruled) * 1000, (Filled - Shown) * 1000, (End - Filled) * 1000, Waits.Pages - WaitsBegan.Pages, (Waits.Queued - WaitsBegan.Queued) * 1000);
	}
	if (++All.Frames == 600)
	{
		int32 Sitting = 0;
		for (const auto& R : Riders) { Sitting += R.Value.Bodies.Num(); }
		UE_LOG(LogOrbit, Display, TEXT("People: %d on foot, %d in vehicles, %.2f ms for each frame (rules %.2f), at worst %.2f; %d bodies made, %d wait"), Bodies.Num(), Sitting, All.Sum / 0.6, Rules.Sum / 0.6, All.Worst * 1000, Made, Spare.Num());
		Made = 0;
		Rules = All = FSpent();
	}
	if (CVarFeet.GetValueOnGameThread() && Now - FeetAt > 1) { FeetAt = Now; CheckFeet(); }
}

// ---- Bodies ----------------------------------------------------------------------------------------------------------------------------

TUniquePtr<AOrbitPeople::FBody> AOrbitPeople::MakeBody(USkeletalMesh* Model)
{
	FSteps Steps(TEXT("new ") + Model->GetName());
	TUniquePtr<FBody> B = MakeUnique<FBody>();
	USkeletalMeshComponent* M = NewObject<USkeletalMeshComponent>(this);
	B->Mesh = M;
	Own.Add(M);
	M->SetupAttachment(RootComponent);
	M->SetUsingAbsoluteLocation(true);
	M->SetUsingAbsoluteRotation(true);
	M->SetUsingAbsoluteScale(true);
	M->SetRelativeLocation(Eye() - FVector(0, 0, 20000));                                       // where nobody looks
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetGenerateOverlapEvents(false);
	M->SetCanEverAffectNavigation(false);
	M->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	M->bEnableUpdateRateOptimizations = true;
	M->bUseAttachParentBound = false;
	M->bReceivesDecals = false;
	M->bSkipBoundsUpdateWhenInterpolating = true;
	M->PrimaryComponentTick.TickGroup = TG_PrePhysics;
	M->OnAnimUpdateRateParamsCreated.BindLambda([](FAnimUpdateRateParameters* Rate)
	{
		// Whole, without a face, without fingers, far away: how many frames are left out.
		Rate->bShouldUseLodMap = true;
		Rate->LODToFrameSkipMap = {{0, 0}, {1, 0}, {2, 2}, {3, 4}};
		Rate->MaxEvalRateForInterpolation = 6;
		Rate->BaseNonRenderedUpdateRate = 8;
	});
	Steps.Done(TEXT("component"));
	M->SetSkeletalMesh(Model);
	Steps.Done(TEXT("mesh"));
	M->SetAnimInstanceClass(UOrbitPersonAnim::StaticClass());
	Steps.Done(TEXT("movements"));
	M->RegisterComponent();
	Steps.Done(TEXT("register"));
	M->AddTickPrerequisiteActor(this);
	B->Look.Mesh = Model;
	B->Anim = Cast<UOrbitPersonAnim>(M->GetAnimInstance());
	if (!B->Anim) { UE_LOG(LogOrbit, Error, TEXT("A person has no movements")); return nullptr; }
	B->Things.Add(NewThing(M));                                                                // most carry something
	Steps.Done(TEXT("thing"));
	++Made;
	return B;
}

void AOrbitPeople::FillPool()
{
	for (; Fresh > 0; --Fresh)
	{
		USkeletalMeshComponent* M = Spare[Spare.Num() - Fresh]->Mesh;
		M->SetVisibility(false);
		M->SetComponentTickEnabled(false);
	}
	if (!MayMake()) { return; }
	USkeletalMesh* Next = nullptr;
	if (!Orders.IsEmpty()) { Next = Orders[0]; Orders.RemoveAt(0); }
	else
	{
		for (USkeletalMesh* M : OrbitPersonLook::Models())
		{
			int32 Wait = 0;
			for (const TUniquePtr<FBody>& B : Spare) { Wait += B->Look.Mesh == M; }
			if (Wait < AtHand) { Next = M; break; }
		}
	}
	const FMaking Making(*this);
	if (!Next)
	{
		// Everything they carry is drawn once before somebody takes it.
		const TConstArrayView<UStaticMesh*> Things = OrbitPersonLook::Things();
		if (!Things.IsValidIndex(ThingsMade)) { return; }
		FSteps Steps(TEXT("first ") + Things[ThingsMade]->GetName());
		UStaticMeshComponent* C = NewStill();
		C->SetWorldLocation(Eye() - FVector(0, 0, 20000));
		C->SetStaticMesh(Things[ThingsMade++]);
		Steps.Done(TEXT("thing"));
		return;
	}
	if (TUniquePtr<FBody> B = MakeBody(Next)) { Spare.Add(MoveTemp(B)); Fresh = 1; }
}

TUniquePtr<AOrbitPeople::FBody> AOrbitPeople::TakeBody(const FOrbitPersonLook& Look, uint32 Seed)
{
	if (!Look.Mesh || !MayMake()) { return nullptr; }
	const int32 Pick = Spare.IndexOfByPredicate([&Look](const TUniquePtr<FBody>& B) { return B->Look.Mesh == Look.Mesh; });
	if (Pick == INDEX_NONE) { Orders.AddUnique(Look.Mesh); return nullptr; }
	const FMaking Making(*this);
	FSteps Steps(TEXT("dress ") + Look.Mesh->GetName());
	if (Pick >= Spare.Num() - Fresh) { Fresh = 0; }
	TUniquePtr<FBody> B = MoveTemp(Spare[Pick]);
	Spare.RemoveAt(Pick);
	B->Look = Look;
	B->Seed = Seed;
	B->FloorAt = -1;
	B->bDown = B->bOpen = false;
	B->Anim->Ask = FOrbitPersonAsk();
	B->Anim->Restart();
	B->Mesh->SetRelativeScale3D(FVector(Look.Scale));
	Look.Dress(*B->Mesh);
	Steps.Done(TEXT("colours"));
	B->Mesh->SetVisibility(true);
	B->Mesh->SetComponentTickEnabled(true);
	Steps.Done(TEXT("show"));
	SetThings(*B, Look.Things);
	Steps.Done(TEXT("things"));
	return B;
}

void AOrbitPeople::PutBody(TUniquePtr<FBody> Body)
{
	if (!Body || !IsValid(Body->Mesh)) { return; }
	if (Body->bDown) { StandUp(*Body); }
	SetThings(*Body, {});
	Body->Mesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Body->Mesh->SetUsingAbsoluteLocation(true);
	Body->Mesh->SetUsingAbsoluteRotation(true);
	Body->Mesh->SetVisibility(false);
	Body->Mesh->SetComponentTickEnabled(false);
	Spare.Insert(MoveTemp(Body), 0);                                                            // the end is for fresh ones
}

UStaticMeshComponent* AOrbitPeople::NewThing(USkeletalMeshComponent* On)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	Own.Add(C);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->bReceivesDecals = false;
	C->SetupAttachment(On);
	C->RegisterComponent();
	return C;
}

void AOrbitPeople::SetThings(FBody& Body, TConstArrayView<FOrbitPersonThing> Holds)
{
	Body.Holds.Reset();
	int32 N = 0;
	for (const FOrbitPersonThing& H : Holds)
	{
		UStaticMesh* Model = OrbitPersonLook::Thing(H.Mesh);
		const int32 Bone = Body.Mesh->GetBoneIndex(H.Bone);
		if (!Model || Bone == INDEX_NONE) { continue; }
		if (!Body.Things.IsValidIndex(N)) { Body.Things.Add(NewThing(Body.Mesh)); }
		UStaticMeshComponent* C = Body.Things[N];
		C->SetStaticMesh(Model);
		C->AttachToComponent(Body.Mesh, FAttachmentTransformRules::KeepRelativeTransform, H.Bone);
		C->SetUsingAbsoluteRotation(H.How == EOrbitPersonHang::Upright);
		FTransform At = H.At;
		if (H.How == EOrbitPersonHang::Worn)
		{
			const FReferenceSkeleton& Skeleton = Body.Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
			FQuat Turn = FQuat::Identity;
			for (int32 B = Skeleton.FindBoneIndex(H.Bone); B != INDEX_NONE; B = Skeleton.GetParentIndex(B)) { Turn = Skeleton.GetRefBonePose()[B].GetRotation() * Turn; }
			At = At * FTransform(Turn).Inverse();
		}
		C->SetRelativeTransform(At);
		C->SetCustomPrimitiveDataVector3(0, FVector(H.Colour.R, H.Colour.G, H.Colour.B));
		C->SetVisibility(true);
		Body.Holds.Add(H);
		++N;
	}
	for (; N < Body.Things.Num(); ++N) { Body.Things[N]->SetVisibility(false); }
}

void AOrbitPeople::PlaceThings(FBody& Body, float Distance)
{
	for (int32 N = 0; N < Body.Holds.Num(); ++N)
	{
		if (Body.Holds[N].How == EOrbitPersonHang::Upright) { Body.Things[N]->SetWorldRotation(FRotator(0, Body.Yaw, 0) + Body.Holds[N].At.Rotator()); }
		if (Body.Holds[N].bOnlyNear) { Body.Things[N]->SetVisibility(Distance < 3500); }
	}
}

/** The rules know the land and the road; a pavement or a step is a little higher. */
void AOrbitPeople::Floor(FBody& Body, const FVector& At, float Distance)
{
	const float Again = Distance < NearCm ? 0.05f : 0.15f;
	const bool bFirst = Body.FloorAt < 0;
	if (Distance > FloorCm) { if (bFirst) { Body.FloorZ = float(At.Z); } else { Body.FloorZ = FMath::Lerp(Body.FloorZ, float(At.Z), 0.1f); } Body.FloorNormal = FVector::UpVector; Body.FloorAt = float(Now); return; }
	if (!bFirst && Now - Body.FloorAt < Again) { return; }
	Body.FloorAt = float(Now);
	float Z = 0;
	FVector Normal;
	if (!Under(At, Z, Normal) && !bFirst) { return; }                                           // brushing through the end of a wall they stay as high as they were
	Body.FloorZ = Z;
	Body.FloorNormal = Normal;
}

bool AOrbitPeople::Under(const FVector& Rule, float& Z, FVector& Normal) const
{
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitPeopleFloor), false, this);
	FVector Middle = FVector::UpVector;                                                         // the normal under the feet themselves
	const auto Down = [&](float X, float Y, float From, float To)
	{
		FHitResult Hit;
		OrbitPeopleFloor::FDown Out;
		const FVector At(Rule.X + X * 100, Rule.Y + Y * 100, 0);
		Out.bHit = GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, From * 100), At + FVector(0, 0, To * 100), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		Out.bInside = Hit.bStartPenetrating;
		Out.Y = float(Hit.ImpactPoint.Z * 0.01);
		Out.Up = float(Hit.ImpactNormal.Z);
		if (X == 0 && Y == 0) { Middle = Hit.ImpactNormal; }
		return Out;
	};
	OrbitPeopleFloor::FDown Found;
	const bool bFound = OrbitPeopleFloor::Find(float(Rule.Z * 0.01), Down, Found);
	Z = bFound ? Found.Y * 100 : float(Rule.Z);
	Normal = bFound ? Middle : FVector::UpVector;
	return bFound || !Found.bInside;
}

void AOrbitPeople::CheckFeet()
{
	// Does not ask Under(): it looks at the bodies as they are shown. A ball at the shins touches nothing, and there is a floor close under the feet.
	int32 Looked = 0, Sunk = 0, Hang = 0, Walled = 0;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitPeopleFeet), false, this);
	const FCollisionObjectQueryParams Still(ECC_WorldStatic);
	const auto Look = [&](const FVector& Feet, uint32 Id, int32 What)
	{
		++Looked;
		FHitResult Hit;
		const auto Solid = [&](float High) { return GetWorld()->OverlapAnyTestByObjectType(Feet + FVector(0, 0, High), FQuat::Identity, Still, FCollisionShape::MakeSphere(3), Params); };
		const bool bTouches = Solid(32), bWall = bTouches && Solid(120) && Solid(210), bSunk = bTouches && !bWall;           // a wall is solid all the way up
		Walled += bWall;
		const bool bHangs = !bTouches && !GetWorld()->LineTraceSingleByObjectType(Hit, Feet + FVector(0, 0, 30), Feet - FVector(0, 0, 25), Still, Params);
		Sunk += bSunk;
		Hang += bHangs;
		if (bSunk || bHangs) { UE_LOG(LogOrbit, Display, TEXT("People: %u %s at %.1f, %.1f, height %.2f, act %d"), Id, bSunk ? TEXT("is sunk") : TEXT("hangs"), Feet.X * 0.01, Feet.Y * 0.01, Feet.Z * 0.01, What); }
	};
	for (const auto& Entry : Bodies)
	{
		const FBody& B = *Entry.Value;
		if (!B.bDown && B.Act != Act::Rise && B.Act != Act::Sit &&                                  // who sits has a chair at the shins
			 FVector::Dist(B.At, Eye()) < FloorCm * 0.9) { Look(B.At, Entry.Key, int32(B.Act)); }
	}
	for (const auto& Entry : Beasts)
	{
		if (!Entry.Value->bFlies && Entry.Value->FloorAt >= 0 && FVector::Dist(Entry.Value->At, Eye()) < FloorCm * 0.9) { Look(Entry.Value->At, Entry.Key, -1); }
	}
	UE_LOG(LogOrbit, Display, TEXT("People: feet of %d looked at, %d sunk, %d in the air, %d in a wall"), Looked, Sunk, Hang, Walled);
}

void AOrbitPeople::Show(const CrowdPerson& P, float DeltaSeconds)
{
	const FVector Rule = OrbitMap::ToUnreal(P.at);
	TUniquePtr<FBody>* Found = Bodies.Find(P.id);
	if (!Found)
	{
		TUniquePtr<FBody> New = TakeBody(OrbitPersonLook::Make(P.kind, P.dress, P.carry, P.look, P.size), P.look);
		if (!New) { return; }
		New->At = Rule;
		New->Yaw = YawOf(P.heading);
		Found = &Bodies.Add(P.id, MoveTemp(New));
	}
	FBody& B = **Found;
	FSteps Steps(FString::Printf(TEXT("somebody with act %d"), int32(P.act)));
	if (P.act == Act::Lie && !B.bDown) { Fall(P.id, B, FVector::ZeroVector); }
	if (B.bDown)
	{
		if (P.act == Act::Lie) { Lying(P.id, B, DeltaSeconds); return; }
		StandUp(B);
		B.Anim->BlendFromPhysics(0.5f);
	}

	const float Distance = float(FVector::Dist(Rule, Eye()));
	const bool bInShop = P.id >= ShopIds && P.id < RowIds;
	if (bInShop) { B.FloorZ = float(Rule.Z); B.FloorNormal = FVector::UpVector; } else { Floor(B, Rule, Distance); }
	Steps.Done(TEXT("floor"));
	// The rules move those who are far away only now and then.
	const FVector2D Speed = FVector2D(FMath::Cos(P.heading), FMath::Sin(P.heading)) * P.speed * 100 + FVector2D(FMath::Sin(P.heading), -FMath::Cos(P.heading)) * P.sideways * 100;
	const double Share = 1 - FMath::Exp(-DeltaSeconds * 14.0);
	FVector2D Shown = FVector2D(B.At) + Speed * DeltaSeconds;
	Shown = FVector2D::DistSquared(Shown, FVector2D(Rule)) > 250 * 250 ? FVector2D(Rule) : FMath::Lerp(Shown, FVector2D(Rule), Share);
	const double Z = FMath::Abs(B.At.Z - B.FloorZ) > 80 ? double(B.FloorZ) : FMath::Lerp(B.At.Z, double(B.FloorZ), 1 - FMath::Exp(-DeltaSeconds * 12.0));
	B.At = FVector(Shown, Z);
	B.Yaw += FMath::FindDeltaAngleDegrees(B.Yaw, YawOf(P.heading)) * float(Share);
	B.Act = P.act;

	FVector At = B.At;
	if (P.act == Act::Rise && B.Anim)
	{
		// The clip of getting up walks a little: the end of it is where the rules have them.
		const float Turn = FMath::DegreesToRadians(YawOf(P.heading) + 90);
		const FVector2D Ahead(FMath::Cos(Turn), FMath::Sin(Turn)), Right(-FMath::Sin(Turn), FMath::Cos(Turn));
		const float U = FMath::Clamp(P.actTime / orbit::RiseSeconds, 0.0f, 1.0f);
		const FVector2D Back = Ahead * B.RiseTo.X + Right * B.RiseTo.Y;
		At -= FVector(Back * (1 - FMath::SmoothStep(0.25f, 0.95f, U)), 0);
		B.Yaw = YawOf(P.heading);
	}

	FOrbitPersonAsk& A = B.Anim->Ask;
	const float Scale = B.Look.Scale;
	A.Act = P.act;
	A.bWoman = B.Look.bWoman;
	A.Seed = P.look;
	A.ActTime = P.actTime;
	A.Phase = P.phase;
	A.Ahead = P.speed * 100 / Scale;
	A.Left = P.sideways * 100 / Scale;
	A.Stride = (0.62f + 0.55f * FMath::Abs(P.speed)) * P.size * 100 / Scale;                     // as in Crowd::Sim::step
	A.bUmbrella = P.carry == orbit::Carry::Umbrella && P.open;
	A.bBag = P.carry == orbit::Carry::Bag;
	A.bBasket = P.carry == orbit::Carry::Basket;
	A.bNear = Distance < NearCm;
	A.bLook = P.watches;
	A.LookAt = OrbitMap::ToUnreal(P.eyes);
	A.bFaceDown = B.bFaceDown;
	const FVector Slope = FRotator(0, B.Yaw, 0).UnrotateVector(B.FloorNormal);
	A.SlopeAhead = float(-Slope.Y / FMath::Max(Slope.Z, 0.3));
	A.SlopeLeft = float(-Slope.X / FMath::Max(Slope.Z, 0.3));

	// Hands and the head: only when something changes.
	const bool bPhone = P.act == Act::Phone, bUmbrella = P.carry == orbit::Carry::Umbrella;
	const int32 Wants = B.Look.Things.Num() + (bUmbrella ? 1 : 0) + (bPhone ? 1 : 0) + (P.act == Act::Sit && !bInShop ? 1 : 0);                       // a shop has its own chairs
	if (B.Holds.Num() != Wants || B.bOpen != P.open)
	{
		if (MayMake() || B.bOpen != P.open)
		{
			const FMaking Making(*this);
			B.bOpen = P.open;
			TArray<FOrbitPersonThing, TInlineAllocator<4>> Holds(B.Look.Things);
			if (bUmbrella) { Holds.Add(OrbitPersonLook::Umbrella(P.look, P.open)); }
			if (bPhone) { Holds.Add(OrbitPersonLook::Phone()); }
			if (P.act == Act::Sit && !bInShop) { Holds.Add({TEXT("chair"), TEXT("root"), EOrbitPersonHang::Upright, FTransform::Identity, P.look % 3 ? FLinearColor(0.55f, 0.55f, 0.52f) : FLinearColor(0.10f, 0.16f, 0.36f)}); }
			SetThings(B, Holds);
		}
	}
	Steps.Done(TEXT("holds"));
	B.Mesh->SetWorldLocationAndRotation(At, FRotator(0, B.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	Steps.Done(TEXT("move"));
	PlaceThings(B, Distance);
	const bool bFar = Distance > (B.bFar ? ShadowCm : ShadowCm * 1.1);
	if (bFar != B.bFar) { B.bFar = bFar; B.Mesh->SetCastShadow(!bFar); for (UStaticMeshComponent* T : B.Things) { T->SetCastShadow(!bFar); } }

	if (P.lands)
	{
		const APlayerController* C = GetWorld()->GetFirstPlayerController();
		if (AOrbitPlayer* Me = C ? Cast<AOrbitPlayer>(C->GetPawn()) : nullptr)
		{
			FOrbitBlow Blow;
			Blow.Kind = P.look % 2 ? orbit::Blow::Cross : orbit::Blow::Jab;
			Blow.Way = (Me->GetActorLocation() - At).GetSafeNormal2D();
			Blow.At = At + FVector(0, 0, 140) + Blow.Way * 60;
			Blow.From = this;
			Me->TakeBlow(Blow);
		}
	}
}

// ---- Drivers and passengers --------------------------------------------------------------------------------------------------------------

namespace
{
/** The pose for a seat, and how far the hips of the pose are from the place in the table: a table for the cushion, a body has a thickness. */
FName SeatPose(orbit::vehicle::Kind Kind, bool bDriver)
{
	using orbit::vehicle::Kind;
	switch (Kind)
	{
	case Kind::Tuktuk: return bDriver ? TEXT("seat_tuk") : TEXT("m_sit_chair_idle_neutral_01");
	case Kind::Pulsar: return bDriver ? TEXT("seat_bike") : TEXT("seat_pillion");
	case Kind::Scooter: return bDriver ? TEXT("seat_scooter") : TEXT("seat_pillion");
	case Kind::Bus: case Kind::Lorry: case Kind::Van: return bDriver ? TEXT("seat_bus") : TEXT("m_sit_chair_idle_neutral_01");
	default: return bDriver ? TEXT("seat_car") : TEXT("m_sit_chair_idle_neutral_01");
	}
}
}

void AOrbitPeople::Drivers(float DeltaSeconds)
{
	const FVector From = Eye();
	const int32 Most = CVarRiders.GetValueOnGameThread();
	int32 Count = 0;
	TSet<uint32> Here;
	for (const orbit::TrafficCar& C : Traffic->Cars()->cars())
	{
		AOrbitVehicle* V = Traffic->VehicleOf(C.id);
		if (!V || C.people == 0) { continue; }
		const double Distance = FVector::Dist(V->GetActorLocation(), From);
		FRiders* Known_ = Riders.Find(C.id);
		if (Distance > (Known_ ? RidersCm * 1.1 : RidersCm)) { continue; }
		Here.Add(C.id);
		const orbit::vehicle::VehicleShape& Shape = V->Shape();
		if (Known_ && (Known_->In != V || Known_->People != C.people))
		{
			for (TUniquePtr<FBody>& B : Known_->Bodies) { PutBody(MoveTemp(B)); }
			Riders.Remove(C.id);
			Known_ = nullptr;
		}
		if (!Known_)
		{
			Known_ = &Riders.Add(C.id);
			Known_->In = V;
			Known_->People = C.people;
		}
		const int32 Seats = FMath::Min(int32(C.people), 1 + int32(Shape.passengers.size()));
		Count += Known_->Bodies.Num();
		while (Known_->Bodies.Num() < Seats && Count < Most)
		{
			const int32 N = Known_->Bodies.Num();
			const bool bDriver = N == 0, bBus = C.kind == orbit::vehicle::Kind::Bus;
			const FOrbitPersonLook Look = OrbitPersonLook::Rider(C.kind, C.look, N);
			TUniquePtr<FBody> B = TakeBody(Look, C.look + uint32(N));
			if (!B) { break; }
			// In a bus the seats fill from anywhere.
			const int32 Of = int32(Shape.passengers.size());
			const orbit::Vec3 At = bDriver || Of == 0 ? Shape.driver : Shape.passengers[size_t(bBus ? int32((uint32(N - 1) * 7u + C.look) % uint32(Of)) : N - 1)];
			B->Mesh->SetUsingAbsoluteLocation(false);
			B->Mesh->SetUsingAbsoluteRotation(false);
			B->Mesh->AttachToComponent(V->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
			// The nose of a vehicle is at -y, a body faces +y.
			B->Mesh->SetRelativeLocationAndRotation(OrbitMap::ToUnreal(At), FRotator(0, 180, 0));
			FOrbitPersonAsk& A = B->Anim->Ask;
			A.Seat = SeatPose(C.kind, bDriver);
			A.bWoman = Look.bWoman;
			A.Seed = C.look + uint32(N);
			A.Hips = FVector::ZeroVector;
			A.bNear = false;
			Known_->Bodies.Add(MoveTemp(B));
			++Count;
		}
		for (const TUniquePtr<FBody>& B : Known_->Bodies)
		{
			const bool bFar = Distance > ShadowCm * 0.7;
			if (bFar != B->bFar) { B->bFar = bFar; B->Mesh->SetCastShadow(!bFar); for (UStaticMeshComponent* T : B->Things) { T->SetCastShadow(!bFar); } }
			B->Anim->Ask.bNear = Distance < NearCm;
			B->Anim->Ask.bLook = false;
		}
	}
	for (auto It = Riders.CreateIterator(); It; ++It)
	{
		if (Here.Contains(It.Key()) || StaySeated(It.Value(), DeltaSeconds)) { continue; }
		for (TUniquePtr<FBody>& B : It.Value().Bodies) { PutBody(MoveTemp(B)); }
		It.RemoveCurrent();
	}
}

int32 AOrbitPeople::Aboard(const AOrbitVehicle* Vehicle) const
{
	for (const auto& R : Riders) { if (Vehicle && R.Value.In == Vehicle) { return R.Value.Bodies.Num(); } }
	return 0;
}

/** For a vehicle that is no longer part of the traffic. False: nobody is left in it. */
bool AOrbitPeople::StaySeated(FRiders& R, float DeltaSeconds)
{
	AOrbitVehicle* V = R.In.Get();
	if (!V || !Traffic->LooseVehicles().Contains(V) || FVector::Dist(V->GetActorLocation(), Eye()) > RidersCm * 1.1) { return false; }
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	const APawn* Me = C ? C->GetPawn() : nullptr;
	const bool bPlayers = V->bDriven || (Me && Me->GetAttachParentActor() == V);
	const FVector Speed = V->GetVelocity();
	if (!bPlayers)
	{
		// It was hit. Off a motorbike they fall; in anything else they stay until it stands.
		if (!R.bHit) { Alarm(V->GetActorLocation(), 14); }
		R.bHit = true;
		if (V->Model().twoWheels)
		{
			for (TUniquePtr<FBody>& B : R.Bodies)
			{
				const FVector At = B->Mesh->GetComponentLocation();                               // before B is given away
				const uint32 Id = GetOut(MoveTemp(B), At, orbit::Temper::Own);
				Crowd->knocked(Id, {float(Speed.X), float(Speed.Y)}, float(Speed.Size() * 0.01));
				Fall(Id, *Bodies[Id], Speed * 0.9 + FVector(0, 0, 120));
			}
			return false;
		}
		R.StillFor = Speed.SizeSquared() < 60 * 60 ? R.StillFor + DeltaSeconds : 0;
		if (R.StillFor < 1.2f) { return true; }
	}
	// Out on both sides, the driver on the right. Whom the player pulls out is FOrbitBoarding's. Of a full bus only a few come out.
	const FVector Right = V->Right().GetSafeNormal2D(), Nose = V->Nose().GetSafeNormal2D();
	for (int32 N = bPlayers && !R.bHit ? 1 : 0; N < R.Bodies.Num() && N < 4; ++N)
	{
		if (!R.Bodies[N]) { continue; }
		const FVector At = V->GetActorLocation() + Right * (V->Shape().size.x * 50 + 60) * (N == 0 ? 1 : -1) + Nose * (60 - 70 * N);
		GetOut(MoveTemp(R.Bodies[N]), At, R.bHit ? orbit::Temper::Own : orbit::Temper::Flees);
	}
	return false;
}

/** Somebody from a seat becomes one of the people on the street, in the same body and clothes. Gives their number. */
uint32 AOrbitPeople::GetOut(TUniquePtr<FBody> Body, const FVector& At, orbit::Temper Temper)
{
	const float Yaw = Body->Mesh->GetComponentRotation().Yaw;
	const uint32 Id = Crowd->adopt(Body->Look.bWoman ? orbit::PersonKind::Woman : orbit::PersonKind::Man, Body->Seed, OrbitMap::FromUnreal(At), FMath::DegreesToRadians(Yaw + 90), Temper);
	Body->Anim->HoldPose();
	Body->Mesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Body->Mesh->SetUsingAbsoluteLocation(true);
	Body->Mesh->SetUsingAbsoluteRotation(true);
	Body->Mesh->SetWorldLocationAndRotation(At, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	Body->Mesh->SetRelativeScale3D(FVector(Body->Look.Scale));
	Body->Anim->Ask = FOrbitPersonAsk();
	Body->Anim->BlendFromPhysics(0.5f);
	Body->At = At;
	Body->Yaw = Yaw;
	Body->FloorAt = -1;
	Bodies.Add(Id, MoveTemp(Body));
	return Id;
}

// ---- What is done to them --------------------------------------------------------------------------------------------------------------

void AOrbitPeople::Hits(float DeltaSeconds)
{
	// Vehicles that physics moves, the player's among them. The drivers of the traffic see people and stop.
	for (const TObjectPtr<AOrbitVehicle>& V : Traffic->LooseVehicles())
	{
		if (!IsValid(V)) { continue; }
		const FVector Speed = V->GetVelocity();
		if (Speed.SizeSquared() < 150 * 150) { continue; }
		const FTransform Place = V->GetActorTransform();
		const orbit::Vec3 Size = V->Shape().size;
		for (const auto& Entry : Bodies)
		{
			FBody& B = *Entry.Value;
			if (B.bDown || FVector::DistSquared(B.At, Place.GetLocation()) > FMath::Square(1000.0)) { continue; }
			const FVector In = Place.InverseTransformPositionNoScale(B.At + FVector(0, 0, 60));
			if (FMath::Abs(In.X) > Size.x * 50 + 18 || FMath::Abs(In.Y) > Size.z * 50 + 22 || In.Z < -120 || In.Z > Size.y * 100) { continue; }
			const FVector Way = Speed.GetSafeNormal2D();
			if (Crowd->knocked(Entry.Key, {float(Way.X), float(Way.Y)}, float(Speed.Size() * 0.01)))
			{
				Fall(Entry.Key, B, Speed * 0.75 + FVector(0, 0, FMath::Min(Speed.Size() * 0.22, 380.0)));
				Crowd->alarm(OrbitMap::FromUnreal(B.At), 25);
			}
		}
	}
}

void AOrbitPeople::Fall(uint32 Id, FBody& Body, const FVector& Speed)
{
	int32 Down = 0;
	for (const auto& Entry : Bodies) { Down += Entry.Value->bDown && Entry.Value->StillFor < 1; }
	Body.bDown = true;
	Body.DownFor = Body.StillFor = 0;
	SetThings(Body, {});
	USkeletalMeshComponent& M = *Body.Mesh;
	M.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	M.bEnableUpdateRateOptimizations = false;
	M.SetCollisionProfileName(TEXT("Ragdoll"));
	M.SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	M.SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	M.SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	M.SetSimulatePhysics(true);
	M.SetAllPhysicsLinearVelocity(Speed);
	// The legs are hit first and the head stays behind.
	const FVector Over = FVector::UpVector ^ Speed.GetSafeNormal2D();
	M.SetAllPhysicsAngularVelocityInRadians(Over * FMath::Min(Speed.Size() * 0.006, 5.0));
	if (Down >= MostDown) { M.PutAllRigidBodiesToSleep(); }
}

void AOrbitPeople::Lying(uint32 Id, FBody& Body, float DeltaSeconds)
{
	USkeletalMeshComponent& M = *Body.Mesh;
	Body.DownFor += DeltaSeconds;
	const FVector Hips = M.GetSocketLocation(TEXT("Pelvis")), Head = M.GetSocketLocation(TEXT("Head"));
	const bool bMoves = M.GetPhysicsLinearVelocity(TEXT("Pelvis")).SizeSquared() > 25 * 25;
	Body.StillFor = bMoves ? 0 : Body.StillFor + DeltaSeconds;
	Body.At = Hips;
	if (Body.StillFor > 0.7f && Body.DownFor > 1) { return; }                                    // told already
	if (Body.DownFor > 8) { M.PutAllRigidBodiesToSleep(); }
	// Which side is up: the chest looks along the line from between the shoulders, square to the spine.
	const FVector Along = (Head - Hips).GetSafeNormal(), Across = (M.GetSocketLocation(TEXT("L_UpperArm")) - M.GetSocketLocation(TEXT("R_UpperArm"))).GetSafeNormal();
	Body.bFaceDown = (Along ^ Across).Z > 0;                                                     // spine up x to the left = backwards, in these axes
	const UOrbitPersonClips* Clips = UOrbitPersonClips::Get(this);
	const FOrbitPersonClip* C = Clips ? Clips->Find(Body.bFaceDown ? TEXT("get_up_front") : TEXT("get_up_back")) : nullptr;
	const float Yaw = float((Head - Hips).Rotation().Yaw) - (C ? C->Way : 0);                    // where they will face
	const FVector2f Travel = C ? C->TravelAt(C->Seconds) * Body.Look.Scale : FVector2f::ZeroVector;
	Body.RiseTo = FVector2D(Travel);
	const float A = FMath::DegreesToRadians(Yaw);
	const FVector To = Hips + FVector(FMath::Cos(A) * Travel.X - FMath::Sin(A) * Travel.Y, FMath::Sin(A) * Travel.X + FMath::Cos(A) * Travel.Y, 0);
	const AOrbitWorld* Land = AOrbitWorld::Get(GetWorld());
	Crowd->rest(Id, OrbitMap::FromUnreal(FVector(To.X, To.Y, Land ? Land->GroundHeight(To.X, To.Y) : To.Z)), A);
}

void AOrbitPeople::StandUp(FBody& Body)
{
	USkeletalMeshComponent& M = *Body.Mesh;
	Body.Anim->HoldPose();
	M.SetSimulatePhysics(false);
	M.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M.AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	M.SetRelativeScale3D(FVector(Body.Look.Scale));
	M.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	M.bEnableUpdateRateOptimizations = true;
	Body.bDown = false;
	Body.FloorAt = -1;
}

void AOrbitPeople::Foes(const FVector& Around, float Reach, TArray<FOrbitFoe>& Out) const
{
	if (!Crowd) { return; }
	for (const CrowdPerson& P : Crowd->people())
	{
		if (orbit::isAnimal(P.kind) || P.act == Act::Lie || P.act == Act::Rise) { continue; }
		const TUniquePtr<FBody>* B = Bodies.Find(P.id);
		const FVector At = B ? (*B)->At : OrbitMap::ToUnreal(P.at);
		if (FVector::DistSquared2D(At, Around) < Reach * Reach) { Out.Add({P.id, At, P.size * 0.93f}); }
	}
}

orbit::Struck AOrbitPeople::TakeBlow(uint32 Id, const FOrbitBlow& Blow)
{
	if (!Crowd) { return orbit::Struck::Missed; }
	const TUniquePtr<FBody>* B = Bodies.Find(Id);
	if (B) { Alarm((*B)->At, 12); }                                                             // first the others, then the one who is struck
	switch (Crowd->struck(Id, {float(Blow.Way.X), float(Blow.Way.Y)}, Blow.Facts().harm * 1.25f))
	{
	case orbit::Crowd::Blow::Blocked: return orbit::Struck::Blocked;
	case orbit::Crowd::Blow::Hit: return orbit::Struck::Hit;
	case orbit::Crowd::Blow::Down:
		if (B && !(*B)->bDown) { Fall(Id, **B, Blow.Way * (120 + Blow.Facts().push * 60) + FVector(0, 0, 60)); }
		return orbit::Struck::Down;
	default: return orbit::Struck::Missed;
	}
}

void AOrbitPeople::Bump(uint32 Id, const FVector& Speed)
{
	if (!Crowd) { return; }
	const FVector Way = Speed.GetSafeNormal2D();
	const orbit::Vec2 To{float(Way.X), float(Way.Y)};
	const TUniquePtr<FBody>* B = Bodies.Find(Id);
	if (Speed.Size2D() > 500 && B && !(*B)->bDown && Crowd->knocked(Id, To, float(Speed.Size2D() * 0.01))) { Fall(Id, **B, Speed * 0.7 + FVector(0, 0, 60)); }
	else { Crowd->pushed(Id, To); }
}

void AOrbitPeople::Alarm(const FVector& At, float Reach) { if (Crowd) { Crowd->alarm(OrbitMap::FromUnreal(At), Reach); } }

uint32 AOrbitPeople::InFront(const FVector& From, const FVector& Ahead, float Reach) const
{
	uint32 Best = 0;
	double Least = Reach;
	for (const auto& Entry : Bodies)
	{
		if (!IsOfRules(Entry.Key)) { continue; }
		const FVector To = Entry.Value->At - From;
		const double Far = To.Size2D();
		if (Far < Least && !Entry.Value->bDown && (To.GetSafeNormal2D() | Ahead.GetSafeNormal2D()) > 0.7) { Best = Entry.Key; Least = Far; }
	}
	return Best;
}

void AOrbitPeople::Clear()
{
	if (Crowd) { Crowd->clear(); }
}

void AOrbitPeople::Row(float Metres, int32 Count, Act What, uint32 Seed)
{
	using orbit::Dress;
	using orbit::PersonKind;
	struct FWho { PersonKind Kind; Dress Wears; orbit::Carry Has; };
	static const FWho Who[] = {{PersonKind::Man, Dress::Everyday, orbit::Carry::Nothing}, {PersonKind::Woman, Dress::Everyday, orbit::Carry::Bag}, {PersonKind::OldMan, Dress::Traditional, orbit::Carry::Umbrella},
		{PersonKind::Woman, Dress::Traditional, orbit::Carry::Umbrella}, {PersonKind::Girl, Dress::School, orbit::Carry::SchoolBag}, {PersonKind::Man, Dress::Police, orbit::Carry::Nothing},
		{PersonKind::Man, Dress::Office, orbit::Carry::Bag}, {PersonKind::Monk, Dress::Robe, orbit::Carry::Nothing}, {PersonKind::Boy, Dress::School, orbit::Carry::SchoolBag},
		{PersonKind::OldWoman, Dress::Everyday, orbit::Carry::Basket}, {PersonKind::Man, Dress::Worker, orbit::Carry::Nothing}, {PersonKind::Woman, Dress::Office, orbit::Carry::Nothing}};
	static const PersonKind Animals[] = {PersonKind::Dog, PersonKind::Dog, PersonKind::Crow, PersonKind::Myna, PersonKind::Egret, PersonKind::Cow};
	Posed.Reset();
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	const AOrbitWorld* Land = AOrbitWorld::Get(GetWorld());
	if (!C || !C->PlayerCameraManager || !Land) { return; }
	const FVector From = C->PlayerCameraManager->GetCameraLocation();
	const FRotator Way(0, C->PlayerCameraManager->GetCameraRotation().Yaw, 0);
	FRandomStream R(int32(Seed) + 5);
	for (int32 N = 0; N < Count; ++N)
	{
		const FVector At = From + Way.RotateVector(FVector(Metres * 100, (float(N) - float(Count - 1) * 0.5f) * 85, 0));
		const FWho& W = Who[(uint32(N) + Seed) % UE_ARRAY_COUNT(Who)];
		CrowdPerson P;
		P.id = RowIds + Seed * 64 + uint32(N);
		P.kind = What >= Act::Sleep ? Animals[N % UE_ARRAY_COUNT(Animals)] : W.Kind;
		P.dress = W.Wears;
		P.carry = W.Has;
		P.open = N % 2 == 1;
		P.look = uint32(R.GetUnsignedInt());
		P.size = W.Kind == PersonKind::Boy || W.Kind == PersonKind::Girl ? 0.82f : R.FRandRange(0.94f, 1.05f);
		P.at = OrbitMap::FromUnreal(FVector(At.X, At.Y, Land->GroundHeight(At.X, At.Y)));
		P.heading = FMath::DegreesToRadians(float(Way.Yaw) + 180 + R.FRandRange(-25.0f, 25.0f));
		P.act = What;
		P.speed = What == Act::Walk ? 1.2f : What == Act::Run ? 3.4f : 0;                      // on the spot
		P.phase = R.FRand();
		P.watches = N % 3 != 2;
		P.eyes = OrbitMap::FromUnreal(From);
		Posed.Add(P);
	}
}

static FAutoConsoleCommandWithWorldAndArgs RowCommand(TEXT("orbit.PeopleRow"), TEXT("Different people in front of the camera: <metres> <how many> <act> <seed>. No arguments: takes them away."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto Number = [&Args](int32 N, float Else) { return Args.IsValidIndex(N) ? FCString::Atof(*Args[N]) : Else; };
		if (AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Soon([People, M = Number(0, 3), C = int32(Number(1, 0)), A = Act(int32(Number(2, 0))), S = uint32(Number(3, 1))] { People->Row(M, C, A, S); }); }
	}));

void AOrbitPeople::Knock(float Speed, int32 Count)
{
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	if (!Crowd || !C || !C->PlayerCameraManager) { return; }
	const FVector From = C->PlayerCameraManager->GetCameraLocation(), Way = C->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
	for (int32 N = 0; N < Count; ++N)
	{
		const uint32 Id = InFront(From, Way, 4000);
		TUniquePtr<FBody>* B = Bodies.Find(Id);
		if (!B) { return; }
		if (!Crowd->knocked(Id, {float(Way.X), float(Way.Y)}, Speed)) { return; }
		Fall(Id, **B, Way * Speed * 100 + FVector(0, 0, FMath::Min(Speed * 22, 380.0f)));
	}
}

static FAutoConsoleCommandWithWorldAndArgs KnockCommand(TEXT("orbit.PeopleKnock"), TEXT("Throws over the people nearest in front of the camera: <metres per second> <how many>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Soon([People, V = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 6, C = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1] { People->Knock(V, C); }); }
	}));

void AOrbitPeople::Add(float Metres, int32 Count)
{
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	if (!Crowd || !C || !C->PlayerCameraManager) { return; }
	const FRotator Way(0, C->PlayerCameraManager->GetCameraRotation().Yaw, 0);
	for (int32 N = 0; N < Count; ++N)
	{
		const FVector At = C->PlayerCameraManager->GetCameraLocation() + Way.RotateVector(FVector(Metres * 100, (float(N) - float(Count - 1) * 0.5f) * 120, 0));
		const AOrbitWorld* Land = AOrbitWorld::Get(GetWorld());
		Crowd->adopt(N % 2 ? orbit::PersonKind::Woman : orbit::PersonKind::Man, uint32(N) * 7919u + 11u, OrbitMap::FromUnreal(FVector(At.X, At.Y, Land ? Land->GroundHeight(At.X, At.Y) : At.Z)),
			FMath::DegreesToRadians(float(Way.Yaw) + 180), orbit::Temper::Argues);
	}
}

static FAutoConsoleCommandWithWorldAndArgs AddCommand(TEXT("orbit.PeopleAdd"), TEXT("Puts people of the crowd in front of the camera: <metres> <how many>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Soon([People, M = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 4, C = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1] { People->Add(M, C); }); }
	}));

void AOrbitPeople::Memory() const
{
	struct FSum { int32 Num = 0; double Now = 0, Most = 0; };
	TMap<FString, FSum> Sums;
	const auto Count = [&Sums](const FString& Of, UObject* O)
	{
		FSum& S = Sums.FindOrAdd(Of);
		++S.Num;
		S.Now += double(O->GetResourceSizeBytes(EResourceSizeMode::Exclusive)) / (1 << 20);
		S.Most += double(O->GetResourceSizeBytes(EResourceSizeMode::EstimatedTotal)) / (1 << 20);
	};
	for (TObjectIterator<UObject> It; It; ++It)
	{
		if (It->IsAsset() && It->GetOutermost()->GetName().StartsWith(TEXT("/Game/People/"))) { Count(It->GetClass()->GetName(), *It); }
	}
	for (const TObjectPtr<UActorComponent>& C : Own) { if (C) { Count(TEXT("made: ") + C->GetClass()->GetName(), C); } }
	for (const auto& S : Sums) { UE_LOG(LogOrbit, Display, TEXT("People: memory, %d of %s: %.1f MB now, %.1f MB with everything loaded"), S.Value.Num, *S.Key, S.Value.Now, S.Value.Most); }
	UE_LOG(LogOrbit, Display, TEXT("People: memory of the whole game %.0f MB, with %d on foot and %d bodies that wait"), double(FPlatformMemory::GetStats().UsedPhysical) / (1 << 20), Bodies.Num(), Spare.Num());
}

static FAutoConsoleCommandWithWorldAndArgs MemoryCommand(TEXT("orbit.PeopleMemory"), TEXT("Writes what the people take to the log"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (const AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Memory(); } }));

/** Where the people and the stops round the camera are, for whoever wants to take pictures of them. */
static FAutoConsoleCommandWithWorldAndArgs WhereCommand(TEXT("orbit.PeopleWhere"), TEXT("Writes the nearest bus stops, and what the people do, to the log"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const AOrbitTraffic* Traffic = AOrbitTraffic::Get(World);
		const AOrbitPeople* People = AOrbitPeople::Get(World);
		if (!Traffic || !People || !People->Rules()) { return; }
		const orbit::Vec3 Eye = Traffic->Scene().eye;
		for (const orbit::RoadNet::Stop& S : Traffic->Net().stops())
		{
			if (orbit::length((S.at - Eye).flat()) < 350) { UE_LOG(LogOrbit, Display, TEXT("Bus stop at %.1f, %.1f"), S.at.x, S.at.z); }
		}
		for (const CrowdPerson& P : People->Rules()->people())
		{
			UE_LOG(LogOrbit, Display, TEXT("Person %u kind %d act %d at %.1f, %.1f heading %.0f"), P.id, int32(P.kind), int32(P.act), P.at.x, P.at.z, FMath::RadiansToDegrees(P.heading));
		}
	}));
