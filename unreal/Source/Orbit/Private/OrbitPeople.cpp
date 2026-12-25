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
#include "OrbitPersonAnim.h"
#include "OrbitPersonClips.h"
#include "OrbitPlayer.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

using orbit::Act;
using orbit::CrowdPerson;

static TAutoConsoleVariable<int32> CVarPeople(TEXT("orbit.People"), 80, TEXT("People on foot at the busiest hour at a busy place"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarReach(TEXT("orbit.PeopleMetres"), 130, TEXT("How far from the camera there are people"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarRiders(TEXT("orbit.Riders"), 60, TEXT("People that are drawn in vehicles"), ECVF_Scalability);

namespace
{
constexpr int32 NewInOneFrame = 3;               // making or changing a body takes about a third of a millisecond
constexpr double ShadowCm = 4500, NearCm = 1800, FloorCm = 6000, RidersCm = 7000;
constexpr int32 MostDown = 8;                    // ragdolls that move at the same time

float YawOf(float Heading) { return FMath::RadiansToDegrees(Heading) - 90; }                    // the bodies face +y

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

void AOrbitPeople::Squares()
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	TSet<FIntPoint> There;
	World->ForEachSquare([this, &There](const FOrbitSquareData& S)
	{
		if (!S.bNear) { return; }
		There.Add(S.At);
		if (Known.Contains(S.At)) { return; }
		Crowd->addSquare(S.At.X, S.At.Y, orbit::placesOf(S.Arrays), S.Solids, orbit::fieldsOf(S.At.X, S.At.Y, S.Arrays));
		Cats(S);
	});
	for (const FIntPoint& At : Known)
	{
		if (There.Contains(At)) { continue; }
		Crowd->removeSquare(At.X, At.Y);
		TObjectPtr<UStaticMeshComponent> Cat;
		if (CatsOf.RemoveAndCopyValue(At, Cat) && Cat) { Own.Remove(Cat); Cat->DestroyComponent(); }
	}
	Known = MoveTemp(There);
}

void AOrbitPeople::Tick(float DeltaSeconds)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AOrbitPeople_Tick);
	Super::Tick(DeltaSeconds);
	const double Began = FPlatformTime::Seconds();
	if (!Traffic)
	{
		Traffic = AOrbitTraffic::Get(GetWorld());
		if (!Traffic) { return; }
		AddTickPrerequisiteActor(Traffic);
	}
	if (!Traffic->Cars() || !OrbitPersonLook::Loaded()) { return; }
	if (!Crowd) { Crowd = MakeUnique<orbit::Crowd>(Traffic->Net()); }
	Now += DeltaSeconds;
	NewNow = 0;
	Squares();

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
	for (const CrowdPerson& P : Crowd->people())
	{
		Here.Add(P.id);
		if (orbit::isAnimal(P.kind)) { ShowBeast(P, DeltaSeconds); } else { Show(P, DeltaSeconds); }
	}
	for (CrowdPerson& P : Posed)
	{
		P.actTime += DeltaSeconds;
		P.phase = FMath::Frac(P.phase + P.speed * DeltaSeconds / (0.62f + 0.55f * P.speed));
		Here.Add(P.id);
		if (orbit::isAnimal(P.kind)) { ShowBeast(P, DeltaSeconds); } else { Show(P, DeltaSeconds); }
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (Here.Contains(It.Key())) { continue; }
		PutBody(MoveTemp(It.Value()));
		It.RemoveCurrent();
	}
	DropBeasts(Here);
	Drivers();

	static FSpent Rules, All;
	const double End = FPlatformTime::Seconds();
	Rules.Sum += Ruled - Began;
	All.Sum += End - Began;
	All.Worst = FMath::Max(All.Worst, End - Began);
	if (++All.Frames == 600)
	{
		int32 Sitting = 0;
		for (const auto& R : Riders) { Sitting += R.Value.Bodies.Num(); }
		UE_LOG(LogOrbit, Display, TEXT("People: %d on foot, %d in vehicles, %.2f ms for each frame (rules %.2f), at worst %.2f"), Bodies.Num(), Sitting, All.Sum / 0.6, Rules.Sum / 0.6, All.Worst * 1000);
		Rules = All = FSpent();
	}
}

// ---- Bodies ----------------------------------------------------------------------------------------------------------------------------

TUniquePtr<AOrbitPeople::FBody> AOrbitPeople::TakeBody(const FOrbitPersonLook& Look, uint32 Seed)
{
	if (!Look.Mesh || NewNow >= NewInOneFrame) { return nullptr; }
	++NewNow;
	// One that wears the same is the cheapest: nothing but colours changes.
	int32 Pick = Spare.IndexOfByPredicate([&Look](const TUniquePtr<FBody>& B) { return B->Look.Mesh == Look.Mesh; });
	if (Pick == INDEX_NONE && Spare.Num() > 24) { Pick = 0; }
	TUniquePtr<FBody> B;
	if (Pick != INDEX_NONE) { B = MoveTemp(Spare[Pick]); Spare.RemoveAt(Pick); }
	else
	{
		B = MakeUnique<FBody>();
		B->Mesh = NewObject<USkeletalMeshComponent>(this);
		Own.Add(B->Mesh);
		B->Mesh->SetupAttachment(RootComponent);
		B->Mesh->SetUsingAbsoluteLocation(true);
		B->Mesh->SetUsingAbsoluteRotation(true);
		B->Mesh->SetUsingAbsoluteScale(true);
		B->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->Mesh->SetGenerateOverlapEvents(false);
		B->Mesh->SetCanEverAffectNavigation(false);
		B->Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		B->Mesh->bEnableUpdateRateOptimizations = true;
		B->Mesh->bUseAttachParentBound = false;
		B->Mesh->bReceivesDecals = false;
		B->Mesh->bSkipBoundsUpdateWhenInterpolating = true;
		B->Mesh->PrimaryComponentTick.TickGroup = TG_PrePhysics;
		B->Mesh->OnAnimUpdateRateParamsCreated.BindLambda([](FAnimUpdateRateParameters* Rate)
		{
			// Whole, without a face, without fingers, far away: how many frames are left out.
			Rate->bShouldUseLodMap = true;
			Rate->LODToFrameSkipMap = {{0, 0}, {1, 0}, {2, 2}, {3, 4}};
			Rate->MaxEvalRateForInterpolation = 6;
			Rate->BaseNonRenderedUpdateRate = 8;
		});
		B->Mesh->SetSkeletalMesh(Look.Mesh);
		B->Mesh->SetAnimInstanceClass(UOrbitPersonAnim::StaticClass());
		B->Mesh->RegisterComponent();
		B->Mesh->AddTickPrerequisiteActor(this);
	}
	if (B->Mesh->GetSkeletalMeshAsset() != Look.Mesh) { B->Mesh->SetSkeletalMesh(Look.Mesh); }
	B->Anim = Cast<UOrbitPersonAnim>(B->Mesh->GetAnimInstance());
	if (!B->Anim) { UE_LOG(LogOrbit, Error, TEXT("A person has no movements")); return nullptr; }
	B->Look = Look;
	B->Seed = Seed;
	B->FloorAt = -1;
	B->bDown = B->bOpen = false;
	B->Anim->Ask = FOrbitPersonAsk();
	B->Anim->Restart();
	B->Mesh->SetRelativeScale3D(FVector(Look.Scale));
	Look.Dress(*B->Mesh);
	B->Mesh->SetVisibility(true);
	B->Mesh->SetComponentTickEnabled(true);
	SetThings(*B, Look.Things);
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
	Spare.Add(MoveTemp(Body));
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
		if (!Body.Things.IsValidIndex(N))
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			Own.Add(C);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
			C->bReceivesDecals = false;
			C->SetupAttachment(Body.Mesh);
			C->RegisterComponent();
			Body.Things.Add(C);
		}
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
	const float Again = Distance < NearCm ? 0.05f : 0.3f;
	const bool bFirst = Body.FloorAt < 0;
	if (Distance > FloorCm) { if (bFirst) { Body.FloorZ = float(At.Z); } else { Body.FloorZ = FMath::Lerp(Body.FloorZ, float(At.Z), 0.1f); } Body.FloorNormal = FVector::UpVector; Body.FloorAt = float(Now); return; }
	if (!bFirst && Now - Body.FloorAt < Again) { return; }
	Body.FloorAt = float(Now);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitPeopleFloor), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 55), At - FVector(0, 0, 60), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.6)
	{
		Body.FloorZ = float(Hit.ImpactPoint.Z);
		Body.FloorNormal = Hit.ImpactNormal;
	}
	else { Body.FloorZ = float(At.Z); Body.FloorNormal = FVector::UpVector; }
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
	if (P.act == Act::Lie && !B.bDown) { Fall(P.id, B, FVector::ZeroVector); }
	if (B.bDown)
	{
		if (P.act == Act::Lie) { Lying(P.id, B, DeltaSeconds); return; }
		StandUp(B);
		B.Anim->BlendFromPhysics(0.5f);
	}

	const float Distance = float(FVector::Dist(Rule, Eye()));
	Floor(B, Rule, Distance);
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
	const int32 Wants = B.Look.Things.Num() + (bUmbrella ? 1 : 0) + (bPhone ? 1 : 0) + (P.act == Act::Sit ? 1 : 0);
	if (B.Holds.Num() != Wants || B.bOpen != P.open)
	{
		if (NewNow < NewInOneFrame || B.bOpen != P.open)
		{
			B.bOpen = P.open;
			TArray<FOrbitPersonThing, TInlineAllocator<4>> Holds(B.Look.Things);
			if (bUmbrella) { Holds.Add(OrbitPersonLook::Umbrella(P.look, P.open)); }
			if (bPhone) { Holds.Add(OrbitPersonLook::Phone()); }
			if (P.act == Act::Sit) { Holds.Add({TEXT("chair"), TEXT("root"), EOrbitPersonHang::Upright, FTransform::Identity, P.look % 3 ? FLinearColor(0.55f, 0.55f, 0.52f) : FLinearColor(0.10f, 0.16f, 0.36f)}); }
			SetThings(B, Holds);
			++NewNow;
		}
	}
	B.Mesh->SetWorldLocationAndRotation(At, FRotator(0, B.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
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

void AOrbitPeople::Drivers()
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
		const bool bTwoWheels = C.kind == orbit::vehicle::Kind::Pulsar || C.kind == orbit::vehicle::Kind::Scooter;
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
			Known_->Look = C.look;
			Known_->People = C.people;
		}
		const int32 Seats = FMath::Min(int32(C.people), 1 + int32(Shape.passengers.size()));
		Count += Known_->Bodies.Num();
		while (Known_->Bodies.Num() < Seats && Count < Most)
		{
			const int32 N = Known_->Bodies.Num();
			FRandomStream R(int32(C.look * 31u + uint32(N) * 977u));
			const bool bDriver = N == 0;
			const float Dice = R.FRand();
			const bool bBus = C.kind == orbit::vehicle::Kind::Bus;
			// Nobody whose skirt or robe would stand through a seat.
			const orbit::PersonKind Kind = bDriver ? (C.kind == orbit::vehicle::Kind::Scooter && Dice < 0.45f ? orbit::PersonKind::Woman : orbit::PersonKind::Man) : Dice < 0.5f ? orbit::PersonKind::Woman : orbit::PersonKind::Man;
			const orbit::Dress Wears = R.FRand() < 0.25f && !bDriver ? orbit::Dress::Office : orbit::Dress::Everyday;
			FOrbitPersonLook Look = OrbitPersonLook::Make(Kind, Wears, orbit::Carry::Nothing, C.look + uint32(N) * 101u, R.FRandRange(0.95f, 1.03f));
			Look.Things.Reset();
			if (bTwoWheels) { Look.Things.Add(OrbitPersonLook::Helmet(C.look / 3 + uint32(N))); }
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
		if (Here.Contains(It.Key())) { continue; }
		// Taken by the player or hit: the driver is somebody else's from now on, and the passengers get out and run.
		const AOrbitVehicle* V = It.Value().In.Get();
		const bool bTaken = V && Traffic->LooseVehicles().Contains(V);
		for (int32 N = 0; N < It.Value().Bodies.Num(); ++N)
		{
			TUniquePtr<FBody>& B = It.Value().Bodies[N];
			if (bTaken && N > 0 && N < 4)
			{
				const FVector Out = V->GetActorLocation() - V->Right() * (V->Shape().size.x * 50 + 60) + V->Nose() * (60 - 70 * N);
				const float Nose = FMath::DegreesToRadians(OrbitVehicleAxes::NoseYaw(V->GetActorRotation()));
				Crowd->adopt(B->Look.bWoman ? orbit::PersonKind::Woman : orbit::PersonKind::Man, It.Value().Look + uint32(N) * 101u, OrbitMap::FromUnreal(Out), Nose, orbit::Temper::Flees);
			}
			PutBody(MoveTemp(B));
		}
		It.RemoveCurrent();
	}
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
		P.id = 0x80000000u + Seed * 64 + uint32(N);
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
		if (AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Row(Number(0, 3), int32(Number(1, 0)), Act(int32(Number(2, 0))), uint32(Number(3, 1))); }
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
		if (!Crowd->knocked(Id, {float(Way.X), float(Way.Y)}, Speed)) { return; }                    // somebody of a row, whom the rules do not know
		Fall(Id, **B, Way * Speed * 100 + FVector(0, 0, FMath::Min(Speed * 22, 380.0f)));
	}
}

static FAutoConsoleCommandWithWorldAndArgs KnockCommand(TEXT("orbit.PeopleKnock"), TEXT("Throws over the people nearest in front of the camera: <metres per second> <how many>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AOrbitPeople* People = AOrbitPeople::Get(World)) { People->Knock(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 6, Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1); }
	}));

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
